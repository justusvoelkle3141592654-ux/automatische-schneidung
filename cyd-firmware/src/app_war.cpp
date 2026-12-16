// Kriegszaehler: Opferzahlen ausgewaehlter Kriege mit Quelle und Stand.
// Eingebaute Daten + Aktualisierung aus web/data/kriege.json (GitHub Pages)
// + fuer die Ukraine die taeglich aktualisierte Angabe des ukrainischen
// Generalstabs (russianwarship.rip, frei, ohne Schluessel).
#include "apps.h"
#include "plat.h"
#include "textutil.h"
#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>

namespace {

struct Stat {
    std::string label, prefix, source, asof;
    long long value;
};
struct Conflict {
    std::string name, start, end, note;
    std::vector<Stat> stats;
};

// Eingebaute Grunddaten (gerundete Mindestwerte; werden online aktualisiert)
const char* BUILTIN = R"JSON({"stand":"Mitte 2026","konflikte":[
{"name":"Russland – Ukraine","start":"2022-02-24","ende":"","hinweis":"Die tatsächlichen Zahlen liegen nach Einschätzung der UN deutlich höher.",
 "zahlen":[
  {"label":"Getötete Zivilisten (UN-verifiziert)","wert":14000,"praefix":"mind.","quelle":"UN-Menschenrechtsbüro OHCHR","stand":"Ende 2025"},
  {"label":"Verletzte Zivilisten (UN-verifiziert)","wert":35000,"praefix":"mind.","quelle":"UN-Menschenrechtsbüro OHCHR","stand":"Ende 2025"},
  {"label":"Getötete russische Soldaten (namentlich belegt)","wert":120000,"praefix":"mehr als","quelle":"BBC Russisch / Mediazona","stand":"Herbst 2025"},
  {"label":"Getötete ukrainische Soldaten (offiziell)","wert":46000,"praefix":"","quelle":"Präsident Selenskyj","stand":"Feb. 2025"}]},
{"name":"Gaza-Krieg","start":"2023-10-07","ende":"","hinweis":"Seit 10.10.2025 gilt eine brüchige Waffenruhe. Zahlen aus Gaza stammen vom dortigen Gesundheitsministerium.",
 "zahlen":[
  {"label":"Getötete im Gazastreifen","wert":68000,"praefix":"mehr als","quelle":"Gesundheitsministerium Gaza","stand":"Okt. 2025"},
  {"label":"Getötete in Israel am 7. Oktober 2023","wert":1200,"praefix":"ca.","quelle":"Israelische Behörden","stand":"2023"}]},
{"name":"Israel – Iran (Zwölftagekrieg)","start":"2025-06-13","ende":"2025-06-24","hinweis":"Kurzer Krieg mit Luftangriffen auf beiden Seiten, beendet durch eine Waffenruhe.",
 "zahlen":[
  {"label":"Getötete im Iran","wert":1000,"praefix":"mehr als","quelle":"Iranische Behörden","stand":"Juli 2025"},
  {"label":"Getötete in Israel","wert":28,"praefix":"","quelle":"Israelische Behörden","stand":"Juni 2025"}]},
{"name":"Bürgerkrieg im Sudan","start":"2023-04-15","ende":"","hinweis":"Eine der größten humanitären Katastrophen weltweit; genaue Zahlen sind kaum zu ermitteln.",
 "zahlen":[
  {"label":"Getötete (Schätzung)","wert":150000,"praefix":"bis zu","quelle":"Schätzung US-Sondergesandter","stand":"2024"},
  {"label":"Vertriebene Menschen","wert":12000000,"praefix":"mehr als","quelle":"UNHCR / IOM","stand":"2025"}]}
]})JSON";

const char* ONLINE_URL = "https://justusvoelkle3141592654-ux.github.io/automatische-schneidung/data/kriege.json";

std::vector<Conflict> parse(plat::Reader* r, const char* str, std::string& stand) {
    std::vector<Conflict> out;
    DynamicJsonDocument doc(8192);
    DeserializationError err = r ? deserializeJson(doc, *r) : deserializeJson(doc, str);
    if (err) return out;
    stand = doc["stand"] | "";
    for (JsonObject k : doc["konflikte"].as<JsonArray>()) {
        Conflict c;
        c.name = k["name"] | "";
        c.start = k["start"] | "";
        c.end = k["ende"] | "";
        c.note = k["hinweis"] | "";
        for (JsonObject z : k["zahlen"].as<JsonArray>()) {
            Stat s;
            s.label = z["label"] | "";
            s.prefix = z["praefix"] | "";
            s.source = z["quelle"] | "";
            s.asof = z["stand"] | "";
            s.value = z["wert"] | 0LL;
            c.stats.push_back(s);
        }
        if (!c.name.empty()) out.push_back(c);
    }
    return out;
}

long daysFrom(const std::string& iso) {
    if (iso.size() < 10) return 0;
    auto dn = [](int y, int m, int d) {  // Tage seit Epoche
        y -= m <= 2;
        long era = (y >= 0 ? y : y - 399) / 400;
        long yoe = y - era * 400;
        long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097 + doe - 719468;
    };
    long s = dn(atoi(iso.c_str()), atoi(iso.c_str() + 5), atoi(iso.c_str() + 8));
    struct tm t;
    plat::localTime(t);
    long now = dn(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
    return now - s + 1;
}

class War : public App {
    std::vector<Conflict> list;
    std::string stand;
    int sel = 0;
    uint32_t animStart = 0;
    ui::Scroller sc;
    // Live-Angabe Ukraine
    volatile bool liveReady = false;
    long long livePers = 0, liveInc = 0;
    std::string liveDate;
    volatile int liveState = 0;
    bool onlineTried = false;
    std::vector<Conflict> incoming;
    std::string incomingStand;
    volatile bool incomingReady = false;

    void tryOnline() {
        if (!onlineTried && plat::wifiState() == plat::NET_CONNECTED && !plat::backgroundBusy()) {
            onlineTried = true;
            liveState = 1;
            plat::runInBackground([this]() {
                std::string st;
                std::vector<Conflict> v;
                plat::httpGet(ONLINE_URL, [&](plat::Reader& r, int) { v = parse(&r, nullptr, st); });
                long long p = 0, inc = 0;
                std::string d;
                int code = plat::httpGet("https://russianwarship.rip/api/v2/statistics/latest", [&](plat::Reader& r, int) {
                    StaticJsonDocument<256> f;
                    f["data"]["date"] = true;
                    f["data"]["stats"]["personnel_units"] = true;
                    f["data"]["increase"]["personnel_units"] = true;
                    DynamicJsonDocument doc(1024);
                    if (deserializeJson(doc, r, DeserializationOption::Filter(f))) return;
                    p = doc["data"]["stats"]["personnel_units"] | 0LL;
                    inc = doc["data"]["increase"]["personnel_units"] | 0LL;
                    d = doc["data"]["date"] | "";
                });
                plat::lock();
                if (!v.empty()) { incoming = v; incomingStand = st; incomingReady = true; }
                livePers = p; liveInc = inc; liveDate = d;
                liveState = (code == 200 && p > 0) ? 2 : 3;
                liveReady = true;
                plat::unlock();
                core::invalidate();
            });
        }
    }

public:
    const char* name() override { return "Kriege"; }
    void enter() override {
        if (list.empty()) list = parse(nullptr, BUILTIN, stand);
        animStart = core::now;
        sc.reset();
        tryOnline();
    }
    bool animated() override { return core::now - animStart < 1600 || sc.tick() || liveState == 1; }
    void tick() override {
        tryOnline();
        if (incomingReady) {
            plat::lock();
            list = incoming;
            stand = incomingStand;
            incomingReady = false;
            plat::unlock();
            if (sel >= (int)list.size()) sel = 0;
            animStart = core::now;
        }
    }

    // Zahl, die beim Oeffnen hochzaehlt
    std::string counted(long long v) {
        float t = (core::now - animStart) / 1400.f;
        if (t > 1) t = 1;
        float e = 1 - (1 - t) * (1 - t) * (1 - t);
        return groupNum((long long)(v * e));
    }

    void draw(Gfx& g) override {
        ui::header(g, "Kriegszähler");
        if (list.empty()) return;
        // Auswahl
        if (g.visible(0, 36, SCR_W, 34)) {
            int x = 8;
            for (size_t i = 0; i < list.size(); i++) {
                std::string n = list[i].name;
                size_t p = n.find(" (");
                if (p != std::string::npos) n = n.substr(0, p);
                if (n.size() > 18) n = n.substr(n.rfind(' ') + 1);
                int w = textWidth(n, F_SMALL) + 14;
                ui::pill(g, x, 42, w, 22, n.c_str(), (int)i == sel);
                x += w + 4;
            }
        }
        g.setClip(0, 70, SCR_W, SCR_H - 70);
        const Conflict& c = list[sel];
        int y = 74 - (int)sc.offset;
        g.textFit(14, y, c.name.c_str(), SCR_W - 28, F_MED, col::TEXT);
        y += 22;
        long days = c.end.empty() ? daysFrom(c.start) : daysFrom(c.start) - daysFrom(c.end) + 1;
        std::string since = "seit " + isoDay(c.start) + c.start.substr(0, 4);
        if (!c.end.empty()) since = isoDay(c.start) + c.start.substr(0, 4) + " – " + isoDay(c.end) + c.end.substr(0, 4);
        char b[48];
        snprintf(b, sizeof b, "%s · %s Tage", since.c_str(), groupNum(days).c_str());
        g.text(14, y, b, F_SMALL, col::MUTE);
        y += 22;
        // Live-Zahl (nur Ukraine)
        if (sel == 0 && liveState == 2) {
            ui::card(g, 10, y, SCR_W - 20, 58, rgb(40, 24, 32), 10);
            g.text(22, y + 6, "Russische Verluste laut ukrainischem Generalstab", F_SMALL, rgb(255, 150, 150));
            g.text(22, y + 22, counted(livePers), F_TITLE, col::TEXT);
            snprintf(b, sizeof b, "+%s gestern", groupNum(liveInc).c_str());
            g.text(SCR_W - 22, y + 26, b, F_BODYB, col::BAD, AL_RIGHT);
            g.text(22, y + 43, "Tote + Verwundete · Angabe einer Kriegspartei", F_SMALL, col::DIM);
            y += 66;
        }
        for (auto& s : c.stats) {
            if (g.visible(0, y, SCR_W, 66)) {
                ui::card(g, 10, y, SCR_W - 20, 60, col::CARD, 10);
                g.textFit(22, y + 6, s.label.c_str(), SCR_W - 44, F_SMALL, col::MUTE);
                int w = 0;
                if (!s.prefix.empty()) w = g.text(22, y + 26, s.prefix + " ", F_BODY, col::MUTE) ;
                g.text(22 + w, y + 21, counted(s.value), F_TITLE, col::TEXT);
                std::string src = s.source + " · Stand " + s.asof;
                g.textFit(22, y + 44, src.c_str(), SCR_W - 44, F_SMALL, col::DIM);
            }
            y += 66;
        }
        if (!c.note.empty()) {
            auto ls = wrapLines(c.note.c_str(), SCR_W - 28, F_SMALL, 4);
            for (auto& l : ls) { g.text(14, y, l, F_SMALL, col::MUTE); y += 15; }
            y += 6;
        }
        std::string foot = "Datenstand: " + stand + (onlineTried && liveState != 1 ? "" : "");
        g.text(14, y, foot, F_SMALL, col::DIM);
        y += 20;
        sc.viewH = SCR_H - 70;
        sc.contentH = y + (int)sc.offset - 74;
        ui::scrollbar(g, SCR_W - 5, 72, SCR_H - 76, sc.contentH, (int)sc.offset);
        g.resetClip();
    }

    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type == TouchEv::TAP && e.y >= 38 && e.y < 68) {
            int x = 8;
            for (size_t i = 0; i < list.size(); i++) {
                std::string n = list[i].name;
                size_t p = n.find(" (");
                if (p != std::string::npos) n = n.substr(0, p);
                if (n.size() > 18) n = n.substr(n.rfind(' ') + 1);
                int w = textWidth(n, F_SMALL) + 14;
                if (e.x >= x && e.x < x + w + 4 && (int)i != sel) {
                    sel = (int)i;
                    animStart = core::now;
                    sc.reset();
                    core::invalidate();
                }
                x += w + 4;
            }
            return;
        }
        if (e.y0 >= 70) sc.handle(e);
    }
};
War inst;
}  // namespace

App* apps::war() { return &inst; }
