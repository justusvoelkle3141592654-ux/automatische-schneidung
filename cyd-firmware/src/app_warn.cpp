// Unwetter & Pollen: amtliche Warnungen des DWD (ueber Bright Sky, frei) fuer
// den eingestellten Ort und der Pollenflug-Gefahrenindex des DWD
// (Teilregion, Standard 41 = Rheinisch-Westfaelisches Tiefland mit Juelich).
#include "apps.h"
#include "plat.h"
#include "textutil.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace {

struct Alert {
    std::string event, headline, desc, from, to;
    int sev = 0;  // 0 gering, 1 maessig, 2 schwer, 3 extrem
    std::vector<std::string> lines;  // umgebrochene Beschreibung (lazy)
    int wrapW = 0;
};
struct Pollen {
    const char* name;
    const char* key;
    int today = 0, tomorrow = 0;  // 0..6 (0, 0-1, 1, 1-2, 2, 2-3, 3)
};

int levelOf(const char* s) {
    if (!s) return 0;
    static const char* L[7] = {"0", "0-1", "1", "1-2", "2", "2-3", "3"};
    for (int i = 0; i < 7; i++) if (!strcmp(s, L[i])) return i;
    return 0;
}
uint16_t sevCol(int s) {
    switch (s) {
        case 1: return rgb(255, 150, 40);
        case 2: return rgb(230, 50, 60);
        case 3: return rgb(170, 60, 200);
        default: return rgb(240, 200, 60);
    }
}
std::string whenText(const std::string& iso) {
    // "2026-12-16T18:00:00+01:00" -> "16.12. 18:00"
    return isoDay(iso) + " " + isoTime(iso);
}

class Warn : public App {
    int tab = 0;
    std::vector<Alert> alerts, aIn;
    std::string place, placeIn;
    Pollen pol[8] = {{"Hasel", "Hasel"}, {"Erle", "Erle"}, {"Esche", "Esche"}, {"Birke", "Birke"},
                     {"Gräser", "Graeser"}, {"Roggen", "Roggen"}, {"Beifuß", "Beifuss"}, {"Ambrosia", "Ambrosia"}};
    int polIn[8][2];
    std::string region, regionIn;
    volatile bool ready = false;
    bool okIn = false, polLoaded = false, alertsLoaded = false;
    volatile int state = 0;
    uint32_t loadedAt = 0;
    int open = -1;  // aufgeklappte Warnung
    ui::Scroller sc;

    bool pendingLoad = false;
    void load() {
        if (plat::wifiState() != plat::NET_CONNECTED) { state = 3; return; }
        state = 1;
        if (plat::backgroundBusy()) { pendingLoad = true; return; }  // spaeter nochmal (tick)
        pendingLoad = false;
        int t = tab;
        std::string lat = plat::getStr("lat", "50.9224"), lon = plat::getStr("lon", "6.3583");
        int reg = plat::getInt("pollreg", 41);
        plat::runInBackground([this, t, lat, lon, reg]() {
            std::vector<Alert> av;
            std::string pl, rg;
            int pv[8][2] = {};
            bool ok = false;
            if (t == 0) {
                int code = plat::httpGet("https://api.brightsky.dev/alerts?lat=" + lat + "&lon=" + lon, [&](plat::Reader& r, int) {
                    StaticJsonDocument<1024> filter;
                    JsonObject f = filter["alerts"].createNestedObject();
                    f["severity"] = true; f["event_de"] = true; f["headline_de"] = true;
                    f["description_de"] = true; f["onset"] = true; f["expires"] = true;
                    filter["location"]["name"] = true;
                    DynamicJsonDocument doc(12288);
                    if (deserializeJson(doc, r, DeserializationOption::Filter(filter))) return;
                    for (JsonObject o : doc["alerts"].as<JsonArray>()) {
                        Alert a;
                        std::string sv = o["severity"] | "minor";
                        a.sev = sv == "moderate" ? 1 : sv == "severe" ? 2 : sv == "extreme" ? 3 : 0;
                        a.event = o["event_de"] | "";
                        a.headline = o["headline_de"] | "";
                        a.desc = o["description_de"] | "";
                        a.from = o["onset"] | "";
                        a.to = o["expires"] | "";
                        av.push_back(a);
                    }
                    pl = doc["location"]["name"] | "";
                    ok = true;
                });
                ok = ok && code == 200;
            } else {
                // Datei enthaelt alle Regionen: Eintrag fuer Eintrag lesen (wenig Speicher)
                int code = plat::httpGet("https://opendata.dwd.de/climate_environment/health/alerts/s31fg.json", [&](plat::Reader& r, int) {
                    if (!r.find("\"content\"")) return;
                    if (r.skipUntil("[") != '[') return;
                    StaticJsonDocument<1024> filter;
                    filter["partregion_id"] = true; filter["region_id"] = true;
                    filter["partregion_name"] = true; filter["region_name"] = true;
                    filter["Pollen"] = true;
                    for (int n = 0; n < 60; n++) {
                        DynamicJsonDocument doc(3072);
                        if (deserializeJson(doc, r, DeserializationOption::Filter(filter))) return;
                        JsonObject o = doc.as<JsonObject>();
                        int pid = o["partregion_id"] | -1, rid = o["region_id"] | -1;
                        if (pid == reg || (pid == -1 && rid == reg)) {
                            std::string pn = o["partregion_name"] | "";
                            rg = pn.empty() ? (const char*)(o["region_name"] | "") : pn;
                            for (int i = 0; i < 8; i++) {
                                JsonObject p = o["Pollen"][pol[i].key];
                                pv[i][0] = levelOf(p["today"] | "0");
                                pv[i][1] = levelOf(p["tomorrow"] | "0");
                            }
                            ok = true;
                            return;
                        }
                        if (r.skipUntil(",]") != ',') return;
                    }
                });
                ok = ok && code == 200;
            }
            plat::lock();
            if (t == 0) { aIn = av; placeIn = pl; }
            else { memcpy(polIn, pv, sizeof pv); regionIn = rg; }
            okIn = ok;
            loadTab = t;
            ready = true;
            plat::unlock();
            core::invalidate();
        });
    }
    int loadTab = 0;

    void tabRect(int i, int& x, int& y, int& w, int& h) const {
        w = (SCR_W - 28) / 2; h = 26;
        x = 12 + i * (w + 4); y = 42;
    }

    void drawAlerts(Gfx& g) {
        int top = 76;
        if (alerts.empty()) {
            int cy = (top + SCR_H) / 2 - 20;
            g.fillCircleA(SCR_W / 2, cy, 30, col::GOOD, 200);
            g.line(SCR_W / 2 - 13, cy + 1, SCR_W / 2 - 3, cy + 11, 5, col::WHITE);
            g.line(SCR_W / 2 - 3, cy + 11, SCR_W / 2 + 15, cy - 10, 5, col::WHITE);
            ui::shadowText(g, SCR_W / 2, cy + 42, "Keine Warnungen", F_MED, col::TEXT, AL_CENTER);
            if (!place.empty()) ui::shadowText(g, SCR_W / 2, cy + 64, place.c_str(), F_BODY, col::MUTE, AL_CENTER);
            return;
        }
        g.setClip(0, top, SCR_W, SCR_H - top);
        int y = top - (int)sc.offset;
        int w = SCR_W - 16;
        for (size_t i = 0; i < alerts.size(); i++) {
            Alert& a = alerts[i];
            bool op = open == (int)i;
            if (op && a.wrapW != w - 24) { a.lines = wrapLines(a.desc.c_str(), w - 24, F_BODY, 14); a.wrapW = w - 24; }
            int h = 52 + (op ? (int)a.lines.size() * 16 + 8 : 0);
            if (g.visible(0, y, SCR_W, h)) {
                ui::glass(g, 8, y, w, h, 10, 205);
                g.fillRoundRect(8, y, 6, h, 3, sevCol(a.sev));
                g.textFit(22, y + 6, a.event.c_str(), w - 30, F_BODYB, sevCol(a.sev));
                std::string t = whenText(a.from) + " – " + whenText(a.to);
                g.textFit(22, y + 26, t.c_str(), w - 30, F_SMALL, col::MUTE);
                if (op) {
                    int ly = y + 48;
                    for (auto& l : a.lines) { g.text(22, ly, l, F_BODY, col::TEXT); ly += 16; }
                }
            }
            y += h + 6;
        }
        sc.viewH = SCR_H - top;
        sc.contentH = y + (int)sc.offset - top;
        g.resetClip();
    }

    void drawPollen(Gfx& g) {
        int top = 76;
        if (!polLoaded) return;
        ui::shadowText(g, 14, top, region.c_str(), F_SMALL, col::MUTE);
        int lx = 14, bx = isPortrait() ? 86 : 100, bw = (SCR_W - bx - 14 - 6) / 2;
        g.text(bx + bw / 2, top + 16, "Heute", F_SMALL, col::MUTE, AL_CENTER);
        g.text(bx + bw + 6 + bw / 2, top + 16, "Morgen", F_SMALL, col::MUTE, AL_CENTER);
        top += 16;
        int rowH = (SCR_H - top - 18) / 8;
        static const char* LV[7] = {"keine", "gering", "gering", "mittel", "mittel", "hoch", "hoch"};
        for (int i = 0; i < 8; i++) {
            int y = top + 16 + i * rowH;
            if (!g.visible(0, y, SCR_W, rowH)) continue;
            ui::shadowText(g, lx, y + (rowH - 15) / 2, pol[i].name, F_BODYB, col::TEXT);
            for (int d = 0; d < 2; d++) {
                int v = d == 0 ? pol[i].today : pol[i].tomorrow;
                int x = bx + d * (bw + 6);
                int bh = rowH - 6;
                g.fillRoundRectA(x, y + 3, bw, bh, 6, rgb(0, 0, 0), 110);
                if (v > 0) {
                    uint16_t c = v <= 2 ? rgb(120, 210, 90) : v <= 4 ? rgb(250, 190, 50) : rgb(240, 70, 60);
                    g.fillRoundRect(x, y + 3, bw * v / 6, bh, 6, c);
                }
                g.text(x + bw / 2, y + 3 + (bh - 13) / 2, LV[v], F_SMALL, col::WHITE, AL_CENTER);
            }
        }
    }

public:
    const char* name() override { return "Unwetter"; }
    bool portraitOK() override { return true; }
    void enter() override {
        sc.reset();
        open = -1;
        if (state != 1 && (loadedAt == 0 || core::now - loadedAt > 10 * 60000)) load();
    }
    bool animated() override { return state == 1 || sc.tick(); }
    void tick() override {
        if (pendingLoad && !plat::backgroundBusy()) load();
        if (!ready) return;
        plat::lock();
        if (okIn) {
            if (loadTab == 0) { alerts = aIn; place = placeIn; alertsLoaded = true; }
            else {
                for (int i = 0; i < 8; i++) { pol[i].today = polIn[i][0]; pol[i].tomorrow = polIn[i][1]; }
                region = "Pollenflug · " + regionIn;
                polLoaded = true;
            }
            loadedAt = core::now;
        }
        state = okIn ? 2 : 3;
        ready = false;
        plat::unlock();
        core::invalidate();
    }
    void draw(Gfx& g) override {
        ui::header(g, "Unwetter & Pollen");
        const char* T[2] = {"Warnungen", "Pollen"};
        for (int i = 0; i < 2; i++) {
            int x, y, w, h;
            tabRect(i, x, y, w, h);
            ui::pill(g, x, y, w, h, T[i], tab == i);
        }
        bool have = tab == 0 ? alertsLoaded : polLoaded;
        if (state == 1 && !have) { ui::spinner(g, SCR_W / 2, 150, 14, col::ACCENT); return; }
        if (state == 3 && !have) {
            ui::emptyState(g, "Keine Daten", plat::wifiState() != plat::NET_CONNECTED ? "Verbinde den CYD mit dem WLAN."
                                                                                   : "Tippe, um es erneut zu versuchen.", 110);
            return;
        }
        if (tab == 0) drawAlerts(g);
        else drawPollen(g);
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type == TouchEv::TAP && e.y >= 38 && e.y < 72) {
            for (int i = 0; i < 2; i++) {
                int x, y, w, h;
                tabRect(i, x, y, w, h);
                if (hit(e, x, y - 4, w, h + 8) && tab != i) {
                    tab = i; sc.reset();
                    if (tab == 1 ? !polLoaded : true) load();
                }
            }
            core::invalidate();
            return;
        }
        if (state == 3 && e.type == TouchEv::TAP) { load(); core::invalidate(); return; }
        if (tab != 0) return;
        bool used = sc.handle(e);
        if (!used && e.type == TouchEv::TAP) {
            int y = 76 - (int)sc.offset;
            for (size_t i = 0; i < alerts.size(); i++) {
                int h = 52 + (open == (int)i ? (int)alerts[i].lines.size() * 16 + 8 : 0);
                if (e.y >= y && e.y < y + h) { open = open == (int)i ? -1 : (int)i; core::invalidate(); return; }
                y += h + 6;
            }
        }
    }
};
Warn inst;
}  // namespace

App* apps::warn() { return &inst; }
