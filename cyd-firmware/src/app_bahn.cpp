// Bus & Bahn: Abfahrten an Lieblingshaltestellen und Verbindungen (z.B.
// Juelich Nord -> Dueren). Datenquelle: oeffentliche EFA-Fahrplanauskunft
// des VRR (bundesweite DELFI-Daten mit Echtzeit, ohne Schluessel).
// Haltestellen und Verbindungen sind voreingestellt und koennen in der
// Begleit-App geaendert werden (Einstellungen "bstn" und "bcon").
#include "apps.h"
#include "plat.h"
#include "textutil.h"
#include <ArduinoJson.h>
#include <map>
#include <stdio.h>
#include <vector>

namespace {

struct Dep {
    std::string time, line, dir, platform;
    int delay = -1;  // Minuten, -1 unbekannt
    int product = 0; // 0 Zug, 1 S-Bahn, 2 Bus, 3 Fernverkehr
    bool cancelled = false;
};
struct Leg {
    std::string from, to, dep, arr, line, platform;
    int depDelay = -1, arrDelay = -1, product = 0;
    bool walking = false, cancelled = false;
};
struct Journey {
    std::vector<Leg> legs;
};

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find(sep, a);
        if (b == std::string::npos) b = s.size();
        std::string t = s.substr(a, b - a);
        while (!t.empty() && t[0] == ' ') t.erase(0, 1);
        while (!t.empty() && t.back() == ' ') t.pop_back();
        if (!t.empty()) out.push_back(t);
        a = b + 1;
    }
    return out;
}

// EFA-Produktklassen -> 0 Zug, 1 S-Bahn, 2 Bus, 3 Fernverkehr
int productOf(int cls) {
    if (cls == 1) return 1;
    if (cls == 5 || cls == 6 || cls == 7 || cls == 10 || cls == 11 || cls == 19) return 2;
    if (cls == 14 || cls == 15 || cls == 16) return 3;
    return 0;
}
// geplante + erwartete Zeit (UTC) -> Ortszeit und Verspaetung in Minuten
void efaTime(const char* planned, const char* est, std::string& hm, int& delay) {
    long long p = utcSeconds(planned ? planned : ""), e = utcSeconds(est ? est : "");
    hm = localHM(p);
    delay = (p && e) ? (int)((e - p) / 60) : -1;
}
std::string lineName(JsonObject t) {
    std::string n = t["disassembledName"] | "";
    if (n.empty()) n = t["number"] | "";
    if (n.empty()) n = t["name"] | "";
    return n;
}
uint16_t productCol(int p) {
    switch (p) {
        case 1: return rgb(40, 170, 90);
        case 2: return rgb(160, 60, 160);
        case 3: return rgb(230, 60, 60);
        default: return rgb(60, 110, 220);
    }
}
int minutesOf(const std::string& hhmm) {
    if (hhmm.size() < 5) return 0;
    return atoi(hhmm.substr(0, 2).c_str()) * 60 + atoi(hhmm.substr(3, 2).c_str());
}

// Station-Namen -> ID (wird pro Sitzung zwischengespeichert)
std::map<std::string, std::string> idCache;

class Bahn : public App {
    int tab = 0;     // 0 Abfahrten, 1 Verbindungen
    int fav = 0;     // gewaehlte Haltestelle / Verbindung
    int detail = -1; // geoeffnete Verbindung
    std::vector<std::string> stations;              // Namen
    std::vector<std::pair<std::string, std::string>> cons;  // von, nach
    std::vector<Dep> deps, depsIn;
    std::vector<Journey> jours, joursIn;
    volatile bool ready = false;
    int inTab = 0, inFav = 0;
    volatile int state = 0;  // 0 nie, 1 laedt, 2 ok, 3 Fehler
    std::string err, errIn;
    uint32_t loadedAt = 0;
    ui::Scroller sc;

    std::string api() const { return "https://efa.vrr.de/standard"; }
    void readConfig() {
        stations = split(plat::getStr("bstn", "Jülich;Düren;Jülich Nord"), ';');
        cons.clear();
        for (auto& c : split(plat::getStr("bcon", "Jülich Nord>Düren;Düren>Jülich Nord"), ';')) {
            auto p = split(c, '>');
            if (p.size() == 2) cons.push_back({p[0], p[1]});
        }
        int n = tab == 0 ? (int)stations.size() : (int)cons.size();
        if (fav >= n) fav = 0;
    }

    // Grosse Antworten Element fuer Element lesen: sucht "key":[ und ruft fn fuer jedes
    // Element des Arrays auf. So braucht auch eine 130-KB-Antwort nur wenige KB Speicher.
    // Rueckgabe: Anzahl gelesener Elemente, -1 = Liste nicht gefunden
    template <class F>
    static int eachElement(plat::Reader& r, const char* key, JsonDocument& filter, size_t docSize, F fn) {
        std::string k = std::string("\"") + key + "\":[";
        if (!r.find(k.c_str())) return -1;
        DynamicJsonDocument doc(docSize);
        int n = 0;
        while (n < 500) {
            doc.clear();
            auto er = deserializeJson(doc, r, DeserializationOption::Filter(filter), DeserializationOption::NestingLimit(30));
            if (er && er != DeserializationError::NoMemory) break;  // Ende der Liste oder kaputt
            fn(doc.as<JsonObject>());
            n++;
            int c;
            do { c = r.read(); } while (c == ' ' || c == '\n' || c == '\r' || c == '\t');
            if (c != ',') break;
        }
        return n;
    }

    // laeuft im Hintergrund: Name -> Haltestellen-ID (bester Treffer)
    static std::string resolve(const std::string& base, const std::string& name, std::string& e) {
        auto it = idCache.find(name);
        if (it != idCache.end()) return it->second;
        std::string id;
        std::string url = base + "/XML_STOPFINDER_REQUEST?outputFormat=rapidJSON&type_sf=any&anyObjFilter_sf=2&name_sf=" +
                          urlEncode(name);
        int code = plat::httpGet(url, [&](plat::Reader& r, int) {
            StaticJsonDocument<128> filter;
            filter["id"] = true; filter["isBest"] = true; filter["matchQuality"] = true;
            int best = -1;
            eachElement(r, "locations", filter, 512, [&](JsonObject o) {
                int q = o["matchQuality"] | 0;
                if (o["isBest"] | false) q += 100000;
                if (q > best) { best = q; id = o["id"] | ""; }
            });
        });
        if (id.empty()) e = code == 200 ? "Haltestelle „" + name + "“ nicht gefunden" : "Fahrplanauskunft nicht erreichbar";
        else idCache[name] = id;
        return id;
    }

    bool pendingLoad = false;
    void load() {
        if (stations.empty() && tab == 0) { state = 3; err = "Keine Haltestelle eingetragen"; return; }
        if (cons.empty() && tab == 1) { state = 3; err = "Keine Verbindung eingetragen"; return; }
        if (plat::wifiState() != plat::NET_CONNECTED) { state = 3; err = "Kein WLAN"; return; }
        state = 1;
        if (plat::backgroundBusy()) { pendingLoad = true; return; }  // spaeter nochmal (tick)
        pendingLoad = false;
        std::string base = api();
        int t = tab, fv = fav;
        std::string a = t == 0 ? stations[fav] : cons[fav].first;
        std::string b = t == 0 ? "" : cons[fav].second;
        plat::runInBackground([this, base, t, fv, a, b]() {
            std::string e;
            std::vector<Dep> dv;
            std::vector<Journey> jv;
            int code = 0;
            std::string ida = resolve(base, a, e);
            std::string idb = (t == 1 && !ida.empty()) ? resolve(base, b, e) : "";
            if (!ida.empty() && t == 0) {
                std::string url = base + "/XML_DM_REQUEST?outputFormat=rapidJSON&type_dm=stop&mode=direct&useRealtime=1"
                                         "&depType=stopEvents&limit=14&useAllStops=1&name_dm=" + urlEncode(ida);
                code = plat::httpGet(url, [&](plat::Reader& r, int) {
                    StaticJsonDocument<1024> filter;
                    JsonObject f = filter.to<JsonObject>();
                    f["departureTimePlanned"] = true; f["departureTimeEstimated"] = true; f["isCancelled"] = true;
                    f["location"]["properties"]["platform"] = true;
                    f["location"]["properties"]["platformName"] = true;
                    f["transportation"]["disassembledName"] = true; f["transportation"]["number"] = true;
                    f["transportation"]["name"] = true;
                    f["transportation"]["destination"]["name"] = true;
                    f["transportation"]["product"]["class"] = true;
                    int n = eachElement(r, "stopEvents", filter, 2048, [&](JsonObject o) {
                        Dep d;
                        efaTime(o["departureTimePlanned"], o["departureTimeEstimated"], d.time, d.delay);
                        d.line = lineName(o["transportation"]);
                        d.dir = o["transportation"]["destination"]["name"] | "";
                        d.platform = o["location"]["properties"]["platformName"] | "";
                        if (d.platform.empty()) d.platform = o["location"]["properties"]["platform"] | "";
                        d.cancelled = o["isCancelled"] | false;
                        d.product = productOf(o["transportation"]["product"]["class"] | 0);
                        if (!d.time.empty()) dv.push_back(d);
                    });
                    if (n < 0) e = "Keine Abfahrten gefunden";
                });
            } else if (!ida.empty() && !idb.empty()) {
                std::string url = base + "/XML_TRIP_REQUEST2?outputFormat=rapidJSON&type_origin=any&type_destination=any"
                                         "&useRealtime=1&calcNumberOfTrips=5&genC=0&genP=0&name_origin=" +
                                  urlEncode(ida) + "&name_destination=" + urlEncode(idb);
                code = plat::httpGet(url, [&](plat::Reader& r, int) {
                    StaticJsonDocument<1024> filter;
                    JsonObject f = filter["legs"].createNestedObject();
                    f["origin"]["name"] = true; f["destination"]["name"] = true;
                    f["origin"]["departureTimePlanned"] = true; f["origin"]["departureTimeEstimated"] = true;
                    f["destination"]["arrivalTimePlanned"] = true; f["destination"]["arrivalTimeEstimated"] = true;
                    f["origin"]["properties"]["platform"] = true;
                    f["origin"]["properties"]["platformName"] = true;
                    f["isCancelled"] = true;
                    f["transportation"]["disassembledName"] = true; f["transportation"]["number"] = true;
                    f["transportation"]["name"] = true;
                    f["transportation"]["product"]["class"] = true;
                    int n = eachElement(r, "journeys", filter, 8192, [&](JsonObject jo) {
                        Journey j;
                        for (JsonObject o : jo["legs"].as<JsonArray>()) {
                            Leg l;
                            l.from = o["origin"]["name"] | "";
                            l.to = o["destination"]["name"] | "";
                            efaTime(o["origin"]["departureTimePlanned"], o["origin"]["departureTimeEstimated"], l.dep, l.depDelay);
                            efaTime(o["destination"]["arrivalTimePlanned"], o["destination"]["arrivalTimeEstimated"], l.arr,
                                    l.arrDelay);
                            l.platform = o["origin"]["properties"]["platformName"] | "";
                            if (l.platform.empty()) l.platform = o["origin"]["properties"]["platform"] | "";
                            int cls = o["transportation"]["product"]["class"] | 0;
                            l.walking = cls >= 97 || o["transportation"]["product"].isNull();
                            l.cancelled = o["isCancelled"] | false;
                            l.line = lineName(o["transportation"]);
                            l.product = productOf(cls);
                            j.legs.push_back(l);
                        }
                        if (!j.legs.empty()) jv.push_back(j);
                    });
                    if (n < 0) e = "Keine Verbindung gefunden";
                });
            }
            if (e.empty() && code != 200) e = "Fahrplanauskunft nicht erreichbar";
            plat::lock();
            depsIn = dv;
            joursIn = jv;
            errIn = e;
            inTab = t; inFav = fv;
            ready = true;
            plat::unlock();
            core::invalidate();
        });
    }

    int listTop() const { return 102; }
    void tabRect(int i, int& x, int& y, int& w, int& h) const {
        w = (SCR_W - 28) / 2; h = 26;
        x = 12 + i * (w + 4); y = 42;
    }
    int favCount() const { return tab == 0 ? (int)stations.size() : (int)cons.size(); }
    std::string favLabel(int i) const {
        if (tab == 0) return stations[i];
        return cons[i].first + " → " + cons[i].second;
    }
    // Lieblings-Chips nebeneinander (Breite nach Text)
    void favRect(int i, int& x, int& w) const {
        x = 12;
        for (int k = 0; k <= i; k++) {
            int tw = textWidth(favLabel(k), F_SMALL) + 20;
            int maxW = tab == 0 ? 110 : SCR_W - 24;
            if (tw > maxW) tw = maxW;
            if (k == i) { w = tw; return; }
            x += tw + 6;
        }
    }

    void delayText(Gfx& g, int x, int y, int d, Align al) {
        if (d < 0) return;
        char b[16];
        snprintf(b, sizeof b, "+%d", d);
        g.text(x, y, b, F_SMALL, d >= 5 ? col::BAD : (d > 0 ? col::WARN : col::GOOD), al);
    }
    void lineBadge(Gfx& g, int x, int y, int w, const std::string& line, int product) {
        g.fillRoundRect(x, y, w, 18, 5, productCol(product));
        g.textFit(x + w / 2, y + 2, line.c_str(), w - 4, F_SMALL, col::WHITE, AL_CENTER);
    }

    void drawDeps(Gfx& g, int y0) {
        int y = y0 - (int)sc.offset;
        for (auto& d : deps) {
            if (g.visible(0, y, SCR_W, 38)) {
                ui::glass(g, 8, y, SCR_W - 16, 34, 10, 190);
                uint16_t tc = d.cancelled ? col::DIM : col::TEXT;
                g.text(16, y + 8, d.time, F_BODYB, tc);
                if (d.cancelled) g.fillRect(16, y + 16, textWidth(d.time, F_BODYB), 2, col::BAD);
                else delayText(g, 56, y + 10, d.delay, AL_LEFT);
                lineBadge(g, 82, y + 8, 58, d.line, d.product);
                int rx = SCR_W - 16;
                if (d.cancelled) g.text(rx, y + 10, "fällt aus", F_SMALL, col::BAD, AL_RIGHT);
                else if (!d.platform.empty()) g.text(rx, y + 10, ("Gl. " + d.platform).c_str(), F_SMALL, col::MUTE, AL_RIGHT);
                g.textFit(148, y + 9, d.dir.c_str(), rx - 148 - 40, F_BODY, tc);
            }
            y += 38;
        }
        sc.contentH = (int)deps.size() * 38 + 6;
    }

    void drawJours(Gfx& g, int y0) {
        int y = y0 - (int)sc.offset;
        for (auto& j : jours) {
            if (g.visible(0, y, SCR_W, 54)) {
                const Leg& a = j.legs.front();
                const Leg& z = j.legs.back();
                ui::glass(g, 8, y, SCR_W - 16, 50, 10, 190);
                bool canc = false;
                for (auto& l : j.legs) canc |= l.cancelled;
                std::string t = a.dep + " → " + z.arr;
                g.text(16, y + 6, t, F_MED, canc ? col::DIM : col::TEXT);
                int tw = textWidth(t, F_MED);
                delayText(g, 20 + tw, y + 9, a.depDelay > 0 ? a.depDelay : z.arrDelay, AL_LEFT);
                int dur = minutesOf(z.arr) - minutesOf(a.dep);
                if (dur < 0) dur += 1440;
                char b[40];
                int changes = -1;
                for (auto& l : j.legs) if (!l.walking) changes++;
                if (changes < 0) changes = 0;
                snprintf(b, sizeof b, "%d Min · %s", dur, changes == 0 ? "direkt" : (std::to_string(changes) + "× umsteigen").c_str());
                g.text(SCR_W - 16, y + 9, canc ? "fällt aus" : b, F_SMALL, canc ? col::BAD : col::MUTE, AL_RIGHT);
                int x = 16;
                for (auto& l : j.legs) {
                    if (l.walking) continue;
                    int w = textWidth(l.line, F_SMALL) + 12;
                    if (x + w > SCR_W - 16) break;
                    lineBadge(g, x, y + 28, w, l.line, l.product);
                    x += w + 4;
                }
            }
            y += 56;
        }
        sc.contentH = (int)jours.size() * 56 + 6;
    }

    void drawDetail(Gfx& g) {
        const Journey& j = jours[detail];
        int y = 46 - (int)sc.offset;
        for (auto& l : j.legs) {
            if (l.walking) {
                if (g.visible(0, y, SCR_W, 24)) g.text(28, y + 4, ("zu Fuß nach " + l.to).c_str(), F_SMALL, col::MUTE);
                y += 24;
                continue;
            }
            if (g.visible(0, y, SCR_W, 76)) {
                ui::glass(g, 8, y, SCR_W - 16, 72, 10, 195);
                g.fillRoundRect(16, y + 10, 4, 52, 2, productCol(l.product));
                g.text(28, y + 6, l.dep, F_BODYB, col::TEXT);
                delayText(g, 70, y + 8, l.depDelay, AL_LEFT);
                g.textFit(100, y + 6, l.from.c_str(), SCR_W - 170, F_BODY, col::TEXT);
                if (!l.platform.empty()) g.text(SCR_W - 16, y + 8, ("Gl. " + l.platform).c_str(), F_SMALL, col::MUTE, AL_RIGHT);
                lineBadge(g, 28, y + 28, textWidth(l.line, F_SMALL) + 14, l.line, l.product);
                g.text(28, y + 50, l.arr, F_BODYB, col::TEXT);
                delayText(g, 70, y + 52, l.arrDelay, AL_LEFT);
                g.textFit(100, y + 50, l.to.c_str(), SCR_W - 120, F_BODY, col::TEXT);
            }
            y += 78;
        }
        sc.contentH = y + (int)sc.offset - 46;
    }

public:
    const char* name() override { return "Bahn"; }
    bool portraitOK() override { return true; }
    void enter() override {
        readConfig();
        sc.reset();
        detail = -1;
        if (state != 1 && (core::now - loadedAt > 60000 || loadedAt == 0)) load();
    }
    bool animated() override { return state == 1 || sc.tick(); }
    void tick() override {
        if (ready) {
            plat::lock();
            bool mine = inTab == tab && inFav == fav;
            if (mine) { deps = depsIn; jours = joursIn; err = errIn; }
            ready = false;
            plat::unlock();
            if (!mine) { state = 0; load(); return; }
            bool ok = err.empty() && (tab == 0 ? !deps.empty() : !jours.empty());
            state = ok ? 2 : 3;
            if (ok) loadedAt = core::now;
            core::invalidate();
        }
        if (pendingLoad && !plat::backgroundBusy()) load();
        // jede Minute neu laden, solange die App offen ist
        if (state == 2 && core::now - loadedAt > 60000 && detail < 0) load();
    }
    void draw(Gfx& g) override {
        if (detail >= 0 && detail < (int)jours.size()) {
            ui::header(g, "Verbindung");
            g.setClip(0, 40, SCR_W, SCR_H - 40);
            sc.viewH = SCR_H - 46;
            drawDetail(g);
            g.resetClip();
            return;
        }
        ui::header(g, "Bus & Bahn");
        const char* T[2] = {"Abfahrten", "Verbindungen"};
        for (int i = 0; i < 2; i++) {
            int x, y, w, h;
            tabRect(i, x, y, w, h);
            ui::pill(g, x, y, w, h, T[i], tab == i);
        }
        for (int i = 0; i < favCount(); i++) {
            int x, w;
            favRect(i, x, w);
            if (x + w > SCR_W - 8) break;
            bool on = fav == i;
            if (on) g.fillRoundRect(x, 74, w, 22, 11, rgb(255, 255, 255));
            else g.fillRoundRectA(x, 74, w, 22, 11, rgb(0, 0, 0), 120);
            g.textFit(x + w / 2, 79, favLabel(i).c_str(), w - 12, F_SMALL, on ? rgb(20, 26, 46) : col::TEXT, AL_CENTER);
        }
        int y0 = listTop();
        bool empty = tab == 0 ? deps.empty() : jours.empty();
        if (empty || state == 3) {
            if (state == 1) {
                ui::spinner(g, SCR_W / 2, y0 + 50, 14, col::ACCENT);
                g.text(SCR_W / 2, y0 + 76, "Lade Fahrplan ...", F_BODY, col::MUTE, AL_CENTER);
            } else if (state == 3) {
                std::string sub = err + ". Tippe zum erneuten Versuchen.";
                ui::emptyState(g, "Keine Fahrplandaten", sub.c_str(), y0 + 20);
            }
            return;
        }
        g.setClip(0, y0 - 2, SCR_W, SCR_H - y0 + 2);
        sc.viewH = SCR_H - y0;
        if (tab == 0) drawDeps(g, y0);
        else drawJours(g, y0);
        g.resetClip();
        if (state == 1) ui::spinner(g, SCR_W - 20, 85, 7, col::ACCENT);
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) {
            if (detail >= 0) { detail = -1; sc.reset(); core::invalidate(); }
            else core::home();
            return;
        }
        if (detail >= 0) { sc.handle(e); return; }
        if (e.type == TouchEv::TAP && e.y >= 38 && e.y < 72) {
            for (int i = 0; i < 2; i++) {
                int x, y, w, h;
                tabRect(i, x, y, w, h);
                if (hit(e, x, y - 4, w, h + 8) && tab != i) {
                    tab = i; fav = 0; sc.reset();
                    deps.clear(); jours.clear();
                    load();
                }
            }
            core::invalidate();
            return;
        }
        if (e.type == TouchEv::TAP && e.y >= 72 && e.y < 100) {
            for (int i = 0; i < favCount(); i++) {
                int x, w;
                favRect(i, x, w);
                if (e.x >= x && e.x < x + w && fav != i) { fav = i; sc.reset(); deps.clear(); jours.clear(); load(); }
            }
            core::invalidate();
            return;
        }
        if (e.y0 < listTop()) return;
        if (state == 3 && e.type == TouchEv::TAP) { load(); core::invalidate(); return; }
        bool used = sc.handle(e);
        if (!used && e.type == TouchEv::TAP && tab == 1) {
            int i = (e.y - listTop() + (int)sc.offset) / 56;
            if (i >= 0 && i < (int)jours.size()) { detail = i; sc.reset(); core::invalidate(); }
        }
    }
};
Bahn inst;
}  // namespace

App* apps::bahn() { return &inst; }
