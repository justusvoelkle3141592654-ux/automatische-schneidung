// Kalender & Termine: Monatsansicht mit Feiertagen in NRW, eigene Termine
// (gespeichert im Geraet, Einstellung "cal") mit Erinnerung zur Uhrzeit.
// Termine lassen sich auch ueber die Begleit-App / http://cyd.local anlegen.
#include "apps.h"
#include "plat.h"
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

namespace {

const char* MON[12] = {"Januar", "Februar", "März", "April", "Mai", "Juni",
                       "Juli", "August", "September", "Oktober", "November", "Dezember"};
const char* WDS[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};
const char* WDL[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};

struct Event {
    int date;  // JJJJMMTT
    int time;  // HHMM, -1 ganztaegig
    std::string text;
};
std::vector<Event> events;
bool loaded = false;

void loadEvents() {
    events.clear();
    std::string s = plat::getStr("cal", "");
    size_t a = 0;
    while (a < s.size()) {
        size_t b = s.find('\n', a);
        if (b == std::string::npos) b = s.size();
        std::string l = s.substr(a, b - a);
        size_t p1 = l.find('|'), p2 = l.find('|', p1 + 1);
        if (p1 != std::string::npos && p2 != std::string::npos) {
            Event e;
            e.date = atoi(l.substr(0, p1).c_str());
            e.time = atoi(l.substr(p1 + 1, p2 - p1 - 1).c_str());
            e.text = l.substr(p2 + 1);
            if (e.date > 19000000) events.push_back(e);
        }
        a = b + 1;
    }
    loaded = true;
}
void saveEvents() {
    std::sort(events.begin(), events.end(), [](const Event& x, const Event& y) {
        return x.date != y.date ? x.date < y.date : x.time < y.time;
    });
    std::string s;
    for (auto& e : events) s += std::to_string(e.date) + "|" + std::to_string(e.time) + "|" + e.text + "\n";
    plat::putStr("cal", s);
}

int daysIn(int y, int m) {  // m 1..12
    static const int D[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return D[m - 1];
}
int weekday(int y, int m, int d) {  // 0 = Montag
    struct tm t = {};
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d; t.tm_hour = 12;
    mktime(&t);
    return (t.tm_wday + 6) % 7;
}
int addDays(int y, int m, int d, int n) {  // -> JJJJMMTT
    struct tm t = {};
    t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d + n; t.tm_hour = 12;
    mktime(&t);
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}
// Feiertage NRW (gesetzlich)
const char* holiday(int date) {
    int y = date / 10000, md = date % 10000;
    switch (md) {
        case 101: return "Neujahr";
        case 501: return "Tag der Arbeit";
        case 1003: return "Tag der Deutschen Einheit";
        case 1101: return "Allerheiligen";
        case 1225: return "1. Weihnachtstag";
        case 1226: return "2. Weihnachtstag";
        case 1224: return "Heiligabend";
        case 1231: return "Silvester";
    }
    // Ostersonntag (Gauss)
    int a = y % 19, b = y / 100, c = y % 100, d = b / 4, e = b % 4, f = (b + 8) / 25, g = (b - f + 1) / 3;
    int h = (19 * a + b - d - g + 15) % 30, i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7;
    int m = (a + 11 * h + 22 * l) / 451;
    int em = (h + l - 7 * m + 114) / 31, ed = (h + l - 7 * m + 114) % 31 + 1;
    struct { int off; const char* n; } E[] = {{-2, "Karfreitag"}, {0, "Ostersonntag"}, {1, "Ostermontag"},
                                               {39, "Christi Himmelfahrt"}, {49, "Pfingstsonntag"},
                                               {50, "Pfingstmontag"}, {60, "Fronleichnam"}};
    for (auto& x : E) if (addDays(y, em, ed, x.off) == date) return x.n;
    return nullptr;
}
bool isLegal(const char* h) {
    return h && strcmp(h, "Heiligabend") && strcmp(h, "Silvester") && strcmp(h, "Ostersonntag") && strcmp(h, "Pfingstsonntag");
}

int todayDate() {
    if (!plat::timeValid()) return 0;
    struct tm t;
    plat::localTime(t);
    return (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
}

class Calendar : public App {
    int view = 0;  // 0 Monat, 1 neuer Termin
    int y = 2026, m = 12, selDay = 1;
    int selEv = -1;
    // Eingabe
    std::string txt;
    int newTime = 1800;  // -1 ganztaegig
    ui::Keyboard kb;
    bool swallow = false;  // restliche Beruehrung nach dem Speichern ignorieren

    int selDate() const { return y * 10000 + m * 100 + selDay; }
    // Raster
    int cellW() const { return isPortrait() ? 32 : 26; }
    int cellH() const { return isPortrait() ? 25 : 23; }
    int gridX() const { return isPortrait() ? (SCR_W - 7 * cellW()) / 2 : 6; }
    int gridY() const { return 84; }
    // Termin-Bereich
    int panX() const { return isPortrait() ? 8 : gridX() + 7 * cellW() + 8; }
    int panY() const { return isPortrait() ? gridY() + 6 * cellH() + 6 : 42; }
    int panW() const { return SCR_W - panX() - 8; }
    std::vector<int> dayEvents(int date) const {
        std::vector<int> r;
        for (size_t i = 0; i < events.size(); i++) if (events[i].date == date) r.push_back((int)i);
        return r;
    }
    void addBtn(int& x, int& yy, int& w, int& h) const {
        w = isPortrait() ? 92 : panW(); h = 30;
        x = isPortrait() ? SCR_W - 8 - w : panX();
        yy = isPortrait() ? panY() : SCR_H - 38;
    }

    void drawMonth(Gfx& g) {
        ui::header(g, "Kalender");
        // Monat
        char b[32];
        snprintf(b, sizeof b, "%s %d", MON[m - 1], y);
        int gx = gridX(), gw = 7 * cellW();
        ui::shadowText(g, gx + gw / 2, 44, b, F_MED, col::TEXT, AL_CENTER);
        g.fillCircleA(gx + 12, 53, 11, rgb(0, 0, 0), 120);
        g.fillCircleA(gx + gw - 12, 53, 11, rgb(0, 0, 0), 120);
        g.line(gx + 15, 47, gx + 9, 53, 2, col::TEXT); g.line(gx + 9, 53, gx + 15, 59, 2, col::TEXT);
        g.line(gx + gw - 15, 47, gx + gw - 9, 53, 2, col::TEXT); g.line(gx + gw - 9, 53, gx + gw - 15, 59, 2, col::TEXT);
        for (int i = 0; i < 7; i++)
            g.text(gx + i * cellW() + cellW() / 2, 68, WDS[i], F_SMALL, i >= 5 ? rgb(255, 140, 140) : col::MUTE, AL_CENTER);
        int first = weekday(y, m, 1), dn = daysIn(y, m), today = todayDate();
        ui::glass(g, gx - 3, gridY() - 3, gw + 6, 6 * cellH() + 6, 10, 170);
        for (int d = 1; d <= dn; d++) {
            int k = first + d - 1;
            int cx = gx + (k % 7) * cellW(), cy = gridY() + (k / 7) * cellH();
            if (!g.visible(cx, cy, cellW(), cellH())) continue;
            int date = y * 10000 + m * 100 + d;
            const char* hol = holiday(date);
            bool sel = d == selDay, isToday = date == today;
            if (sel) g.fillRoundRect(cx + 1, cy + 1, cellW() - 2, cellH() - 2, 7, col::ACCENT);
            else if (isToday) g.roundRect(cx + 1, cy + 1, cellW() - 2, cellH() - 2, 7, col::ACCENT, 2);
            snprintf(b, sizeof b, "%d", d);
            uint16_t c = sel ? col::WHITE : (isLegal(hol) || k % 7 == 6) ? rgb(255, 130, 130) : (k % 7 == 5 ? rgb(255, 190, 190) : col::TEXT);
            g.text(cx + cellW() / 2, cy + (cellH() - 15) / 2, b, isToday || sel ? F_BODYB : F_BODY, c, AL_CENTER);
            bool hasEv = false;
            for (auto& e : events) if (e.date == date) { hasEv = true; break; }
            if (hasEv) g.fillCircle(cx + cellW() / 2.f, cy + cellH() - 3.5f, 1.8f, sel ? col::WHITE : col::WARN);
        }
        // Termine des gewaehlten Tages
        int px = panX(), py = panY(), pw = panW();
        int date = selDate();
        int wd = (weekday(y, m, selDay) + 1) % 7;
        snprintf(b, sizeof b, "%s, %d. %s", WDL[wd], selDay, MON[m - 1]);
        int ty = py;
        if (isPortrait()) ui::shadowText(g, px, ty + 6, b, F_BODYB, col::TEXT);
        else { ui::shadowText(g, px, ty + 2, b, F_BODYB, col::TEXT); }
        ty += isPortrait() ? 24 : 22;
        const char* hol = holiday(date);
        if (hol) { g.textFit(px, ty, hol, pw, F_SMALL, rgb(255, 140, 140)); ty += 16; }
        auto evs = dayEvents(date);
        int maxY = isPortrait() ? SCR_H - 4 : SCR_H - 44;
        for (size_t k = 0; k < evs.size(); k++) {
            const Event& e = events[evs[k]];
            if (ty + 30 > maxY) { g.text(px, ty, "…", F_SMALL, col::MUTE); break; }
            bool s = selEv == evs[k];
            ui::glass(g, px, ty, pw, 28, 8, s ? 235 : 190);
            char tb[8] = "";
            if (e.time >= 0) snprintf(tb, sizeof tb, "%02d:%02d", e.time / 100, e.time % 100);
            int tx = px + 6;
            if (tb[0]) { g.text(tx, ty + 7, tb, F_SMALL, col::ACCENT); tx += 36; }
            g.textFit(tx, ty + 6, e.text.c_str(), px + pw - tx - (s ? 30 : 6), F_BODY, col::TEXT);
            if (s) {
                g.fillRoundRect(px + pw - 28, ty + 2, 26, 24, 6, col::BAD);
                ui::icon(g, ui::IC_TRASH, px + pw - 15.f, ty + 14.f, 16, col::WHITE);
            }
            ty += 32;
        }
        if (evs.empty() && !hol && !isPortrait()) g.text(px, ty, "Keine Termine", F_SMALL, col::MUTE);
        int bx, by, bw, bh;
        addBtn(bx, by, bw, bh);
        g.gradRoundRect(bx, by, bw, bh, 10, rgb(98, 156, 255), rgb(60, 104, 230));
        g.text(bx + bw / 2, by + 7, "+ Termin", F_BODYB, col::WHITE, AL_CENTER);
    }

    void drawAdd(Gfx& g) {
        ui::header(g, "Neuer Termin");
        kb.y = SCR_H - ui::Keyboard::H;
        char b[40];
        int wd = (weekday(y, m, selDay) + 1) % 7;
        if (isPortrait()) snprintf(b, sizeof b, "%s, %d.%d.", WDL[wd], selDay, m);
        else snprintf(b, sizeof b, "%s, %d.%d.%d", WDL[wd], selDay, m, y);
        // Textfeld
        ui::glass(g, 8, 42, SCR_W - 16, 30, 8, 220);
        std::string show = txt + ((core::now / 500) % 2 ? "|" : " ");
        if (txt.empty()) g.text(16, 49, "Was steht an?", F_BODY, col::DIM);
        int tw = textWidth(show, F_BODY);
        g.text(tw > SCR_W - 32 ? SCR_W - 16 - tw : 16, 49, show, F_BODY, col::TEXT);
        // Datum + Uhrzeit
        int ry = 76;
        ui::shadowText(g, 10, ry + 8, b, F_SMALL, col::MUTE);
        int x = SCR_W - 8;
        ui::button(g, x - 40, ry, 40, 28, "+", col::CARD2, col::TEXT, F_MED);
        if (newTime >= 0) snprintf(b, sizeof b, "%02d:%02d", newTime / 100, newTime % 100);
        else snprintf(b, sizeof b, "ganztags");
        g.text(x - 76, ry + 6, b, F_BODYB, col::TEXT, AL_CENTER);
        ui::button(g, x - 152, ry, 40, 28, "−", col::CARD2, col::TEXT, F_MED);
        kb.draw(g);
    }
    void stepTime(int dir) {
        // ganztags <-> 06:00 ... 23:45 in 15-Minuten-Schritten
        int mins = newTime < 0 ? -1 : (newTime / 100) * 60 + newTime % 100;
        if (mins < 0) mins = dir > 0 ? 6 * 60 : 23 * 60 + 45;
        else {
            mins += dir * 15;
            if (mins < 0 || mins >= 24 * 60) { newTime = -1; return; }
        }
        newTime = (mins / 60) * 100 + mins % 60;
    }

public:
    const char* name() override { return "Kalender"; }
    bool portraitOK() override { return true; }
    void enter() override {
        if (!loaded) loadEvents();
        view = 0; selEv = -1;
        int t = todayDate();
        if (t) { y = t / 10000; m = t / 100 % 100; selDay = t % 100; }
    }
    bool animated() override { return view == 1; }
    void draw(Gfx& g) override {
        if (view == 0) drawMonth(g);
        else drawAdd(g);
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) {
            if (view == 1) view = 0;
            else core::home();
            core::invalidate();
            return;
        }
        if (view == 1) {
            if (e.y >= kb.y) {
                std::string out;
                int k = kb.onTouch(e, out);
                if (k == ui::Keyboard::K_NONE) return;
                apps::beep(2200, 12);
                if (k == ui::Keyboard::K_TEXT && txt.size() < 60) txt += out;
                else if (k == ui::Keyboard::K_BACKSPACE) ui::utf8PopBack(txt);
                else if (k == ui::Keyboard::K_ENTER || k == ui::Keyboard::K_HIDE) {
                    if (!txt.empty()) {
                        events.push_back({selDate(), newTime, txt});
                        saveEvents();
                        core::toast("Termin gespeichert");
                    }
                    view = 0;
                    swallow = true;
                }
                core::invalidate();
                return;
            }
            if (e.type == TouchEv::TAP && e.y >= 72 && e.y < 108) {
                if (e.x >= SCR_W - 52) stepTime(1);
                else if (e.x >= SCR_W - 164 && e.x < SCR_W - 104) stepTime(-1);
                core::invalidate();
            }
            return;
        }
        if (e.type == TouchEv::DOWN) swallow = false;
        if (swallow || e.type == TouchEv::LONG) return;
        if (e.type != TouchEv::TAP) {
            // Wischen wechselt den Monat
            if (e.type == TouchEv::UP && abs(e.dx()) > 50 && abs(e.dx()) > abs(e.dy()) && e.x0 < panX() + (isPortrait() ? SCR_W : 0)) {
                m += e.dx() < 0 ? 1 : -1;
                if (m > 12) { m = 1; y++; }
                if (m < 1) { m = 12; y--; }
                if (selDay > daysIn(y, m)) selDay = daysIn(y, m);
                selEv = -1;
                core::invalidate();
            }
            return;
        }
        int gx = gridX(), gw = 7 * cellW();
        if (e.y >= 38 && e.y < 66) {
            if (e.x >= gx - 6 && e.x < gx + 36) { m--; if (m < 1) { m = 12; y--; } }
            else if (e.x >= gx + gw - 36 && e.x < gx + gw + 6) { m++; if (m > 12) { m = 1; y++; } }
            if (selDay > daysIn(y, m)) selDay = daysIn(y, m);
            selEv = -1;
            core::invalidate();
            return;
        }
        if (e.x >= gx && e.x < gx + gw && e.y >= gridY() && e.y < gridY() + 6 * cellH()) {
            int k = (e.y - gridY()) / cellH() * 7 + (e.x - gx) / cellW();
            int d = k - weekday(y, m, 1) + 1;
            if (d >= 1 && d <= daysIn(y, m)) { selDay = d; selEv = -1; apps::beep(1600, 8); }
            core::invalidate();
            return;
        }
        int bx, by, bw, bh;
        addBtn(bx, by, bw, bh);
        if (hit(e, bx, by - 2, bw, bh + 4)) {
            view = 1; txt.clear(); newTime = 1800; kb.mode = 0; kb.shiftOnce = true;
            core::invalidate();
            return;
        }
        // Termin antippen / loeschen
        int px = panX(), pw = panW();
        int ty = panY() + (isPortrait() ? 24 : 22) + (holiday(selDate()) ? 16 : 0);
        auto evs = dayEvents(selDate());
        for (size_t k = 0; k < evs.size(); k++, ty += 32) {
            if (!hit(e, px, ty, pw, 28)) continue;
            if (selEv == evs[k] && e.x >= px + pw - 32) {
                events.erase(events.begin() + evs[k]);
                saveEvents();
                core::toast("Termin gelöscht");
                selEv = -1;
            } else selEv = selEv == evs[k] ? -1 : evs[k];
            core::invalidate();
            return;
        }
    }
};
Calendar inst;
}  // namespace

App* apps::calendar() { return &inst; }

// Erinnerungen: einmal pro Minute pruefen (aus globalTick)
void apps::calendarTick() {
    static int lastMin = -1;
    if (!plat::timeValid()) return;
    struct tm t;
    plat::localTime(t);
    int mi = t.tm_hour * 60 + t.tm_min;
    if (mi == lastMin) return;
    lastMin = mi;
    if (!loaded) loadEvents();
    int date = (t.tm_year + 1900) * 10000 + (t.tm_mon + 1) * 100 + t.tm_mday;
    int hm = t.tm_hour * 100 + t.tm_min;
    for (auto& e : events) {
        if (e.date != date) continue;
        bool due = e.time == hm || (e.time < 0 && hm == 800);
        if (!due) continue;
        core::toast("Termin: " + e.text, 8000);
        apps::beep(1800, 400);
    }
}

// Termine fuer die Begleit-App (Text: JJJJMMTT|HHMM|Text je Zeile)
std::string apps::calendarExport() {
    if (!loaded) loadEvents();
    return plat::getStr("cal", "");
}
void apps::calendarReload() { loaded = false; }
