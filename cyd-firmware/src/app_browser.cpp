// Remote-Browser: Google & Co. laufen in einem echten Chrome auf einem PC im
// Heimnetz (browser-server/cyd_browser.py). Der CYD zeigt nur ein JPEG-Bild
// der Seite an und schickt Tipper, Wischer und Tastatureingaben zurueck.
// Der Server wird per mDNS gefunden (_cydbrowser._tcp) oder die Adresse wird
// eingetippt / in der Begleit-App eingetragen (Einstellung "rbhost").
#include "apps.h"
#include "jpeg.h"
#include "plat.h"
#include "textutil.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace {
const int TOP = 30;                 // Hoehe der Leiste oben
const int VW = 320, VH = 210;       // Seitenbild
const size_t MAXJPG = 48 * 1024;

std::string normHost(std::string h) {
    while (!h.empty() && (h.back() == '/' || h.back() == ' ')) h.pop_back();
    while (!h.empty() && h.front() == ' ') h.erase(0, 1);
    if (h.rfind("http://", 0) == 0) h = h.substr(7);
    if (!h.empty() && h.find(':') == std::string::npos) h += ":8090";
    return h;
}

class Browser : public App {
    // Verbindung
    std::string host;
    int status = 0;  // 0 suchen/Anleitung, 1 verbunden, 2 Fehler
    volatile bool searching = false;
    volatile bool searchDone = false;
    std::string found;  // Ergebnis der Suche (Hintergrund)
    int errors = 0;
    bool active = false;

    // Befehle an den Server (Haupt -> Hintergrund)
    std::vector<std::string> cmds;
    // Bild (Hintergrund -> Haupt)
    uint8_t* inBuf = nullptr;
    size_t inLen = 0;
    volatile int lastCode = 0;
    volatile bool gotResult = false;
    std::string inUrl, inTitle;
    bool infoNew = false;

    // Anzeige
    uint8_t* last = nullptr;
    size_t lastLen = 0;
    bool have = false, needRepaint = false, wantForce = true;
    uint32_t bgFrame = 0;
    uint32_t nextPoll = 0;
    int polls = 0;
    std::string url, title;
    bool loading = false;
    uint32_t loadingSince = 0;

    // Eingabe
    int mode = 0;  // 0 Seite, 1 Adresse, 2 Text an Seite, 3 Server-Adresse
    ui::Keyboard kb;
    std::string txt;
    int dragY = -1;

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
        loading = true;
        loadingSince = core::now;
        nextPoll = core::now;
        core::invalidate();
    }
    void connectTo(const std::string& h) {
        host = normHost(h);
        status = host.empty() ? 0 : 1;
        errors = 0;
        wantForce = true;
        nextPoll = core::now;
        polls = 0;
        core::invalidate();
    }
    void startSearch() {
        if (searching || plat::backgroundBusy()) return;
        searching = true;
        searchDone = false;
        status = 0;
        core::invalidate();
        plat::runInBackground([this]() {
            std::string f = plat::findService("cydbrowser");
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
            for (auto& c : todo) {
                plat::httpGet(base + c, [](plat::Reader&, int) {});
            }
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

    void leaveInput() {
        mode = 0;
        txt.clear();
        wantForce = true;
        relayout();
    }

public:
    const char* name() override { return "Browser"; }
    int bgDim() override { return -1; }
    bool allowSaver() override { return false; }
    void enter() override {
        active = true;
        mode = 0;
        have = false;
        url.clear();
        title.clear();
        kb.y = SCR_H - ui::Keyboard::H;
        std::string h = plat::getStr("rbhost", "");
        if (!h.empty()) connectTo(h);
        else { status = 0; startSearch(); }
        relayout();
    }
    void leave() override {
        plat::lock();
        active = false;
        free(inBuf);
        inBuf = nullptr;
        inLen = 0;
        cmds.clear();
        plat::unlock();
        free(last);
        last = nullptr;
        lastLen = 0;
        have = false;
    }
    bool animated() override { return searching || (status == 1 && loading) || (status == 1 && !have && mode == 0); }
    bool keepBand(int y) override {
        return mode == 0 && status == 1 && have && core::frameCount > bgFrame && y >= TOP;
    }

    void tick() override {
        if (searching && searchDone) {
            plat::lock();
            std::string f = found;
            plat::unlock();
            searching = false;
            if (!f.empty()) {
                plat::putStr("rbhost", f);
                connectTo(f);
                core::toast("Browser-Server gefunden", 1800);
            }
            core::invalidate();
        }
        if (plat::wifiState() != plat::NET_CONNECTED || status != 1) return;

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
            if (ni) { url = inUrl; title = inTitle; }
            plat::unlock();
            if (code == 200 || code == 204) {
                errors = 0;
                if (d) {
                    free(last);
                    last = d;
                    lastLen = n;
                    d = nullptr;
                    loading = false;
                    if (mode == 0 && core::frameCount > bgFrame) showLast();
                    else needRepaint = true;
                } else if (core::now - loadingSince > 2500) {
                    loading = false;
                }
                if (ni) core::invalidate();
            } else if (++errors >= 3) {
                status = 2;
                loading = false;
                core::invalidate();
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
            nextPoll = core::now + (loading ? 150 : 350);
        }
    }

    // ── Zeichnen
    void topBar(Gfx& g) {
        g.fillRect(0, 0, SCR_W, TOP, col::BG2);
        g.hline(0, TOP - 1, SCR_W, col::LINE);
        // schliessen
        g.line(8, 9, 18, 19, 2, col::MUTE);
        g.line(18, 9, 8, 19, 2, col::MUTE);
        // zurueck
        ui::icon(g, ui::IC_BACK, 41, 15, 16, status == 1 ? col::TEXT : col::DIM);
        // Adressfeld
        int fx = 56, fw = 172;
        g.fillRoundRect(fx, 4, fw, 22, 11, col::CARD);
        const char* s = !title.empty() ? title.c_str() : (!url.empty() ? url.c_str() : "Suchen oder Adresse");
        g.textFit(fx + 10, 8, s, fw - 20, F_SMALL, title.empty() && url.empty() ? col::DIM : col::TEXT);
        if (loading) g.fillRect(fx + 8, 24, (int)((core::now / 6) % (fw - 16)), 2, col::ACCENT);
        // neu laden, Tastatur, Startseite
        ui::icon(g, ui::IC_REFRESH, 245, 15, 15, col::TEXT);
        ui::icon(g, ui::IC_KEYBOARD, 274, 15, 17, col::TEXT);
        g.fillCircle(303, 15, 10, col::WHITE);
        g.text(303, 7, "G", F_BODYB, rgb(66, 133, 244), AL_CENTER);
    }

    void drawSetup(Gfx& g) {
        g.fill(col::BG);
        ui::header(g, "Browser");
        if (plat::wifiState() != plat::NET_CONNECTED) {
            ui::emptyState(g, "Kein WLAN", "Der Browser braucht WLAN und einen PC im Heimnetz.");
            return;
        }
        if (searching) {
            ui::spinner(g, SCR_W / 2, 100, 14, col::ACCENT);
            g.text(SCR_W / 2, 126, "Suche Browser-Server im Heimnetz ...", F_BODY, col::MUTE, AL_CENTER);
            return;
        }
        ui::card(g, 10, 44, SCR_W - 20, 132);
        g.text(22, 52, status == 2 ? "Server antwortet nicht" : "Kein Browser-Server gefunden", F_BODYB,
               status == 2 ? col::BAD : col::TEXT);
        g.text(22, 76, "1. Auf dem PC von der Webseite", F_SMALL, col::MUTE);
        g.text(22, 92, "   \"CYD Browser-Server\" laden.", F_SMALL, col::MUTE);
        g.text(22, 110, "2. start-windows.bat (oder start.sh)", F_SMALL, col::MUTE);
        g.text(22, 126, "   starten und laufen lassen.", F_SMALL, col::MUTE);
        g.text(22, 146, "3. Hier \"Suchen\" tippen.", F_SMALL, col::MUTE);
        if (!host.empty()) g.textFit(22, 160, ("Adresse: " + host).c_str(), SCR_W - 44, F_SMALL, col::DIM);
        ui::button(g, 10, 190, 148, 38, "Suchen", col::ACCENT, col::WHITE);
        ui::button(g, 162, 190, 148, 38, "Adresse ...", col::CARD2);
    }

    void drawInput(Gfx& g) {
        g.fill(col::BG);
        const char* lab = mode == 1 ? "Google-Suche oder Adresse" : mode == 2 ? "Text an die Seite senden"
                                                                             : "Server-Adresse (z.B. 192.168.178.20:8090)";
        g.fillRect(0, 0, SCR_W, 32, col::BG2);
        g.line(10, 10, 20, 20, 2, col::MUTE);
        g.line(20, 10, 10, 20, 2, col::MUTE);
        g.textFit(34, 8, lab, SCR_W - 44, F_SMALL, col::MUTE);
        g.fillRoundRect(8, 40, SCR_W - 16, 34, 10, col::CARD);
        std::string show = txt + ((core::now / 500) % 2 ? "|" : " ");
        g.textFit(20, 49, show.c_str(), SCR_W - 40, F_BODY, col::TEXT, AL_LEFT);
        if (mode == 2) g.text(SCR_W / 2, 84, "Jede Taste geht sofort an die Seite", F_SMALL, col::DIM, AL_CENTER);
        else g.text(SCR_W / 2, 84, "Enter = los", F_SMALL, col::DIM, AL_CENTER);
        kb.draw(g);
    }

    void draw(Gfx& g) override {
        if (mode != 0) { drawInput(g); return; }
        if (status != 1 || plat::wifiState() != plat::NET_CONNECTED) { drawSetup(g); return; }
        if (g.bandY < TOP) { topBar(g); return; }
        // Seitenstreifen wird normal gezeichnet -> danach Bild neu aufs Display
        if (have) needRepaint = true, have = false, bgFrame = core::frameCount;
        g.fill(rgb(245, 246, 250));
        if (!lastLen) {
            ui::spinner(g, SCR_W / 2, 125, 14, col::ACCENT);
            g.text(SCR_W / 2, 150, "Verbinde mit dem PC ...", F_BODY, rgb(90, 96, 120), AL_CENTER);
            g.textFit(SCR_W / 2, 172, host.c_str(), 280, F_SMALL, rgb(120, 126, 150), AL_CENTER);
        }
    }

    // ── Bedienung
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
            if (mode == 1) {
                if (!txt.empty()) send("/go?q=" + urlEncode(txt));
            } else if (mode == 3) {
                std::string h = normHost(txt);
                plat::putStr("rbhost", h);
                connectTo(h);
            }
            leaveInput();
        }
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
        if (status != 1 || plat::wifiState() != plat::NET_CONNECTED) {
            if (e.type != TouchEv::TAP) return;
            if (ui::backHit(e)) { core::home(); return; }
            if (e.y >= 186 && e.x < SCR_W / 2) {
                plat::putStr("rbhost", "");
                host.clear();
                startSearch();
            } else if (e.y >= 186) {
                mode = 3;
                txt = host;
                kb.mode = 2;
                core::invalidate();
            }
            return;
        }
        if (e.y0 < TOP) {
            if (e.type != TouchEv::TAP) return;
            if (e.x < 28) { core::home(); return; }
            if (e.x < 54) send("/back");
            else if (e.x < 230) { mode = 1; txt.clear(); kb.mode = 0; core::invalidate(); }
            else if (e.x < 260) { wantForce = true; send("/reload"); }
            else if (e.x < 289) { mode = 2; txt.clear(); kb.mode = 0; core::invalidate(); }
            else send("/home");
            return;
        }
        // Seite: tippen = klicken, ziehen = scrollen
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
};
Browser browserInst;
}  // namespace

App* apps::browser() { return &browserInst; }
