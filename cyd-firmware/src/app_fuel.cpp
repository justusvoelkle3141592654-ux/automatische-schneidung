// Spritpreise in Juelich (Markttransparenzstelle ueber Tankerkoenig).
// Hinweis: Fuer deutsche Live-Spritpreise gibt es keine Quelle ganz ohne
// Schluessel. Ein kostenloser Tankerkoenig-Schluessel kann im Browser
// (http://cyd.local) eingetragen werden – auf dem Geraet muss nichts getippt werden.
#include "apps.h"
#include "plat.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <vector>

namespace {

struct Station {
    std::string brand, name, street;
    float dist = 0, e5 = 0, e10 = 0, diesel = 0;
    bool open = false;
};

class Fuel : public App {
    std::vector<Station> st, incoming;
    volatile bool ready = false;
    volatile int state = 0;  // 0 nie, 1 laedt, 2 ok, 3 Fehler, 4 kein Schluessel
    std::string err;
    int kind = 0;  // 0 E5, 1 E10, 2 Diesel
    uint32_t at = 0;
    ui::Scroller sc;

    float price(const Station& s) const { return kind == 0 ? s.e5 : kind == 1 ? s.e10 : s.diesel; }

    bool pendingLoad = false;
    void load() {
        std::string key = plat::getStr("tkkey", "");
        if (key.empty()) { state = 4; return; }
        if (plat::wifiState() != plat::NET_CONNECTED) { if (st.empty()) state = 3; return; }
        state = 1;
        if (plat::backgroundBusy()) { pendingLoad = true; return; }  // spaeter nochmal (tick)
        pendingLoad = false;
        std::string lat = plat::getStr("lat", "50.9224"), lon = plat::getStr("lon", "6.3583");
        std::string url = "https://creativecommons.tankerkoenig.de/json/list.php?lat=" + lat + "&lng=" + lon +
                          "&rad=6&sort=dist&type=all&apikey=" + key;
        plat::runInBackground([this, url]() {
            std::vector<Station> v;
            std::string e;
            int code = plat::httpGet(url, [&](plat::Reader& r, int) {
                DynamicJsonDocument doc(16384);
                if (deserializeJson(doc, r)) { e = "Antwort unlesbar"; return; }
                if (!(doc["ok"] | false)) { e = doc["message"] | "Fehler"; return; }
                for (JsonObject o : doc["stations"].as<JsonArray>()) {
                    Station s;
                    s.brand = o["brand"] | "";
                    s.name = o["name"] | "";
                    std::string street = o["street"] | "";
                    std::string nr = o["houseNumber"] | "";
                    s.street = street + (nr.empty() ? "" : " " + nr);
                    s.dist = o["dist"] | 0.f;
                    s.e5 = o["e5"] | 0.f;
                    s.e10 = o["e10"] | 0.f;
                    s.diesel = o["diesel"] | 0.f;
                    s.open = o["isOpen"] | false;
                    if (s.brand.empty()) s.brand = s.name;
                    v.push_back(s);
                }
            });
            plat::lock();
            incoming = v;
            err = e;
            state = (code == 200 && !v.empty()) ? 2 : 3;
            ready = true;
            plat::unlock();
            core::invalidate();
        });
    }

    void sortList() {
        std::stable_sort(st.begin(), st.end(), [this](const Station& a, const Station& b) {
            float pa = price(a), pb = price(b);
            bool va = pa > 0 && a.open, vb = pb > 0 && b.open;
            if (va != vb) return va;
            return pa < pb;
        });
    }

public:
    const char* name() override { return "Sprit"; }
    void enter() override {
        sc.reset();
        if (st.empty() || core::now - at > 5 * 60000) load();
    }
    bool animated() override { return state == 1 || sc.tick(); }
    void tick() override {
        if (pendingLoad && !plat::backgroundBusy()) load();
        if (ready) {
            plat::lock();
            if (!incoming.empty()) { st = incoming; at = core::now; }
            ready = false;
            plat::unlock();
            sortList();
            core::invalidate();
        }
    }

    void priceText(Gfx& g, int rx, int y, float p, uint16_t c) {
        // deutsche Schreibweise: 1,74⁹
        char b[16];
        int cents = (int)lroundf(p * 1000);
        snprintf(b, sizeof b, "%d,%02d", cents / 1000, (cents / 10) % 100);
        char sup[4];
        snprintf(sup, sizeof sup, "%d", cents % 10);
        int sw = textWidth(sup, F_BODYB);
        g.text(rx - sw, y - 2, sup, F_BODYB, c);
        g.text(rx - sw - 1, y, b, F_TITLE, c, AL_RIGHT);
    }

    void draw(Gfx& g) override {
        ui::header(g, "Spritpreise · Jülich");
        if (state == 4) {
            g.text(SCR_W / 2, 50, "Einmal Schlüssel eintragen", F_MED, col::TEXT, AL_CENTER);
            auto ls = wrapLines("Für deutsche Live-Spritpreise gibt es leider keine Quelle ganz ohne Schlüssel. "
                                "Der Schlüssel von tankerkoenig.de ist kostenlos (amtliche Daten der "
                                "Markttransparenzstelle).", SCR_W - 40, F_BODY, 6);
            int y = 76;
            for (auto& l : ls) { g.text(20, y, l, F_BODY, col::MUTE); y += 17; }
            ui::card(g, 10, y + 6, SCR_W - 20, 62, col::CARD, 10);
            g.text(22, y + 12, "1. tankerkoenig.de → API-Key anfordern", F_BODY, col::TEXT);
            g.text(22, y + 30, "2. Im Browser http://cyd.local öffnen", F_BODY, col::TEXT);
            g.text(22, y + 48 - 2, "3. Schlüssel einfügen – fertig", F_BODY, col::TEXT);
            return;
        }
        const char* kinds[3] = {"Super E5", "Super E10", "Diesel"};
        for (int i = 0; i < 3; i++) ui::pill(g, 14 + i * 100, 42, 92, 22, kinds[i], kind == i);
        if (st.empty()) {
            if (state == 1) {
                ui::spinner(g, SCR_W / 2, 140, 14, col::ACCENT);
                g.text(SCR_W / 2, 166, "Lade Preise ...", F_BODY, col::MUTE, AL_CENTER);
            } else {
                std::string sub = err.empty() ? "Tippe hier, um es erneut zu versuchen." : err;
                if (plat::wifiState() != plat::NET_CONNECTED) sub = "Verbinde den CYD zuerst mit dem WLAN.";
                ui::emptyState(g, "Keine Preise", sub.c_str(), 110);
            }
            return;
        }
        g.setClip(0, 70, SCR_W, SCR_H - 70);
        int y = 72 - (int)sc.offset;
        float best = 0;
        for (auto& s : st) if (s.open && price(s) > 0) { best = price(s); break; }
        for (size_t i = 0; i < st.size(); i++, y += 50) {
            if (!g.visible(0, y, SCR_W, 50)) continue;
            const Station& s = st[i];
            float p = price(s);
            bool cheapest = p > 0 && s.open && fabsf(p - best) < 0.0005f;
            ui::card(g, 10, y, SCR_W - 20, 46, cheapest ? rgb(22, 52, 40) : col::CARD, 10);
            g.textFit(22, y + 6, s.brand.c_str(), 180, F_BODYB, col::TEXT);
            char b[64];
            snprintf(b, sizeof b, "%s · %.1f km", s.street.c_str(), s.dist);
            g.textFit(22, y + 25, b, 190, F_SMALL, col::MUTE);
            if (!s.open) g.text(SCR_W - 22, y + 14, "geschlossen", F_SMALL, col::DIM, AL_RIGHT);
            else if (p <= 0) g.text(SCR_W - 22, y + 14, "–", F_MED, col::DIM, AL_RIGHT);
            else priceText(g, SCR_W - 22, y + 11, p, cheapest ? col::GOOD : col::TEXT);
        }
        sc.viewH = SCR_H - 70;
        sc.contentH = (int)st.size() * 50 + 30;
        std::string foot = "Quelle: MTS-K über Tankerkönig (CC BY 4.0)";
        g.text(14, y + 6, foot, F_SMALL, col::DIM);
        g.resetClip();
    }

    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (state == 4) return;
        if (e.type == TouchEv::TAP && e.y >= 38 && e.y < 68) {
            int k = (e.x - 14) / 100;
            if (k >= 0 && k < 3) { kind = k; sortList(); sc.reset(); }
            core::invalidate();
            return;
        }
        if (st.empty() && e.type == TouchEv::TAP && state != 1) { load(); core::invalidate(); return; }
        if (e.y0 >= 70) sc.handle(e);
    }
};
Fuel inst;
}  // namespace

App* apps::fuel() { return &inst; }
