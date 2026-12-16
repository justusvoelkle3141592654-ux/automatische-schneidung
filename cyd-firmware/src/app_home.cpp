// Startbildschirm: Katzenfoto als Hintergrund, grosse Uhr, App-Kacheln auf
// mehreren Seiten (Wischen zum Blaettern). Quer 4x2, hochkant 3x3 Kacheln.
#include "apps.h"
#include "plat.h"
#include "perso.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

namespace {

struct Tile {
    const char* key;
    const char* label;
    ui::IconId icon;
    uint16_t c1, c2;
    App* (*target)();
};

const Tile TILES[] = {
    {"news", "Nachrichten", ui::IC_NEWS, rgb(255, 94, 98), rgb(214, 40, 80), apps::news},
    {"weather", "Wetter", ui::IC_WEATHER, rgb(70, 160, 255), rgb(40, 90, 230), apps::weather},
    {"browser", "Browser", ui::IC_WEB, rgb(80, 200, 255), rgb(40, 110, 220), apps::browser},
    {"bahn", "Bahn", ui::IC_TRAIN, rgb(240, 80, 80), rgb(180, 30, 50), apps::bahn},
    {"cal", "Kalender", ui::IC_CAL, rgb(255, 120, 110), rgb(220, 70, 90), apps::calendar},
    {"clock", "Uhr", ui::IC_CLOCK, rgb(80, 220, 170), rgb(20, 160, 130), apps::clock},
    {"notes", "Notizen", ui::IC_NOTES, rgb(255, 214, 80), rgb(240, 160, 30), apps::notes},
    {"sport", "Fußball", ui::IC_BALL, rgb(90, 200, 120), rgb(30, 130, 70), apps::sport},
    {"warn", "Unwetter", ui::IC_ALERT, rgb(255, 196, 70), rgb(240, 130, 30), apps::warn},
    {"fuel", "Sprit", ui::IC_FUEL, rgb(255, 170, 60), rgb(240, 110, 30), apps::fuel},
    {"war", "Kriege", ui::IC_WAR, rgb(120, 130, 160), rgb(70, 78, 110), apps::war},
    {"calc", "Rechner", ui::IC_CALC, rgb(150, 156, 180), rgb(90, 96, 124), apps::calc},
    {"photos", "Bilder", ui::IC_PHOTO, rgb(255, 120, 200), rgb(200, 70, 220), apps::photos},
    {"wallview", "Hintergrundbild", ui::IC_PHOTO, rgb(120, 200, 255), rgb(60, 110, 230), apps::wallview},
    {"dice", "Würfel", ui::IC_DICE, rgb(240, 110, 120), rgb(190, 50, 90), apps::dice},
    {"videos", "Videos", ui::IC_VIDEO, rgb(255, 90, 140), rgb(190, 40, 120), apps::videos},
    {"perso", "Personalisieren", ui::IC_PALETTE, rgb(255, 150, 90), rgb(220, 70, 160), apps::perso},
    {"settings", "Einstellungen", ui::IC_SETTINGS, rgb(130, 140, 165), rgb(80, 88, 112), apps::settings},
    {"snake", "Snake", ui::IC_SNAKE, rgb(90, 220, 110), rgb(30, 150, 80), apps::snake},
    {"blocks", "Blocksturz", ui::IC_BLOCKS, rgb(0, 200, 230), rgb(0, 120, 200), apps::blocks},
    {"2048", "2048", ui::IC_2048, rgb(255, 180, 80), rgb(240, 120, 40), apps::game2048},
    {"sudoku", "Sudoku", ui::IC_SUDOKU, rgb(100, 200, 200), rgb(40, 130, 150), apps::sudoku},
    {"ttt", "TicTacToe", ui::IC_TTT, rgb(190, 110, 255), rgb(120, 60, 220), apps::ttt},
    {"maze", "Labyrinth", ui::IC_MAZE, rgb(110, 120, 255), rgb(70, 60, 200), apps::maze},
    {"fly", "Himmelsflug", ui::IC_FLY, rgb(120, 210, 255), rgb(60, 140, 240), apps::fly},
    {"quiz", "Quiz", ui::IC_QUIZ, rgb(255, 140, 90), rgb(230, 80, 60), apps::quiz},
};
const int ALL = sizeof(TILES) / sizeof(TILES[0]);

// Auswahl und Reihenfolge der Kacheln (Einstellung "apps", z.B. "news,weather,bahn")
std::vector<int> order;
bool orderDirty = true;
void buildOrder() {
    order.clear();
    std::string a = plat::getStr("apps", "");
    size_t p = 0;
    while (p < a.size()) {
        size_t e = a.find(',', p);
        if (e == std::string::npos) e = a.size();
        std::string k = a.substr(p, e - p);
        for (int i = 0; i < ALL; i++)
            if (k == TILES[i].key && std::find(order.begin(), order.end(), i) == order.end()) order.push_back(i);
        p = e + 1;
    }
    if (order.empty())
        for (int i = 0; i < ALL; i++) order.push_back(i);
    // Einstellungen muessen immer erreichbar sein
    for (int i = 0; i < ALL; i++)
        if (!strcmp(TILES[i].key, "settings") && std::find(order.begin(), order.end(), i) == order.end()) order.push_back(i);
    orderDirty = false;
}
int NTiles() { if (orderDirty) buildOrder(); return (int)order.size(); }
const Tile& tileAt(int k) { return TILES[order[k]]; }

const char* WD[7] = {"Sonntag", "Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag"};
const char* MON[12] = {"Januar", "Februar", "März", "April", "Mai", "Juni",
                       "Juli", "August", "September", "Oktober", "November", "Dezember"};

class Home : public App {
    int page = 0;
    float slide = 0;  // aktuelle Verschiebung in Pixel
    float slideTarget = 0;
    bool dragging = false;
    int pressed = -1;
    uint32_t pressedAt = 0;

    // Raster je nach Ausrichtung
    int cols() const { return isPortrait() ? 3 : 4; }
    int rows() const { return isPortrait() ? 3 : 2; }
    int perPage() const { return cols() * rows(); }
    int pages() const { return (NTiles() + perPage() - 1) / perPage(); }
    int gridY() const { return isPortrait() ? 100 : 66; }
    int rowH() const { return isPortrait() ? 66 : 76; }
    int colW() const { return SCR_W / cols(); }
    int dotsY() const { return SCR_H - 13; }

public:
    const char* name() override { return "Start"; }
    bool portraitOK() override { return true; }
    int bgDim() override { return 0; }
    void enter() override {
        if (page >= pages()) page = pages() - 1;
        slide = slideTarget = -page * SCR_W;
        pressed = -1;
    }

    bool animated() override { return dragging || fabsf(slide - slideTarget) > 0.5f || pressed >= 0; }

    void tick() override {
        if (!dragging) {
            float d = slideTarget - slide;
            slide += d * 0.35f;
            if (fabsf(d) < 0.5f) slide = slideTarget;
        }
        if (pressed >= 0 && core::now - pressedAt > 140) {
            int p = pressed;
            pressed = -1;
            if (p < NTiles() && tileAt(p).target) core::go(tileAt(p).target());
        }
    }

    void drawTile(Gfx& g, const Tile& t, int x, int y, bool isPressed) {
        int cw = colW();
        if (!g.visible(x, y, cw, rowH())) return;
        int cx = x + cw / 2;
        int s = isPressed ? 44 : 48;
        int ix = cx - s / 2, iy = y + 2 + (48 - s) / 2;
        g.fillRoundRectA(ix + 1, iy + 3, s, s, 14, rgb(0, 0, 0), 90);  // Schatten
        if (perso::tileStyle == 2) {  // Glas: halbtransparent, Symbol in Farbe
            g.fillRoundRectA(ix, iy, s, s, 14, rgb(16, 22, 40), 170);
            g.alpha = 70;
            g.roundRect(ix, iy, s, s, 14, rgb(255, 255, 255));
            g.alpha = 255;
            ui::icon(g, t.icon, (float)cx, (float)(iy + s / 2), s * 0.52f, t.c1);
        } else {
            uint16_t a = perso::tileStyle == 1 ? col::ACCENT : t.c1, b = perso::tileStyle == 1 ? col::ACCENT2 : t.c2;
            g.gradRoundRect(ix, iy, s, s, 14, a, b);
            g.alpha = 60;  // feiner Glanz oben
            g.fillRoundRect(ix + 3, iy + 2, s - 6, s / 3, 10, rgb(255, 255, 255));
            g.alpha = 255;
            ui::icon(g, t.icon, (float)cx, (float)(iy + s / 2), s * 0.52f, col::WHITE);
        }
        g.textFit(cx + 1, y + 55, t.label, cw - 4, F_SMALL, rgb(0, 0, 0), AL_CENTER);
        g.textFit(cx, y + 54, t.label, cw - 4, F_SMALL, col::WHITE, AL_CENTER);
    }

    void drawTop(Gfx& g) {
        std::string t = ui::clockStr();
        char date[96] = "Keine Uhrzeit – WLAN verbinden";
        if (plat::timeValid()) {
            struct tm tm;
            plat::localTime(tm);
            snprintf(date, sizeof date, "%s, %d. %s", WD[tm.tm_wday], tm.tm_mday, MON[tm.tm_mon]);
        }
        std::string gr = perso::greeting();
        if (!gr.empty()) {  // Begruessung statt Datum, Datum kurz dahinter
            if (plat::timeValid()) {
                struct tm tm;
                plat::localTime(tm);
                char sd[16];
                snprintf(sd, sizeof sd, " · %.2s. %d.%d.", WD[tm.tm_wday], tm.tm_mday, tm.tm_mon + 1);
                if (textWidth((gr + sd).c_str(), F_SMALL) <= (isPortrait() ? 230 : 190)) gr += sd;
            }
            snprintf(date, sizeof date, "%s", gr.c_str());
        }
        int temp, code;
        bool day;
        bool hasW = apps::weatherSummary(temp, code, day);
        char tb[12];
        if (hasW) snprintf(tb, sizeof tb, "%d°", temp);
        bool on = plat::wifiState() == plat::NET_CONNECTED;
        if (isPortrait()) {
            if (!g.visible(0, 0, SCR_W, 100)) return;
            ui::shadowText(g, SCR_W / 2, 6, t.c_str(), F_HUGE, col::WHITE, AL_CENTER);
            ui::shadowText(g, SCR_W / 2, 64, date, F_BODY, rgb(220, 228, 245), AL_CENTER);
            if (hasW) {
                int w = textWidth(tb, F_BODYB) + 26;
                int x = SCR_W / 2 - w / 2;
                ui::weatherIcon(g, code, day, (float)(x + 9), 90.f, 18.f, core::now);
                ui::shadowText(g, x + 22, 82, tb, F_BODYB, col::WHITE);
            }
            ui::wifiIcon(g, SCR_W - 16, 18, on ? col::WHITE : col::DIM, on ? 3 : 0);
        } else {
            if (!g.visible(0, 0, SCR_W, 60)) return;
            ui::shadowText(g, 16, 4, t.c_str(), F_LARGE, col::WHITE);
            ui::shadowText(g, 18, 39, date, F_SMALL, rgb(220, 228, 245));
            int rx = SCR_W - 14;
            if (hasW) {
                int w = textWidth(tb, F_TITLE);
                ui::shadowText(g, rx, 12, tb, F_TITLE, col::WHITE, AL_RIGHT);
                ui::weatherIcon(g, code, day, (float)(rx - w - 20), 24.f, 30.f, core::now);
                rx -= w + 46;
            }
            ui::wifiIcon(g, rx - 6, 32, on ? col::WHITE : col::DIM, on ? 3 : 0);
        }
    }

    void draw(Gfx& g) override {
        drawTop(g);
        int sx = (int)slide, pp = perPage(), c = cols();
        for (int p = 0; p < pages(); p++) {
            int px = p * SCR_W + sx;
            if (px <= -SCR_W || px >= SCR_W) continue;
            for (int i = 0; i < pp; i++) {
                int k = p * pp + i;
                if (k >= NTiles()) break;
                int x = px + (i % c) * colW(), y = gridY() + (i / c) * rowH();
                drawTile(g, tileAt(k), x, y, pressed == k);
            }
        }
        // Seitenpunkte
        int dy = dotsY();
        if (g.visible(0, dy - 4, SCR_W, 14)) {
            float pos = -slide / SCR_W;
            int n = pages(), total = n * 9 + 12;
            int x = SCR_W / 2 - total / 2;
            for (int p = 0; p < n; p++) {
                float act = 1.f - fminf(1.f, fabsf(pos - p));
                int w = 6 + (int)(act * 12);
                g.fillRoundRectA(x, dy, w, 6, 3, col::WHITE, (uint8_t)(90 + act * 165));
                x += w + 4;
            }
        }
    }

    void onTouch(const TouchEv& e) override {
        int n = pages();
        switch (e.type) {
            case TouchEv::MOVE:
                if (!dragging && abs(e.dx()) > 12 && abs(e.dx()) > abs(e.dy())) dragging = true;
                if (dragging) {
                    float s = -page * SCR_W + e.dx();
                    if (s > 30) s = 30;
                    if (s < -(n - 1) * SCR_W - 30) s = -(n - 1) * SCR_W - 30;
                    slide = s;
                    core::invalidate();
                }
                break;
            case TouchEv::UP:
                if (dragging) {
                    dragging = false;
                    if (e.dx() < -50 && page < n - 1) page++;
                    else if (e.dx() > 50 && page > 0) page--;
                    slideTarget = -page * SCR_W;
                }
                break;
            case TouchEv::TAP: {
                int gy = gridY();
                if (e.y >= gy && e.y < gy + rows() * rowH()) {
                    int c = e.x / colW(), r = (e.y - gy) / rowH();
                    int k = page * perPage() + r * cols() + c;
                    if (k < NTiles()) { pressed = k; pressedAt = core::now; }
                } else if (e.y > dotsY() - 12) {
                    page = e.x > SCR_W / 2 ? std::min(page + 1, n - 1) : std::max(page - 1, 0);
                    slideTarget = -page * SCR_W;
                }
                break;
            }
            default: break;
        }
    }
};

Home inst;

// ── Nachtuhr: grosse Uhr auf abgedunkeltem Katzenbild, Beruehrung = zurueck
class NightClock : public App {
public:
    App* back = nullptr;
    const char* name() override { return "Nachtuhr"; }
    bool portraitOK() override { return true; }
    bool allowSaver() override { return false; }
    int bgDim() override { return 2; }
    void enter() override { plat::setBacklight(40); }
    void leave() override { plat::setBacklight((uint8_t)perso::brightness()); }
    void draw(Gfx& g) override {
        std::string t = ui::clockStr();
        char date[48] = "";
        if (plat::timeValid()) {
            struct tm tm;
            plat::localTime(tm);
            snprintf(date, sizeof date, "%s, %d. %s", WD[tm.tm_wday], tm.tm_mday, MON[tm.tm_mon]);
        }
        int cy = SCR_H / 2 - 40;
        ui::shadowText(g, SCR_W / 2, cy, t.c_str(), F_HUGE, rgb(220, 226, 240), AL_CENTER);
        ui::shadowText(g, SCR_W / 2, cy + 62, date, F_BODY, rgb(150, 160, 185), AL_CENTER);
        int temp, code;
        bool day;
        if (apps::weatherSummary(temp, code, day)) {
            char b[12];
            snprintf(b, sizeof b, "%d°", temp);
            int w = textWidth(b, F_BODYB) + 26;
            int x = SCR_W / 2 - w / 2;
            ui::weatherIcon(g, code, day, (float)(x + 9), (float)(cy + 98), 18.f, 0);
            ui::shadowText(g, x + 22, cy + 90, b, F_BODYB, rgb(170, 180, 205));
        }
    }
    void onTouch(const TouchEv& e) override {
        if (e.type == TouchEv::TAP) core::go(back ? back : apps::home());
    }
};
NightClock nightInst;
}  // namespace

App* apps::home() { return &inst; }
void apps::startNightClock() {
    if (core::current() == &nightInst) return;
    nightInst.back = core::current();
    core::go(&nightInst);
}

void apps::homeReload() { orderDirty = true; core::invalidate(); }
int apps::tileCount() { return ALL; }
const char* apps::tileKey(int i) { return TILES[i].key; }
const char* apps::tileLabel(int i) { return TILES[i].label; }
