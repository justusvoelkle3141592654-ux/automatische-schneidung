// Browser – funktioniert sofort, ohne Einrichtung:
//  • Eingebauter Modus (Standard): Der CYD laedt Webseiten selbst und zeigt
//    sie als gut lesbaren Text mit antippbaren Links (ohne JavaScript/Bilder).
//    Suche ueber DuckDuckGo, bei Problemen automatisch ueber Wikipedia.
//  • PC-Modus (automatisch): Laeuft im Heimnetz der CYD Browser-Server
//    (browser-server/cyd_browser.py), wird er per mDNS gefunden und der CYD
//    zeigt einen echten Chrome mit Google als Bild an.
#include "apps.h"
#include "htmllite.h"
#include "jpeg.h"
#include "plat.h"
#include "textutil.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace {
const int TOP = 30;
const int VW = 320, VH = 210;
const size_t MAXJPG = 48 * 1024;
const char* MOBILE_UA = "Mozilla/5.0 (Linux; Android 12; Mobile) AppleWebKit/537.36 CYD-MiniApps/7.0";

struct Shortcut { std::string label, url; };
const char* DEF_SHORT = "Tagesschau|https://www.tagesschau.de/;Wikipedia|https://de.m.wikipedia.org/wiki/Wikipedia:Hauptseite;"
                        "Sportschau|https://www.sportschau.de/;WDR|https://www1.wdr.de/nachrichten/index.html";
const uint16_t SHORT_COL[4] = {rgb(30, 80, 160), rgb(90, 96, 120), rgb(20, 120, 90), rgb(150, 70, 40)};

std::string normHost(std::string h) {
    while (!h.empty() && (h.back() == '/' || h.back() == ' ')) h.pop_back();
    while (!h.empty() && h.front() == ' ') h.erase(0, 1);
    if (h.rfind("http://", 0) == 0) h = h.substr(7);
    if (!h.empty() && h.find(':') == std::string::npos) h += ":8090";
    return h;
}
bool looksLikeUrl(const std::string& s) {
    if (s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0) return true;
    return s.find(' ') == std::string::npos && s.find('.') != std::string::npos && s.back() != '.';
}

// ── Textseite, fertig umbrochen
struct Seg { uint32_t off; uint16_t len; int16_t x; int16_t link; };
struct Line { int32_t y; uint32_t first; uint16_t count; uint8_t kind; };

class Browser : public App {
    // ── gemeinsame Teile
    bool remote = false;      // true = PC-Modus
    bool active = false;
    int mode = 0;             // 0 Ansicht, 1 Suche/Adresse eingeben, 2 Text an Seite (PC)
    ui::Keyboard kb;
    std::string txt;

    // ── PC-Browser (nur wenn in der Begleit-App eingetragen)
    volatile bool searching = false, searchDone = false;
    std::string found;
    std::string pcHost;  // erreichbarer PC-Browser ("" = keiner)
    Shortcut SHORT[4];

    void loadShortcuts() {
        std::string all = plat::getStr("shortcuts", "");
        if (all.empty()) all = DEF_SHORT;
        std::string def = DEF_SHORT;
        for (int i = 0; i < 4; i++) {
            auto part = [](const std::string& s, int n) {
                size_t a = 0;
                for (int k = 0; k < n && a != std::string::npos; k++) { a = s.find(';', a); if (a != std::string::npos) a++; }
                if (a == std::string::npos) return std::string();
                size_t b = s.find(';', a);
                return s.substr(a, b == std::string::npos ? std::string::npos : b - a);
            };
            std::string e = part(all, i);
            size_t bar = e.find('|');
            if (bar == std::string::npos || bar == 0 || bar + 1 >= e.size()) { e = part(def, i); bar = e.find('|'); }
            SHORT[i].label = e.substr(0, bar);
            SHORT[i].url = e.substr(bar + 1);
            if (SHORT[i].url.find("://") == std::string::npos) SHORT[i].url = "https://" + SHORT[i].url;
        }
    }

    // ── eingebauter Modus
    std::string curUrl, curTitle;
    std::vector<std::string> history;
    html::Page cur;           // aktuelle Seite (Text + Links)
    std::vector<Seg> segs;
    std::vector<Line> lines;
    int contentH = 0;
    ui::Scroller sc;
    bool liteLoading = false;
    std::string liteError;
    html::Page* pending = nullptr;   // fertig geladen (Hintergrund -> Haupt)
    int pendingCode = 0;
    volatile bool pendingReady = false;
    int pressedLink = -1;
    uint32_t pressedAt = 0;
    int loadSerial = 0;

    // ── PC-Modus
    std::string host;
    int errors = 0;
    std::vector<std::string> cmds;
    uint8_t* inBuf = nullptr;
    size_t inLen = 0;
    volatile int lastCode = 0;
    volatile bool gotResult = false;
    std::string inUrl, inTitle;
    bool infoNew = false;
    uint8_t* last = nullptr;
    size_t lastLen = 0;
    bool have = false, needRepaint = false, wantForce = true, connected = false;
    uint32_t bgFrame = 0, nextPoll = 0;
    int polls = 0;
    std::string rUrl, rTitle;
    bool rLoading = false;
    uint32_t rLoadingSince = 0;
    int dragY = -1;

    // ════════════════════ eingebauter Modus
    // Text umbrechen. Die Stuecke zeigen direkt in cur.text (keine Kopie).
    void layout() {
        segs.clear();
        lines.clear();
        const int X0 = 10, X1 = SCR_W - 12;
        const std::string& T = cur.text;
        int y = 8;
        uint8_t kind = 0;
        int xs = X0, x = X0, lh = 17;
        const Font* f = &F_BODY;
        Line ln{y, 0, 0, 0};
        bool first = true;
        int lastRun = -1;
        auto flush = [&](bool blockEnd) {
            if (ln.count) { lines.push_back(ln); y += lh; }
            if (blockEnd && !first) y += kind == 1 ? 4 : 7;
            ln = Line{y, (uint32_t)segs.size(), 0, kind};
            x = xs;
        };
        for (size_t ri = 0; ri < cur.runs.size(); ri++) {
            const html::Run& r = cur.runs[ri];
            if (r.start) {
                flush(true);
                kind = r.kind;
                f = kind == 1 ? &F_MED : &F_BODY;
                lh = kind == 1 ? 22 : 17;
                if (kind == 1) y += 6;
                xs = X0 + (kind == 2 ? 12 : 0);
                ln = Line{y, (uint32_t)segs.size(), 0, kind};
                x = xs;
                first = true;
            }
            int spaceW = textWidth(" ", *f);
            size_t i = r.off, end = r.off + r.len;
            bool sp = false;
            while (i < end) {
                while (i < end && T[i] == ' ') { sp = true; i++; }
                if (i >= end) break;
                size_t e = T.find(' ', i);
                if (e == std::string::npos || e > end) e = end;
                int ww = textWidth(T.substr(i, e - i), *f);
                bool space = !first && i > 0 && T[i - 1] == ' ';
                sp = false;
                if (x > xs && x + (space ? spaceW : 0) + ww > X1) { flush(false); space = false; }
                if (space && x > xs) x += spaceW;
                if (ln.count > 0 && lastRun == (int)ri && segs.back().off + segs.back().len < e) {
                    segs.back().len = (uint16_t)(e - segs.back().off);  // gleicher Abschnitt, gleiche Zeile
                } else {
                    segs.push_back(Seg{(uint32_t)i, (uint16_t)(e - i), (int16_t)x, r.link});
                    ln.count++;
                }
                lastRun = (int)ri;
                x += ww;
                first = false;
                i = e;
            }
        }
        flush(true);
        cur.runs.clear();
        cur.runs.shrink_to_fit();
        contentH = y + 10;
        sc.reset();
        sc.contentH = contentH;
        sc.viewH = SCR_H - TOP;
    }

    // Laedt eine Seite (folgt Weiterleitungen selbst, damit Links stimmen)
    static int fetchPage(std::string url, html::Page& p) {
        int code = -1;
        for (int hop = 0; hop < 5; hop++) {
            p.clear();
            code = plat::httpGet(url, [&](plat::Reader& r, int) { html::parse(r, url, p, 12000); });
            if (code >= 300 && code < 400) {
                std::string loc = html::resolve(url, plat::httpLocation());
                if (loc.empty()) break;
                url = loc;
                continue;
            }
            break;
        }
        p.url = url;
        return code;
    }
    static bool hasHits(const html::Page& p) {
        int n = 0;
        for (int i = 0; i < p.linkCount(); i++) {
            std::string l = p.link(i);
            if (l.rfind(p.origin, 0) != 0) n++;  // Links zu anderen Seiten = Treffer
        }
        return n >= 3;
    }

    void loadLite(const std::string& url, bool push = true, bool isSearch = false, const std::string& query = "") {
        if (url.empty()) return;
        if (!isSearch && isGoogle(url)) {  // Google-Suchlinks auf die schlanke Suche umlenken
            size_t qp = url.find("q=");
            if (qp != std::string::npos && (url[qp - 1] == '?' || url[qp - 1] == '&')) {
                size_t e = url.find('&', qp);
                std::string q = urlDecode(url.substr(qp + 2, e == std::string::npos ? std::string::npos : e - qp - 2));
                loadLite("https://lite.duckduckgo.com/lite/?kl=de-de&q=" + urlEncode(q), push, true, q);
                return;
            }
        }
        if (push) {
            history.push_back(curUrl);
            if (history.size() > 20) history.erase(history.begin());
        }
        curUrl = url;
        curTitle.clear();
        // alte Seite sofort freigeben: die sichere Verbindung braucht viel Speicher
        segs.clear(); segs.shrink_to_fit();
        lines.clear(); lines.shrink_to_fit();
        cur.clear(); cur.text.shrink_to_fit(); cur.linkPool.shrink_to_fit();
        liteLoading = true;
        liteError.clear();
        int serial = ++loadSerial;
        core::invalidate();
        plat::runInBackground([this, url, isSearch, query, serial]() {
            auto* p = new html::Page();
            plat::httpUserAgent(MOBILE_UA);
            plat::httpFollow(false);
            int code = fetchPage(url, *p);
            if (isSearch && (code != 200 || !hasHits(*p))) {
                code = fetchPage("https://www.mojeek.com/search?lb=de&q=" + urlEncode(query), *p);
                if (code != 200 || !hasHits(*p))
                    code = fetchPage("https://de.m.wikipedia.org/w/index.php?search=" + urlEncode(query), *p);
            }
            plat::httpFollow(true);
            plat::httpUserAgent(nullptr);
            plat::lock();
            if (active && serial == loadSerial) {
                delete pending;
                pending = p;
                p = nullptr;
                pendingCode = code;
                pendingReady = true;
            }
            plat::unlock();
            delete p;
        });
    }
    static bool isGoogle(const std::string& u) {
        size_t a = u.find("://");
        a = (a == std::string::npos) ? 0 : a + 3;
        size_t e = u.find_first_of("/?#", a);
        std::string h = u.substr(a, e == std::string::npos ? std::string::npos : e - a);
        if (h.rfind("www.", 0) == 0) h = h.substr(4);
        return h.rfind("google.", 0) == 0;
    }
    void search(const std::string& q) {
        std::string ql = q;
        for (auto& c : ql) c = (char)tolower((unsigned char)c);
        if (ql == "google" || (looksLikeUrl(ql) && isGoogle(ql) && ql.find("q=") == std::string::npos)) {
            // Google liefert ohne JavaScript nichts -> gleich die Suche anbieten
            core::toast("Einfach Suchbegriff eingeben", 2000);
            openInput();
            return;
        }
        if (looksLikeUrl(q)) {
            loadLite(q.rfind("http", 0) == 0 ? q : "https://" + q);
            return;
        }
        loadLite("https://lite.duckduckgo.com/lite/?kl=de-de&q=" + urlEncode(q), true, true, q);
    }
    void clearPage() {
        curUrl.clear();
        curTitle.clear();
        lines.clear();
        segs.clear();
        cur.clear();
        liteLoading = false;
        liteError.clear();
        loadSerial++;  // laufendes Laden verwerfen
        core::invalidate();
    }
    void liteHome() {  // Startseite (merkt sich die aktuelle Seite fuer "zurueck")
        if (curUrl.empty()) return;
        history.push_back(curUrl);
        clearPage();
    }
    void liteBack() {
        if (history.empty()) { clearPage(); return; }
        std::string u = history.back();
        history.pop_back();
        if (u.empty()) clearPage();
        else loadLite(u, false);
    }

    void tickLite() {
        if (!pendingReady) return;
        plat::lock();
        html::Page* p = pending;
        pending = nullptr;
        pendingReady = false;
        int code = pendingCode;
        plat::unlock();
        liteLoading = false;
        if (p && code == 200 && !p->runs.empty()) {
            curUrl = p->url;
            curTitle = p->title;
            std::swap(cur, *p);
            layout();
        } else {
            char b[120];
            if (code == 200) snprintf(b, sizeof b, "Die Seite enthält keinen lesbaren Text (sie braucht JavaScript).");
            else if (code == -1 || code == -11) snprintf(b, sizeof b, "Keine Verbindung zur Seite (Fehler %d, frei %u KB).", code,
                                                         (unsigned)(plat::largestBlock() / 1024));
            else if (code < 0) snprintf(b, sizeof b, "Verbindung abgebrochen (Fehler %d).", code);
            else snprintf(b, sizeof b, "Die Seite antwortet mit Fehler %d.", code);
            liteError = b;
            lines.clear();
            segs.clear();
            cur.clear();
        }
        delete p;
        core::invalidate();
    }

    void drawLiteBar(Gfx& g) {
        g.fillRect(0, 0, SCR_W, TOP, col::BG2);
        g.hline(0, TOP - 1, SCR_W, col::LINE);
        g.line(8, 9, 18, 19, 2, col::MUTE);
        g.line(18, 9, 8, 19, 2, col::MUTE);
        bool canBack = !curUrl.empty();
        ui::icon(g, ui::IC_BACK, 41, 15, 16, canBack ? col::TEXT : col::DIM);
        int fx = 56, fw = 200;
        g.fillRoundRect(fx, 4, fw, 22, 11, col::CARD);
        bool empty = curTitle.empty() && curUrl.empty();
        std::string s = !curTitle.empty() ? curTitle : (!empty ? curUrl : "Suchen oder Adresse");
        g.textFit(fx + 10, 8, s.c_str(), fw - 20, F_SMALL, empty ? col::DIM : col::TEXT);
        if (liteLoading) g.fillRect(fx + 8, 24, (int)((core::now / 6) % (fw - 16)), 2, col::ACCENT);
        ui::icon(g, ui::IC_REFRESH, 274, 15, 15, canBack ? col::TEXT : col::DIM);
        // Startseite
        g.fillCircle(303, 15, 10, col::WHITE);
        g.text(303, 7, "G", F_BODYB, rgb(66, 133, 244), AL_CENTER);
    }

    void drawStart(Gfx& g) {
        g.text(SCR_W / 2, TOP + 12, "Browser", F_TITLE, col::TEXT, AL_CENTER);
        g.fillRoundRect(16, TOP + 42, SCR_W - 32, 34, 17, col::CARD2);
        ui::icon(g, ui::IC_WEB, 36, TOP + 59, 14, col::MUTE);
        g.text(52, TOP + 51, "Im Internet suchen ...", F_BODY, col::MUTE);
        for (int i = 0; i < 4; i++) {
            int x = 16 + (i % 2) * 148, y = TOP + 88 + (i / 2) * 44;
            g.fillRoundRect(x, y, 140, 38, 10, SHORT_COL[i]);
            g.textFit(x + 70, y + 11, SHORT[i].label.c_str(), 128, F_BODYB, col::WHITE, AL_CENTER);
        }
        if (!pcHost.empty()) {
            ui::button(g, 16, SCR_H - 36, SCR_W - 32, 28, "Google über den PC öffnen", col::ACCENT, col::WHITE, F_SMALL);
        } else {
            g.text(SCR_W / 2, SCR_H - 16, "Schnellwahl in der Begleit-App änderbar", F_SMALL, col::DIM, AL_CENTER);
        }
    }

    void drawLite(Gfx& g) {
        if (g.bandY < TOP) { g.fill(col::BG); drawLiteBar(g); return; }
        g.fill(col::BG);
        if (curUrl.empty() && !liteLoading) { drawStart(g); return; }
        if (liteLoading && lines.empty()) {
            ui::spinner(g, SCR_W / 2, 120, 14, col::ACCENT);
            g.text(SCR_W / 2, 146, "Lade Seite ...", F_BODY, col::MUTE, AL_CENTER);
            return;
        }
        if (!liteError.empty()) {
            ui::emptyState(g, "Seite nicht verfügbar", liteError.c_str());
            return;
        }
        g.setClip(0, TOP, SCR_W, SCR_H - TOP);
        int off = (int)sc.offset;
        int top = g.bandY - TOP + off - 24;
        auto it = std::lower_bound(lines.begin(), lines.end(), top, [](const Line& l, int v) { return l.y < v; });
        char buf[320];
        for (; it != lines.end(); ++it) {
            int y = TOP + it->y - off;
            if (y > g.bandY + BAND_H) break;
            const Font& f = it->kind == 1 ? F_MED : F_BODY;
            if (it->kind == 2 && it->count) g.fillCircle(15, y + 7, 2, col::MUTE);
            for (uint32_t k = it->first; k < it->first + it->count; k++) {
                const Seg& s = segs[k];
                size_t n = std::min<size_t>(s.len, sizeof buf - 1);
                memcpy(buf, cur.text.data() + s.off, n);
                buf[n] = 0;
                uint16_t c = s.link >= 0 ? (s.link == pressedLink ? col::WHITE : rgb(120, 176, 255))
                                         : (it->kind == 1 ? col::WHITE : col::TEXT);
                if (s.link >= 0 && s.link == pressedLink) g.fillRect(s.x - 2, y - 1, textWidth(buf, f) + 4, 17, col::ACCENT);
                g.text(s.x, y, buf, f, c);
            }
        }
        g.resetClip();
        ui::scrollbar(g, SCR_W - 4, TOP, SCR_H - TOP, contentH, off);
        if (liteLoading) {
            g.fillCircle(SCR_W / 2.f, 135, 20, col::CARD2);
            ui::spinner(g, SCR_W / 2, 135, 12, col::WHITE);
        }
    }

    int linkAt(int x, int y) {
        int cy = y - TOP + (int)sc.offset;
        for (auto& l : lines) {
            if (cy < l.y - 3 || cy > l.y + 18) continue;
            const Font& f = l.kind == 1 ? F_MED : F_BODY;
            for (uint32_t k = l.first; k < l.first + l.count; k++) {
                const Seg& s = segs[k];
                if (s.link < 0) continue;
                int w = textWidth(cur.text.substr(s.off, s.len), f);
                if (x >= s.x - 6 && x <= s.x + w + 6) return s.link;
            }
        }
        return -1;
    }

    void touchLite(const TouchEv& e) {
        if (e.y0 < TOP) {
            if (e.type != TouchEv::TAP) return;
            if (e.x < 28) core::home();
            else if (e.x < 54) liteBack();
            else if (e.x < 260) openInput();
            else if (e.x < 289) { if (!curUrl.empty()) loadLite(curUrl, false); }
            else liteHome();
            return;
        }
        if (curUrl.empty() && !liteLoading) {  // Startseite
            if (e.type != TouchEv::TAP) return;
            if (e.y >= TOP + 40 && e.y < TOP + 80) openInput();
            for (int i = 0; i < 4; i++) {
                int x = 16 + (i % 2) * 148, y = TOP + 88 + (i / 2) * 44;
                if (hit(e, x, y, 140, 38)) loadLite(SHORT[i].url);
            }
            if (!pcHost.empty() && e.y >= SCR_H - 40) startRemote(pcHost);
            return;
        }
        if (sc.handle(e)) { core::invalidate(); return; }
        if (e.type == TouchEv::TAP && !lines.empty()) {
            int l = linkAt(e.x, e.y);
            if (l >= 0 && l < cur.linkCount()) {
                pressedLink = l;
                pressedAt = core::now;
                core::invalidate();
            }
        } else if (e.type == TouchEv::TAP && !liteError.empty()) {
            liteBack();
        }
    }

    // ════════════════════ PC-Modus
    void relayout() {
        have = false;
        bgFrame = core::frameCount;
        needRepaint = lastLen > 0;
        core::invalidate();
    }
    void send(const std::string& c) {
        plat::lock();
        cmds.push_back(c);
        plat::unlock();
        rLoading = true;
        rLoadingSince = core::now;
        nextPoll = core::now;
        core::invalidate();
    }
    void startRemote(const std::string& h) {
        host = normHost(h);
        remote = true;
        connected = false;
        errors = 0;
        wantForce = true;
        nextPoll = core::now;
        polls = 0;
        relayout();
    }
    void fallbackLite(const char* why) {
        remote = false;
        have = false;
        free(last);
        last = nullptr;
        lastLen = 0;
        mode = 0;
        if (why) core::toast(why, 2600);
        core::invalidate();
    }
    void startSearch() {
        if (searching) return;
        searching = true;
        searchDone = false;
        std::string manual = normHost(plat::getStr("rbhost", ""));
        if (manual.empty()) { searching = false; return; }
        plat::runInBackground([this, manual]() {
            std::string f;
            if (plat::httpGet("http://" + manual + "/info", [](plat::Reader&, int) {}) == 200) f = manual;
            plat::lock();
            found = f;
            searchDone = true;
            plat::unlock();
        });
    }

    void poll() {
        std::vector<std::string> todo;
        plat::lock();
        todo.swap(cmds);
        plat::unlock();
        bool frame = (mode == 0);
        bool info = (polls++ % 8 == 0) || !todo.empty();
        std::string base = "http://" + host;
        std::string furl = base + "/frame?w=320&h=210&q=55" + (wantForce ? "&force=1" : "");
        wantForce = false;
        plat::runInBackground([this, todo, base, furl, frame, info]() {
            for (auto& c : todo) plat::httpGet(base + c, [](plat::Reader&, int) {});
            uint8_t* d = nullptr;
            size_t n = 0;
            int code = 200;
            if (frame) code = plat::httpGetBuffer(furl, &d, &n, MAXJPG);
            std::string u, t;
            bool gotInfo = false;
            if (info && code > 0) {
                uint8_t* j = nullptr;
                size_t jn = 0;
                if (plat::httpGetBuffer(base + "/info", &j, &jn, 2048) == 200 && j) {
                    DynamicJsonDocument doc(1024);
                    if (!deserializeJson(doc, (const char*)j, jn)) {
                        u = doc["url"] | "";
                        t = doc["title"] | "";
                        gotInfo = true;
                    }
                }
                free(j);
            }
            plat::lock();
            if (active && code == 200 && d && n > 0) {
                free(inBuf);
                inBuf = d;
                inLen = n;
                d = nullptr;
            }
            if (gotInfo) { inUrl = u; inTitle = t; infoNew = true; }
            lastCode = code;
            gotResult = true;
            plat::unlock();
            free(d);
        });
    }
    void showLast() {
        if (last && lastLen && jpegDecodeToScreen(last, lastLen, 0, TOP, VW, VH)) have = true;
    }

    void tickRemote() {
        if (gotResult) {
            plat::lock();
            gotResult = false;
            int code = lastCode;
            uint8_t* d = inBuf;
            size_t n = inLen;
            inBuf = nullptr;
            inLen = 0;
            bool ni = infoNew;
            infoNew = false;
            if (ni) { rUrl = inUrl; rTitle = inTitle; }
            plat::unlock();
            if (code == 200 || code == 204) {
                errors = 0;
                connected = true;
                if (d) {
                    free(last);
                    last = d;
                    lastLen = n;
                    d = nullptr;
                    rLoading = false;
                    if (mode == 0 && core::frameCount > bgFrame) showLast();
                    else needRepaint = true;
                } else if (core::now - rLoadingSince > 2500) {
                    rLoading = false;
                }
                if (ni) core::invalidate();
            } else if (++errors >= 3) {
                free(d);
                pcHost.clear();
                fallbackLite(connected ? "PC-Browser getrennt – eingebauter Browser" : "PC-Browser nicht erreichbar");
                return;
            }
            free(d);
            if (!have && mode == 0) core::invalidate();
        }
        if (mode == 0 && core::frameCount > bgFrame && needRepaint) {
            needRepaint = false;
            showLast();
        }
        if (!plat::backgroundBusy() && (int32_t)(core::now - nextPoll) >= 0) {
            poll();
            nextPoll = core::now + (rLoading ? 150 : 350);
        }
    }

    void drawRemoteBar(Gfx& g) {
        g.fillRect(0, 0, SCR_W, TOP, col::BG2);
        g.hline(0, TOP - 1, SCR_W, col::LINE);
        g.line(8, 9, 18, 19, 2, col::MUTE);
        g.line(18, 9, 8, 19, 2, col::MUTE);
        ui::icon(g, ui::IC_BACK, 41, 15, 16, col::TEXT);
        int fx = 56, fw = 172;
        g.fillRoundRect(fx, 4, fw, 22, 11, col::CARD);
        const char* s = !rTitle.empty() ? rTitle.c_str() : (!rUrl.empty() ? rUrl.c_str() : "Google durchsuchen");
        g.textFit(fx + 10, 8, s, fw - 20, F_SMALL, rTitle.empty() && rUrl.empty() ? col::DIM : col::TEXT);
        if (rLoading) g.fillRect(fx + 8, 24, (int)((core::now / 6) % (fw - 16)), 2, col::ACCENT);
        ui::icon(g, ui::IC_REFRESH, 245, 15, 15, col::TEXT);
        ui::icon(g, ui::IC_KEYBOARD, 274, 15, 17, col::TEXT);
        g.fillCircle(303, 15, 10, col::WHITE);
        g.text(303, 7, "G", F_BODYB, rgb(66, 133, 244), AL_CENTER);
    }
    void drawRemote(Gfx& g) {
        if (g.bandY < TOP) { drawRemoteBar(g); return; }
        if (have) needRepaint = true, have = false, bgFrame = core::frameCount;
        g.fill(rgb(245, 246, 250));
        if (!lastLen) {
            ui::spinner(g, SCR_W / 2, 125, 14, col::ACCENT);
            g.text(SCR_W / 2, 150, "Verbinde mit dem PC-Browser ...", F_BODY, rgb(90, 96, 120), AL_CENTER);
        }
    }
    void touchRemote(const TouchEv& e) {
        if (e.y0 < TOP) {
            if (e.type != TouchEv::TAP) return;
            if (e.x < 28) { core::home(); return; }
            if (e.x < 54) send("/back");
            else if (e.x < 230) openInput();
            else if (e.x < 260) { wantForce = true; send("/reload"); }
            else if (e.x < 289) { mode = 2; txt.clear(); kb.mode = 0; core::invalidate(); }
            else send("/home");
            return;
        }
        if (e.type == TouchEv::DOWN) dragY = e.y;
        else if (e.type == TouchEv::MOVE && dragY >= 0 && e.moved) {
            int d = e.y - dragY;
            if (d > 24 || d < -24) {
                char b[32];
                snprintf(b, sizeof b, "/scroll?dy=%d", -d * 2);
                send(b);
                dragY = e.y;
            }
        } else if (e.type == TouchEv::UP) {
            if (dragY >= 0 && e.moved) {
                int d = e.y - dragY;
                if (d > 4 || d < -4) {
                    char b[32];
                    snprintf(b, sizeof b, "/scroll?dy=%d", -d * 2);
                    send(b);
                }
            }
            dragY = -1;
        } else if (e.type == TouchEv::TAP) {
            char b[40];
            snprintf(b, sizeof b, "/tap?x=%d&y=%d", e.x, e.y - TOP);
            send(b);
        }
    }

    // ════════════════════ Eingabe (beide Modi)
    void openInput() {
        mode = 1;
        txt.clear();
        kb.mode = 0;
        kb.shiftOnce = false;
        core::invalidate();
    }
    void leaveInput() {
        mode = 0;
        txt.clear();
        wantForce = true;
        if (remote) relayout();
        core::invalidate();
    }
    void drawInput(Gfx& g) {
        g.fill(col::BG);
        const char* lab = mode == 1 ? (remote ? "Google-Suche oder Adresse" : "Suchbegriff oder Adresse")
                                    : "Text an die Seite senden";
        g.fillRect(0, 0, SCR_W, 32, col::BG2);
        g.line(10, 10, 20, 20, 2, col::MUTE);
        g.line(20, 10, 10, 20, 2, col::MUTE);
        g.textFit(34, 8, lab, SCR_W - 44, F_SMALL, col::MUTE);
        g.fillRoundRect(8, 40, SCR_W - 16, 34, 10, col::CARD);
        std::string show = txt + ((core::now / 500) % 2 ? "|" : " ");
        g.textFit(20, 49, show.c_str(), SCR_W - 40, F_BODY, col::TEXT, AL_LEFT);
        g.text(SCR_W / 2, 84, mode == 2 ? "Jede Taste geht sofort an die Seite" : "Enter = los", F_SMALL, col::DIM,
               AL_CENTER);
        kb.draw(g);
    }
    void onKey(int k, const std::string& out) {
        if (mode == 2) {
            if (k == ui::Keyboard::K_TEXT) { txt += out; send("/type?t=" + urlEncode(out)); }
            else if (k == ui::Keyboard::K_BACKSPACE) { ui::utf8PopBack(txt); send("/key?k=Backspace"); }
            else if (k == ui::Keyboard::K_ENTER) { send("/key?k=Enter"); leaveInput(); }
            else if (k == ui::Keyboard::K_HIDE) leaveInput();
            return;
        }
        if (k == ui::Keyboard::K_TEXT && txt.size() < 120) txt += out;
        else if (k == ui::Keyboard::K_BACKSPACE) ui::utf8PopBack(txt);
        else if (k == ui::Keyboard::K_HIDE) leaveInput();
        else if (k == ui::Keyboard::K_ENTER) {
            std::string q = txt;
            leaveInput();
            if (q.empty()) return;
            if (remote) send("/go?q=" + urlEncode(q));
            else search(q);
        }
    }

public:
    const char* name() override { return "Browser"; }
    int bgDim() override { return -1; }
    bool allowSaver() override { return false; }
    void enter() override {
        active = true;
        mode = 0;
        kb.y = SCR_H - ui::Keyboard::H;
        // immer sofort mit dem eingebauten Browser starten; PC-Browser nur, wenn eingetragen
        remote = false;
        loadShortcuts();
        if (plat::wifiState() == plat::NET_CONNECTED) startSearch();
        core::invalidate();
    }
    void leave() override {
        plat::lock();
        active = false;
        free(inBuf);
        inBuf = nullptr;
        inLen = 0;
        cmds.clear();
        delete pending;
        pending = nullptr;
        pendingReady = false;
        plat::unlock();
        free(last);
        last = nullptr;
        lastLen = 0;
        have = false;
        liteLoading = false;
    }
    bool animated() override {
        if (mode != 0) return true;
        if (remote) return rLoading || !have;
        return liteLoading || searching || sc.dragging || sc.tick() || pressedLink >= 0;
    }
    bool keepBand(int y) override {
        return remote && mode == 0 && have && core::frameCount > bgFrame && y >= TOP;
    }

    void tick() override {
        if (searching && searchDone) {
            plat::lock();
            std::string f = found;
            plat::unlock();
            searching = false;
            pcHost = f;
            // nur umschalten, wenn gerade keine Seite offen ist
            if (!f.empty() && !remote && curUrl.empty() && !liteLoading && mode == 0) {
                startRemote(f);
                core::toast("PC-Browser verbunden", 2000);
            }
            core::invalidate();
        }
        if (plat::wifiState() != plat::NET_CONNECTED) return;
        if (remote) { tickRemote(); return; }
        tickLite();
        if (pressedLink >= 0 && core::now - pressedAt > 160) {
            int l = pressedLink;
            pressedLink = -1;
            if (l < cur.linkCount()) loadLite(cur.link(l));
        }
    }

    void draw(Gfx& g) override {
        if (mode != 0) { drawInput(g); return; }
        if (plat::wifiState() != plat::NET_CONNECTED) {
            g.fill(col::BG);
            ui::header(g, "Browser");
            ui::emptyState(g, "Kein WLAN", "Der Browser braucht eine WLAN-Verbindung (Einstellungen).");
            return;
        }
        if (remote) drawRemote(g);
        else drawLite(g);
    }

    void onTouch(const TouchEv& e) override {
        if (mode != 0) {
            if (e.y >= kb.y) {
                std::string out;
                int k = kb.onTouch(e, out);
                if (k != ui::Keyboard::K_NONE) onKey(k, out);
                core::invalidate();
            } else if (e.type == TouchEv::TAP && e.y < 32 && e.x < 34) {
                leaveInput();
            }
            return;
        }
        if (plat::wifiState() != plat::NET_CONNECTED) {
            if (e.type == TouchEv::TAP && ui::backHit(e)) core::home();
            return;
        }
        if (remote) touchRemote(e);
        else touchLite(e);
    }
};
Browser browserInst;
}  // namespace

App* apps::browser() { return &browserInst; }
