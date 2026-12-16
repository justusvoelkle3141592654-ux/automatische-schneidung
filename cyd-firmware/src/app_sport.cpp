// Bundesliga: Spieltag mit Ergebnissen (auch live) und Tabelle.
// Quelle: OpenLigaDB (frei, ohne Schluessel). Lieblingsverein: in der Tabelle
// auf eine Zeile tippen (Einstellung "blteam").
#include "apps.h"
#include "plat.h"
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>
#include <vector>

namespace {

struct Match {
    std::string t1, t2, date, time;  // date "Sa 18.12."
    int id1 = 0, id2 = 0, g1 = -1, g2 = -1;
    bool finished = false, live = false;
};
struct Row {
    std::string name;
    int id = 0, games = 0, diff = 0, points = 0;
};

const char* WD[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};

int season() {
    if (!plat::timeValid()) return 2026;
    struct tm t;
    plat::localTime(t);
    int y = t.tm_year + 1900;
    return t.tm_mon >= 6 ? y : y - 1;  // Saison beginnt im Juli/August
}

class Sport : public App {
    int tab = 0;
    int day = 0;  // gezeigter Spieltag (0 = aktueller)
    int curDay = 0;
    std::vector<Match> matches, mIn;
    std::vector<Row> table, tIn;
    std::string dayName, dayIn;
    volatile bool ready = false;
    volatile int state = 0;
    uint32_t loadedAt = 0;
    ui::Scroller sc;

    int favTeam() const { return plat::getInt("blteam", 0); }

    bool pendingLoad = false;
    void load() {
        if (plat::wifiState() != plat::NET_CONNECTED) { state = 3; return; }
        state = 1;
        if (plat::backgroundBusy()) { pendingLoad = true; return; }  // spaeter nochmal (tick)
        pendingLoad = false;
        int t = tab, d = day, s = season();
        plat::runInBackground([this, t, d, s]() {
            std::vector<Match> mv;
            std::vector<Row> rv;
            std::string dn;
            int code;
            if (t == 0) {
                std::string url = "https://api.openligadb.de/getmatchdata/bl1";
                if (d > 0) url += "/" + std::to_string(s) + "/" + std::to_string(d);
                code = plat::httpGet(url, [&](plat::Reader& r, int) {
                    StaticJsonDocument<1024> filter;
                    JsonObject f = filter.createNestedObject();
                    f["matchDateTime"] = true; f["matchIsFinished"] = true;
                    f["group"]["groupName"] = true; f["group"]["groupOrderID"] = true;
                    f["team1"]["shortName"] = true; f["team1"]["teamId"] = true;
                    f["team2"]["shortName"] = true; f["team2"]["teamId"] = true;
                    f["matchResults"][0]["pointsTeam1"] = true; f["matchResults"][0]["pointsTeam2"] = true;
                    f["matchResults"][0]["resultOrderID"] = true;
                    f["goals"][0]["scoreTeam1"] = true; f["goals"][0]["scoreTeam2"] = true;
                    DynamicJsonDocument doc(12288);
                    if (deserializeJson(doc, r, DeserializationOption::Filter(filter))) return;
                    for (JsonObject o : doc.as<JsonArray>()) {
                        Match m;
                        m.t1 = o["team1"]["shortName"] | "";
                        m.t2 = o["team2"]["shortName"] | "";
                        m.id1 = o["team1"]["teamId"] | 0;
                        m.id2 = o["team2"]["teamId"] | 0;
                        std::string dt = o["matchDateTime"] | "";
                        if (dt.size() >= 16) {
                            struct tm tm = {};
                            tm.tm_year = atoi(dt.substr(0, 4).c_str()) - 1900;
                            tm.tm_mon = atoi(dt.substr(5, 2).c_str()) - 1;
                            tm.tm_mday = atoi(dt.substr(8, 2).c_str());
                            tm.tm_hour = 12;
                            mktime(&tm);
                            char b[16];
                            snprintf(b, sizeof b, "%s %d.%d.", WD[tm.tm_wday], tm.tm_mday, tm.tm_mon + 1);
                            m.date = b;
                            m.time = dt.substr(11, 5);
                        }
                        m.finished = o["matchIsFinished"] | false;
                        int bestOrder = -1;
                        for (JsonObject res : o["matchResults"].as<JsonArray>()) {
                            int ord = res["resultOrderID"] | 0;
                            if (ord > bestOrder) { bestOrder = ord; m.g1 = res["pointsTeam1"] | 0; m.g2 = res["pointsTeam2"] | 0; }
                        }
                        JsonArray goals = o["goals"].as<JsonArray>();
                        if (!m.finished && goals.size() > 0) {
                            JsonObject last = goals[goals.size() - 1];
                            m.g1 = last["scoreTeam1"] | 0; m.g2 = last["scoreTeam2"] | 0;
                        }
                        if (dn.empty()) dn = o["group"]["groupName"] | "";
                        if (d == 0 && dn.size()) curDayIn = o["group"]["groupOrderID"] | 0;
                        mv.push_back(m);
                    }
                });
            } else {
                std::string url = "https://api.openligadb.de/getbltable/bl1/" + std::to_string(s);
                code = plat::httpGet(url, [&](plat::Reader& r, int) {
                    StaticJsonDocument<1024> filter;
                    JsonObject f = filter.createNestedObject();
                    f["shortName"] = true; f["teamName"] = true; f["teamInfoId"] = true;
                    f["matches"] = true; f["goalDiff"] = true; f["points"] = true;
                    DynamicJsonDocument doc(8192);
                    if (deserializeJson(doc, r, DeserializationOption::Filter(filter))) return;
                    for (JsonObject o : doc.as<JsonArray>()) {
                        Row w;
                        w.name = o["shortName"] | "";
                        if (w.name.empty()) w.name = o["teamName"] | "";
                        w.id = o["teamInfoId"] | 0;
                        w.games = o["matches"] | 0;
                        w.diff = o["goalDiff"] | 0;
                        w.points = o["points"] | 0;
                        rv.push_back(w);
                    }
                });
            }
            plat::lock();
            mIn = mv; tIn = rv; dayIn = dn;
            okIn = code == 200 && (t == 0 ? !mv.empty() : !rv.empty());
            ready = true;
            plat::unlock();
            core::invalidate();
        });
    }
    int curDayIn = 0;
    bool okIn = false;

    void tabRect(int i, int& x, int& y, int& w, int& h) const {
        w = (SCR_W - 28) / 2; h = 26;
        x = 12 + i * (w + 4); y = 42;
    }

    void drawMatches(Gfx& g) {
        int top = 104;
        // Spieltag-Umschalter
        if (g.visible(0, 74, SCR_W, 26)) {
            g.fillCircleA(26, 87, 11, rgb(0, 0, 0), 120);
            g.fillCircleA(SCR_W - 26, 87, 11, rgb(0, 0, 0), 120);
            g.line(29, 81, 23, 87, 2, col::TEXT); g.line(23, 87, 29, 93, 2, col::TEXT);
            g.line(SCR_W - 29, 81, SCR_W - 23, 87, 2, col::TEXT); g.line(SCR_W - 23, 87, SCR_W - 29, 93, 2, col::TEXT);
            ui::shadowText(g, SCR_W / 2, 79, dayName.c_str(), F_BODYB, col::TEXT, AL_CENTER);
        }
        g.setClip(0, top - 2, SCR_W, SCR_H - top + 2);
        int y = top - (int)sc.offset;
        std::string lastDate;
        int fav = favTeam();
        for (auto& m : matches) {
            if (m.date != lastDate) {
                if (g.visible(0, y, SCR_W, 18)) g.text(14, y + 2, m.date.c_str(), F_SMALL, col::MUTE);
                lastDate = m.date;
                y += 18;
            }
            if (g.visible(0, y, SCR_W, 32)) {
                bool isFav = fav && (m.id1 == fav || m.id2 == fav);
                ui::glass(g, 8, y, SCR_W - 16, 28, 8, isFav ? 230 : 185);
                if (isFav) g.fillRoundRect(8, y + 6, 3, 16, 1, col::WARN);
                int cx = SCR_W / 2;
                g.textFit(cx - 30, y + 7, m.t1.c_str(), cx - 50, F_BODY, col::TEXT, AL_RIGHT);
                g.textFit(cx + 30, y + 7, m.t2.c_str(), cx - 50, F_BODY, col::TEXT);
                if (m.g1 >= 0) {
                    char b[12];
                    snprintf(b, sizeof b, "%d:%d", m.g1, m.g2);
                    uint16_t bg = m.finished ? rgb(40, 50, 80) : rgb(200, 40, 60);
                    g.fillRoundRect(cx - 24, y + 4, 48, 20, 6, bg);
                    g.text(cx, y + 6, b, F_BODYB, col::WHITE, AL_CENTER);
                } else {
                    g.text(cx, y + 8, m.time.c_str(), F_SMALL, col::MUTE, AL_CENTER);
                }
            }
            y += 32;
        }
        sc.viewH = SCR_H - top;
        sc.contentH = y + (int)sc.offset - top + 4;
        g.resetClip();
    }

    void drawTable(Gfx& g) {
        int top = 74;
        g.setClip(0, top, SCR_W, SCR_H - top);
        int y = top - (int)sc.offset;
        int fav = favTeam();
        if (g.visible(0, y, SCR_W, 18)) {
            g.text(SCR_W - 16, y + 2, "Pkt", F_SMALL, col::MUTE, AL_RIGHT);
            g.text(SCR_W - 54, y + 2, "Diff", F_SMALL, col::MUTE, AL_RIGHT);
            g.text(SCR_W - 92, y + 2, "Sp", F_SMALL, col::MUTE, AL_RIGHT);
        }
        y += 18;
        for (size_t i = 0; i < table.size(); i++) {
            const Row& w = table[i];
            if (g.visible(0, y, SCR_W, 24)) {
                bool isFav = w.id == fav;
                uint16_t zone = i < 4 ? rgb(60, 140, 255) : i < 6 ? rgb(255, 160, 60) : i >= table.size() - 2 ? col::BAD
                               : i == table.size() - 3 ? rgb(255, 120, 120) : 0;
                if (isFav) g.fillRoundRectA(8, y, SCR_W - 16, 22, 6, col::WARN, 70);
                else if (i % 2 == 0) g.fillRoundRectA(8, y, SCR_W - 16, 22, 6, rgb(0, 0, 0), 90);
                if (zone) g.fillRect(8, y + 4, 3, 14, zone);
                char b[12];
                snprintf(b, sizeof b, "%d", (int)i + 1);
                g.text(32, y + 4, b, F_BODYB, col::MUTE, AL_RIGHT);
                g.textFit(42, y + 4, w.name.c_str(), SCR_W - 150, F_BODY, col::TEXT);
                snprintf(b, sizeof b, "%d", w.games);
                g.text(SCR_W - 92, y + 4, b, F_BODY, col::MUTE, AL_RIGHT);
                snprintf(b, sizeof b, "%+d", w.diff);
                g.text(SCR_W - 54, y + 4, b, F_BODY, col::MUTE, AL_RIGHT);
                snprintf(b, sizeof b, "%d", w.points);
                g.text(SCR_W - 16, y + 4, b, F_BODYB, col::TEXT, AL_RIGHT);
            }
            y += 24;
        }
        if (g.visible(0, y, SCR_W, 20)) g.text(14, y + 4, "Tippe auf einen Verein = Lieblingsverein", F_SMALL, col::DIM);
        sc.viewH = SCR_H - top;
        sc.contentH = (int)table.size() * 24 + 46;
        g.resetClip();
    }

public:
    const char* name() override { return "Bundesliga"; }
    bool portraitOK() override { return true; }
    void enter() override {
        sc.reset();
        if (state != 1 && (loadedAt == 0 || core::now - loadedAt > 120000)) { day = 0; load(); }
    }
    bool animated() override { return state == 1 || sc.tick(); }
    void tick() override {
        if (pendingLoad && !plat::backgroundBusy()) load();
        if (ready) {
            plat::lock();
            if (okIn) {
                if (tab == 0) { matches = mIn; dayName = dayIn; if (day == 0 && curDayIn) curDay = day = curDayIn; }
                else table = tIn;
                loadedAt = core::now;
            }
            state = okIn ? 2 : 3;
            ready = false;
            plat::unlock();
            core::invalidate();
        }
        // laufende Spiele jede Minute aktualisieren
        if (state == 2 && tab == 0 && core::now - loadedAt > 60000) {
            bool live = false;
            for (auto& m : matches) live |= !m.finished && m.g1 >= 0;
            if (live) load();
        }
    }
    void draw(Gfx& g) override {
        ui::header(g, "Bundesliga");
        const char* T[2] = {"Spieltag", "Tabelle"};
        for (int i = 0; i < 2; i++) {
            int x, y, w, h;
            tabRect(i, x, y, w, h);
            ui::pill(g, x, y, w, h, T[i], tab == i);
        }
        bool empty = tab == 0 ? matches.empty() : table.empty();
        if (empty) {
            if (state == 1) ui::spinner(g, SCR_W / 2, 140, 14, col::ACCENT);
            else ui::emptyState(g, "Keine Daten", plat::wifiState() != plat::NET_CONNECTED ? "Verbinde den CYD mit dem WLAN."
                                                                                       : "Tippe, um es erneut zu versuchen.", 110);
            return;
        }
        if (tab == 0) drawMatches(g);
        else drawTable(g);
        if (state == 1) ui::spinner(g, SCR_W - 18, 30, 6, col::ACCENT);
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type == TouchEv::TAP && e.y >= 38 && e.y < 72) {
            for (int i = 0; i < 2; i++) {
                int x, y, w, h;
                tabRect(i, x, y, w, h);
                if (hit(e, x, y - 4, w, h + 8) && tab != i) { tab = i; sc.reset(); load(); }
            }
            core::invalidate();
            return;
        }
        bool empty = tab == 0 ? matches.empty() : table.empty();
        if (empty) { if (e.type == TouchEv::TAP && state != 1) load(); core::invalidate(); return; }
        if (tab == 0 && e.type == TouchEv::TAP && e.y >= 72 && e.y < 102) {
            if (e.x < 60 && day > 1) { day--; sc.reset(); load(); }
            else if (e.x > SCR_W - 60 && day < 34) { day++; sc.reset(); load(); }
            core::invalidate();
            return;
        }
        bool used = sc.handle(e);
        if (!used && tab == 1 && e.type == TouchEv::TAP) {
            int i = (e.y - 74 - 18 + (int)sc.offset) / 24;
            if (i >= 0 && i < (int)table.size()) {
                int id = table[i].id;
                plat::putInt("blteam", favTeam() == id ? 0 : id);
                core::toast(favTeam() ? table[i].name + " ist dein Verein" : "Lieblingsverein entfernt");
                core::invalidate();
            }
        }
    }
};
Sport inst;
}  // namespace

App* apps::sport() { return &inst; }
