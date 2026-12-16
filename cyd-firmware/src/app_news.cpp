// Nachrichten der tagesschau (offene Schnittstelle, kein Schluessel noetig):
// Rubriken, viele Meldungen mit Vorschaubild, Detailansicht mit grossem Bild
// und dem kompletten Artikeltext zum Scrollen.
#include "apps.h"
#include "perso.h"
#include "jpeg.h"
#include "plat.h"
#include "textutil.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

namespace {

const int MAX_ART = 30;
const int TH_W = 84, TH_H = 48;     // Vorschaubild
const int BIG_W = 240, BIG_H = 135;  // Bild in der Detailansicht
const int BP = 5, BPR = BIG_H / BP;   // in 5 Bloecken zu 27 Zeilen (kein grosser Speicherblock noetig)
const int MAX_THUMBS = 8;
inline int itemH() { return isPortrait() ? 76 : 66; }
inline int listTop() { return isPortrait() ? 98 : 70; }

const char* TABS[6] = {"Top", "Inland", "Ausland", "Wirtschaft", "Sport", "Wissen"};
const char* TAB_URL[6] = {
    "https://www.tagesschau.de/api2u/homepage/",
    "https://www.tagesschau.de/api2u/news/?ressort=inland",
    "https://www.tagesschau.de/api2u/news/?ressort=ausland",
    "https://www.tagesschau.de/api2u/news/?ressort=wirtschaft",
    "https://www.tagesschau.de/api2u/news/?ressort=sport",
    "https://www.tagesschau.de/api2u/news/?ressort=wissen",
};

struct Article {
    std::string title, topline, teaser, date, img, details;
    std::vector<std::string> titleLines;
    int wrapW = 0;
    uint16_t* thumb = nullptr;
    uint8_t thumbState = 0;  // 0 offen, 1 laedt, 2 ok, 3 fehlgeschlagen
    uint32_t thumbUsed = 0;
};

// Bild laden: erst direkt, bei Problemen (z.B. progressives JPEG) ueber den
// freien Bild-Proxy wsrv.nl, der das Bild als einfaches JPEG ausliefert.
uint16_t* loadImage(const std::string& url, int w, int h) {
    if (url.empty()) return nullptr;
    uint8_t* data = nullptr;
    size_t len = 0;
    uint16_t* px = nullptr;
    int code = plat::httpGetBuffer(url, &data, &len, 60000);
    if (code == 200 && data) px = jpegDecodeCover(data, len, w, h);
    free(data);
    if (px) return px;
    data = nullptr;
    char q[64];
    snprintf(q, sizeof q, "&w=%d&h=%d&fit=cover&output=jpg&q=80", w, h);
    std::string proxy = "https://wsrv.nl/?url=" + urlEncode(url) + q;
    code = plat::httpGetBuffer(proxy, &data, &len, 60000);
    if (code == 200 && data) px = jpegDecodeCover(data, len, w, h);
    free(data);
    return px;
}

// Grosses Bild blockweise dekodieren (parts[BP] werden hier angelegt)
bool loadImageParts(const std::string& url, uint16_t** parts) {
    if (url.empty()) return false;
    for (int k = 0; k < BP; k++) {
        parts[k] = (uint16_t*)malloc(BIG_W * BPR * 2);
        if (!parts[k]) { for (int j = 0; j < k; j++) { free(parts[j]); parts[j] = nullptr; } return false; }
    }
    for (int attempt = 0; attempt < 2; attempt++) {
        std::string u = url;
        if (attempt == 1) {
            char q[64];
            snprintf(q, sizeof q, "&w=%d&h=%d&fit=cover&output=jpg&q=80", BIG_W, BIG_H);
            u = "https://wsrv.nl/?url=" + urlEncode(url) + q;
        }
        uint8_t* data = nullptr;
        size_t len = 0;
        int code = plat::httpGetBuffer(u, &data, &len, 60000);
        bool ok = code == 200 && data && jpegDecodeParts(data, len, parts, BPR, BIG_W, BIG_H);
        free(data);
        if (ok) return true;
    }
    for (int k = 0; k < BP; k++) { free(parts[k]); parts[k] = nullptr; }
    return false;
}

class News : public App {
    std::vector<Article> arts;
    int tab = 0;
    bool tabInit = false;
    int view = 0;  // 0 Liste, 1 Artikel
    int sel = -1;
    ui::Scroller sc, dsc;
    uint32_t loadedAt = 0;
    int loadedTab = -1;

    // Zustand, den der Hintergrund-Task befuellt
    volatile int state = 0;  // 0 leer, 1 laedt, 2 ok, 3 Fehler
    std::vector<Article> incoming;
    volatile bool incomingReady = false;

    // Detailansicht
    std::vector<std::string> body;  // Zeilen; '\x02' am Anfang = Zwischenueberschrift
    std::vector<std::string> dTitle;
    volatile int bodyState = 0;
    std::string incomingBody;
    volatile bool bodyReady = false;
    uint16_t* big[BP] = {nullptr, nullptr, nullptr, nullptr, nullptr};
    void freeBig() { for (int k = 0; k < BP; k++) { free(big[k]); big[k] = nullptr; } }
    volatile int bigState = 0;

public:
    const char* name() override { return "Nachrichten"; }
    bool portraitOK() override { return true; }

    void enter() override {
        releasePending = false;
        view = 0;
        if (!tabInit) { tab = perso::newsTab; tabInit = true; }
        if (loadedTab != tab || core::now - loadedAt > 10 * 60000 || arts.empty()) reload();
    }
    void leave() override {
        // Bilder freigeben (Speicher!)
        releasePending = true;
        releaseMemory();
    }
    // wird auch nach dem Verlassen regelmaessig aufgerufen, bis der Hintergrund fertig ist
    bool releasePending = false;
    void releaseMemory() {
        if (!releasePending || plat::backgroundBusy()) return;
        releasePending = false;
        plat::lock();
        for (auto& a : arts) { free(a.thumb); a.thumb = nullptr; a.thumbState = 0; }
        freeBig(); bigState = 0;
        plat::unlock();
    }

    bool pendingReload = false;
    void reload() {
        if (plat::wifiState() != plat::NET_CONNECTED) { state = 3; return; }
        if (plat::backgroundBusy()) {  // gerade laeuft noch etwas: gleich nochmal versuchen (tick)
            pendingReload = true;
            if (arts.empty()) state = 1;
            return;
        }
        pendingReload = false;
        for (auto& a : arts) free(a.thumb);
        arts.clear();
        sc.reset();
        state = 1;
        loadedTab = tab;
        int t = tab;
        plat::runInBackground([this, t]() { fetchList(t); });
    }

    // ── Hintergrund: Liste laden (Element fuer Element, damit wenig RAM noetig ist)
    void fetchList(int t) {
        std::vector<Article> out;
        StaticJsonDocument<512> filter;
        filter["title"] = true;
        filter["topline"] = true;
        filter["firstSentence"] = true;
        filter["date"] = true;
        filter["details"] = true;
        filter["type"] = true;
        filter["teaserImage"]["imageVariants"]["16x9-256"] = true;
        filter["teaserImage"]["imageVariants"]["16x9-384"] = true;
        int code = plat::httpGet(TAB_URL[t], [&](plat::Reader& r, int) {
            if (!r.find("\"news\"") || r.skipUntil("[") != '[') return;
            while ((int)out.size() < MAX_ART) {
                DynamicJsonDocument doc(3072);
                DeserializationError err = deserializeJson(doc, r, DeserializationOption::Filter(filter));
                if (err) break;
                Article a;
                a.title = cleanHtml(doc["title"] | "");
                a.topline = cleanHtml(doc["topline"] | "");
                a.teaser = cleanHtml(doc["firstSentence"] | "");
                a.date = doc["date"] | "";
                a.details = doc["details"] | "";
                const char* img = doc["teaserImage"]["imageVariants"]["16x9-256"] | (const char*)nullptr;
                if (!img) img = doc["teaserImage"]["imageVariants"]["16x9-384"] | "";
                a.img = img;
                if (!a.title.empty()) {
                    a.wrapW = 0;  // Zeilenumbruch erfolgt beim Zeichnen
                    out.push_back(a);
                }
                int c = r.skipUntil(",]");
                if (c != ',') break;
            }
        });
        plat::lock();
        incoming.swap(out);
        incomingReady = true;
        state = (code == 200 && !incoming.empty()) ? 2 : 3;
        plat::unlock();
    }

    // ── Hintergrund: kompletten Artikeltext laden
    void fetchBody(std::string url, std::string img) {
        std::string text;
        if (!url.empty()) {
            StaticJsonDocument<128> filter;
            filter["value"] = true;
            filter["type"] = true;
            plat::httpGet(url, [&](plat::Reader& r, int) {
                if (!r.find("\"content\"") || r.skipUntil("[") != '[') return;
                while (text.size() < 6000) {
                    DynamicJsonDocument doc(6144);
                    if (deserializeJson(doc, r, DeserializationOption::Filter(filter))) break;
                    std::string type = doc["type"] | "";
                    std::string v = cleanHtml(doc["value"] | "");
                    if (!v.empty() && (type == "text" || type == "headline" || type == "quotation")) {
                        if (!text.empty()) text += "\n";
                        if (type == "headline") text += "\x02";
                        if (type == "quotation") text += "„" + v + "“";
                        else text += v;
                        text += "\n";
                    }
                    if (r.skipUntil(",]") != ',') break;
                }
            });
        }
        plat::lock();
        incomingBody = text;
        bodyReady = true;
        plat::unlock();
        uint16_t* parts[BP] = {nullptr, nullptr, nullptr, nullptr, nullptr};
        bool ok = loadImageParts(img, parts);
        plat::lock();
        for (int k = 0; k < BP; k++) big[k] = parts[k];
        bigState = ok ? 2 : 3;
        plat::unlock();
        core::invalidate();
    }

    void openArticle(int i) {
        if (plat::backgroundBusy()) { core::toast("Moment, lädt noch ..."); return; }
        sel = i;
        view = 1;
        dsc.reset();
        freeBig(); bigState = 1;
        body.clear();
        Article& a = arts[i];
        dTitle = wrapLines(a.title.c_str(), SCR_W - 28, F_TITLE, 4);
        body = wrapLines(a.teaser.c_str(), SCR_W - 28, F_BODY);
        bodyState = 1;
        // Vorschaubilder freigeben, um Platz fuer das grosse Bild zu schaffen
        for (auto& x : arts) { free(x.thumb); x.thumb = nullptr; if (x.thumbState == 2) x.thumbState = 0; }
        std::string url = a.details, img = a.img;
        plat::runInBackground([this, url, img]() { fetchBody(url, img); });
    }

    bool animated() override {
        bool a = state == 1 || sc.dragging || dsc.dragging || bodyState == 1;
        return a | sc.tick() | dsc.tick();
    }

    void tick() override {
        if (pendingReload) {
            if (!plat::backgroundBusy()) reload();
            return;
        }
        if (incomingReady) {
            plat::lock();
            arts.swap(incoming);
            incoming.clear();
            incomingReady = false;
            loadedAt = core::now;
            plat::unlock();
            core::invalidate();
        }
        if (bodyReady) {
            plat::lock();
            std::string t = incomingBody;
            bodyReady = false;
            plat::unlock();
            if (!t.empty()) body = wrapParagraphs(t);
            bodyState = 2;
            core::invalidate();
        }
        if (view == 0 && state == 2 && !plat::backgroundBusy()) loadNextThumb();
    }

    std::vector<std::string> wrapParagraphs(const std::string& t) {
        std::vector<std::string> out;
        size_t p = 0;
        while (p < t.size()) {
            size_t e = t.find('\n', p);
            if (e == std::string::npos) e = t.size();
            std::string para = t.substr(p, e - p);
            p = e + 1;
            if (para.empty()) { out.push_back(""); continue; }
            bool head = para[0] == '\x02';
            if (head) para.erase(0, 1);
            auto ls = wrapLines(para.c_str(), SCR_W - 28, head ? F_BODYB : F_BODY);
            for (auto& l : ls) out.push_back(head ? "\x02" + l : l);
        }
        return out;
    }

    void loadNextThumb() {
        int first = ((int)sc.offset) / itemH();
        int n = (int)arts.size();
        for (int i = first; i < first + 5 && i < n; i++) {
            Article& a = arts[i];
            if (a.thumbState != 0) continue;
            // Speicher begrenzen: am laengsten ungenutzte Vorschau freigeben
            int have = 0, oldest = -1;
            for (int k = 0; k < n; k++)
                if (arts[k].thumb) {
                    have++;
                    if (k < first || k >= first + 5)
                        if (oldest < 0 || arts[k].thumbUsed < arts[oldest].thumbUsed) oldest = k;
                }
            if (have >= MAX_THUMBS && oldest >= 0) { free(arts[oldest].thumb); arts[oldest].thumb = nullptr; arts[oldest].thumbState = 0; }
            a.thumbState = 1;
            std::string url = a.img;
            int idx = i;
            plat::runInBackground([this, url, idx]() {
                uint16_t* px = loadImage(url, TH_W, TH_H);
                plat::lock();
                if (idx < (int)arts.size()) {
                    arts[idx].thumb = px;
                    arts[idx].thumbState = px ? 2 : 3;
                } else free(px);
                plat::unlock();
                core::invalidate();
            });
            return;
        }
    }

    // ── Zeichnen
    void tabRect(int i, int& x, int& y, int& w) {
        if (isPortrait()) {  // zwei Reihen zu je 3
            w = (SCR_W - 24) / 3;
            x = 8 + (i % 3) * (w + 4);
            y = 42 + (i / 3) * 27;
            return;
        }
        x = 8;
        for (int k = 0; k < i; k++) x += textWidth(TABS[k], F_SMALL) + 16;
        w = textWidth(TABS[i], F_SMALL) + 12;
        y = 42;
    }

    void drawList(Gfx& g) {
        ui::header(g, "Nachrichten");
        // Rubriken
        if (g.visible(0, 36, SCR_W, listTop() - 36)) {
            for (int i = 0; i < 6; i++) {
                int x, y, w;
                tabRect(i, x, y, w);
                ui::pill(g, x, y, w, 22, TABS[i], tab == i);
            }
        }
        g.setClip(0, listTop(), SCR_W, SCR_H - listTop());
        if (state == 1 && arts.empty()) {
            ui::spinner(g, SCR_W / 2, 140, 14, col::ACCENT);
            g.text(SCR_W / 2, 166, "Lade Nachrichten ...", F_BODY, col::MUTE, AL_CENTER);
        } else if (state == 3 && arts.empty()) {
            if (plat::wifiState() != plat::NET_CONNECTED)
                ui::emptyState(g, "Kein WLAN", "Verbinde den CYD unter Einstellungen → WLAN mit dem Internet.", 110);
            else
                ui::emptyState(g, "Laden fehlgeschlagen", "Tippe hier, um es noch einmal zu versuchen.", 110);
        }
        int y = listTop() - (int)sc.offset;
        for (size_t i = 0; i < arts.size(); i++, y += itemH()) {
            if (!g.visible(0, y, SCR_W, itemH())) continue;
            Article& a = arts[i];
            if (a.wrapW != SCR_W) {
                int maxL = isPortrait() ? 3 : 2;
                a.titleLines = wrapLines(a.title.c_str(), SCR_W - TH_W - 34, F_BODYB, maxL + 1);
                if ((int)a.titleLines.size() > maxL) { a.titleLines.resize(maxL); a.titleLines[maxL - 1] += " …"; }
                a.wrapW = SCR_W;
            }
            int ix = 10, iy = y + 6;
            if (a.thumb) {
                a.thumbUsed = core::now;
                g.blit(ix, iy, TH_W, TH_H, a.thumb);
            } else {
                g.fillRoundRect(ix, iy, TH_W, TH_H, 5, col::CARD);
                if (a.thumbState == 1) ui::spinner(g, ix + TH_W / 2, iy + TH_H / 2, 7, col::DIM);
                else ui::icon(g, ui::IC_NEWS, ix + TH_W / 2.f, iy + TH_H / 2.f, 20, col::DIM);
            }
            int tx = ix + TH_W + 10, tw = SCR_W - tx - 10;
            std::string meta = a.topline.empty() ? isoTime(a.date) : a.topline;
            g.textFit(tx, y + 4, meta.c_str(), tw - 40, F_SMALL, col::ACCENT);
            if (!a.topline.empty()) g.text(SCR_W - 12, y + 4, isoTime(a.date), F_SMALL, col::DIM, AL_RIGHT);
            for (size_t k = 0; k < a.titleLines.size(); k++) g.textFit(tx, y + 20 + (int)k * 17, a.titleLines[k].c_str(), tw, F_BODYB, col::TEXT);
            g.hline(tx, y + itemH() - 1, SCR_W - tx - 8, col::CARD);
        }
        sc.viewH = SCR_H - listTop();
        sc.contentH = (int)arts.size() * itemH() + 8;
        ui::scrollbar(g, SCR_W - 5, listTop() + 2, SCR_H - listTop() - 4, sc.contentH, (int)sc.offset);
        g.resetClip();
    }

    void drawArticle(Gfx& g) {
        Article& a = arts[sel];
        ui::header(g, a.topline.empty() ? "Nachrichten" : a.topline.c_str());
        g.setClip(0, ui::HEADER_H, SCR_W, SCR_H - ui::HEADER_H);
        int y = ui::HEADER_H + 8 - (int)dsc.offset;
        int ix = (SCR_W - BIG_W) / 2;
        if (big[0]) {
            for (int k = 0; k < BP; k++) g.blit(ix, y + k * BPR, BIG_W, BPR, big[k]);
        } else {
            g.fillRoundRect(ix, y, BIG_W, BIG_H, 8, col::CARD);
            if (bigState == 1) ui::spinner(g, SCR_W / 2, y + BIG_H / 2, 12, col::DIM);
            else ui::icon(g, ui::IC_PHOTO, SCR_W / 2.f, y + BIG_H / 2.f, 36, col::DIM);
        }
        y += BIG_H + 10;
        std::string when = isoDay(a.date) + " " + isoTime(a.date) + " Uhr · tagesschau.de";
        g.text(14, y, when, F_SMALL, col::MUTE);
        y += 18;
        for (auto& l : dTitle) { g.text(14, y, l, F_TITLE, col::TEXT); y += 24; }
        y += 6;
        for (auto& l : body) {
            if (!l.empty() && l[0] == '\x02') g.text(14, y, l.c_str() + 1, F_BODYB, col::TEXT);
            else g.text(14, y, l, F_BODY, rgb(210, 216, 230));
            y += l.empty() ? 8 : 18;
        }
        if (bodyState == 1) {
            ui::spinner(g, SCR_W / 2, y + 16, 9, col::ACCENT);
            y += 36;
        }
        y += 16;
        dsc.viewH = SCR_H - ui::HEADER_H;
        dsc.contentH = y + (int)dsc.offset - ui::HEADER_H;
        ui::scrollbar(g, SCR_W - 5, ui::HEADER_H + 4, SCR_H - ui::HEADER_H - 8, dsc.contentH, (int)dsc.offset);
        g.resetClip();
    }

    void draw(Gfx& g) override {
        if (view == 1 && sel >= 0 && sel < (int)arts.size()) drawArticle(g);
        else drawList(g);
    }

    void onTouch(const TouchEv& e) override {
        if (view == 1) {
            if (ui::backHit(e)) {
                if (plat::backgroundBusy()) return;  // Bild laedt noch
                view = 0;
                freeBig(); bigState = 0;
                core::invalidate();
                return;
            }
            dsc.handle(e);
            return;
        }
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type == TouchEv::TAP && e.y >= 38 && e.y < listTop() - 2) {
            for (int i = 0; i < 6; i++) {
                int x, y, w;
                tabRect(i, x, y, w);
                if (hit(e, x - 2, y - 4, w + 4, 30) && i != tab) {
                    if (plat::backgroundBusy()) { core::toast("Moment, lädt noch ..."); return; }
                    tab = i;
                    reload();
                    core::invalidate();
                }
            }
            return;
        }
        if (e.y0 < listTop()) return;
        if (sc.handle(e)) return;
        if (e.type != TouchEv::TAP) return;
        if (arts.empty() && state == 3) { reload(); core::invalidate(); return; }
        int i = (e.y - listTop() + (int)sc.offset) / itemH();
        if (i >= 0 && i < (int)arts.size()) openArticle(i);
    }
};
News inst;
}  // namespace

App* apps::news() { return &inst; }
void apps::newsRelease() { if (core::current() != &inst) inst.releaseMemory(); }
