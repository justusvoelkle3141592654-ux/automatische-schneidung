// Startbildschirm: 2 Seiten mit je 8 Apps, Wischen zum Blaettern.
#include "apps.h"
#include "plat.h"
#include <math.h>
#include <stdio.h>

namespace {

struct Tile {
    const char* label;
    ui::IconId icon;
    uint16_t c1, c2;
    App* (*target)();
};

const Tile PAGES[2][8] = {  // Seite 2 hat 7 Apps
    {
        {"Nachrichten", ui::IC_NEWS, rgb(255, 94, 98), rgb(214, 40, 80), apps::news},
        {"Wetter", ui::IC_WEATHER, rgb(70, 160, 255), rgb(40, 90, 230), apps::weather},
        {"Sprit", ui::IC_FUEL, rgb(255, 170, 60), rgb(240, 110, 30), apps::fuel},
        {"Kriege", ui::IC_WAR, rgb(120, 130, 160), rgb(70, 78, 110), apps::war},
        {"Notizen", ui::IC_NOTES, rgb(255, 214, 80), rgb(240, 160, 30), apps::notes},
        {"Uhr", ui::IC_CLOCK, rgb(80, 220, 170), rgb(20, 160, 130), apps::clock},
        {"Rechner", ui::IC_CALC, rgb(150, 156, 180), rgb(90, 96, 124), apps::calc},
        {"Bilder", ui::IC_PHOTO, rgb(255, 120, 200), rgb(200, 70, 220), apps::photos},
    },
    {
        {"Snake", ui::IC_SNAKE, rgb(90, 220, 110), rgb(30, 150, 80), apps::snake},
        {"Labyrinth", ui::IC_MAZE, rgb(110, 120, 255), rgb(70, 60, 200), apps::maze},
        {"Blocksturz", ui::IC_BLOCKS, rgb(0, 200, 230), rgb(0, 120, 200), apps::blocks},
        {"Himmelsflug", ui::IC_FLY, rgb(120, 210, 255), rgb(60, 140, 240), apps::fly},
        {"TicTacToe", ui::IC_TTT, rgb(190, 110, 255), rgb(120, 60, 220), apps::ttt},
        {"Quiz", ui::IC_QUIZ, rgb(255, 140, 90), rgb(230, 80, 60), apps::quiz},
        {"Videos", ui::IC_VIDEO, rgb(255, 90, 140), rgb(190, 40, 120), apps::videos},
        {"Einstellungen", ui::IC_SETTINGS, rgb(130, 140, 165), rgb(80, 88, 112), apps::settings},
    }};

const char* WD[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};
const char* MON[12] = {"Jan", "Feb", "März", "Apr", "Mai", "Juni", "Juli", "Aug", "Sep", "Okt", "Nov", "Dez"};

const int GRID_Y = 62, ROW_H = 80, COL_W = 80;

class Home : public App {
    int page = 0;
    float slide = 0;      // aktuelle Verschiebung in Pixel
    float slideTarget = 0;
    bool dragging = false;
    int pressed = -1;
    uint32_t pressedAt = 0;

public:
    const char* name() override { return "Start"; }
    void enter() override { slide = slideTarget = -page * SCR_W; pressed = -1; }

    bool animated() override { return dragging || fabsf(slide - slideTarget) > 0.5f || pressed >= 0; }

    void tick() override {
        if (!dragging) {
            float d = slideTarget - slide;
            slide += d * 0.35f;
            if (fabsf(d) < 0.5f) slide = slideTarget;
        }
        if (pressed >= 0 && core::now - pressedAt > 160) {
            int p = pressed;
            pressed = -1;
            if (!PAGES[p / 8][p % 8].target) return;
            App* a = PAGES[p / 8][p % 8].target();
            core::go(a);
        }
    }

    void drawTile(Gfx& g, const Tile& t, int x, int y, bool isPressed) {
        int cx = x + COL_W / 2;
        int s = isPressed ? 44 : 48;
        int ix = cx - s / 2, iy = y + 4 + (48 - s) / 2;
        if (!g.visible(x, y, COL_W, ROW_H)) return;
        g.gradRoundRect(ix, iy, s, s, 13, t.c1, t.c2);
        ui::icon(g, t.icon, (float)cx, (float)(iy + s / 2), s * 0.55f, col::WHITE);
        g.textFit(cx, y + 57, t.label, COL_W - 4, F_SMALL, isPressed ? col::ACCENT : col::TEXT, AL_CENTER);
    }

    void draw(Gfx& g) override {
        // Kopfbereich: Uhrzeit, Datum, Wetter, WLAN
        if (g.visible(0, 0, SCR_W, 56)) {
            std::string t = ui::clockStr();
            g.text(14, 6, t, F_LARGE, col::TEXT);
            char date[40] = "Keine Uhrzeit – WLAN verbinden";
            if (plat::timeValid()) {
                struct tm tm;
                plat::localTime(tm);
                snprintf(date, sizeof date, "%s, %d. %s", WD[tm.tm_wday], tm.tm_mday, MON[tm.tm_mon]);
            }
            g.text(16, 40, date, F_SMALL, col::MUTE);
            int temp, code;
            bool day;
            int rx = SCR_W - 12;
            if (apps::weatherSummary(temp, code, day)) {
                char b[12];
                snprintf(b, sizeof b, "%d°", temp);
                int w = g.text(rx, 12, b, F_TITLE, col::TEXT, AL_RIGHT);
                ui::weatherIcon(g, code, day, (float)(rx - w - 20), 24.f, 30.f, core::now);
                rx -= w + 44;
            }
            bool on = plat::wifiState() == plat::NET_CONNECTED;
            ui::wifiIcon(g, rx - 8, 32, on ? col::TEXT : col::DIM, on ? 3 : 0);
        }
        // Kacheln beider Seiten (verschoben um 'slide')
        int sx = (int)slide;
        for (int p = 0; p < 2; p++) {
            int px = p * SCR_W + sx;
            if (px <= -SCR_W || px >= SCR_W) continue;
            for (int i = 0; i < 8; i++) {
                if (!PAGES[p][i].label) continue;
                int x = px + (i % 4) * COL_W, y = GRID_Y + (i / 4) * ROW_H;
                drawTile(g, PAGES[p][i], x, y, pressed == p * 8 + i);
            }
        }
        // Seitenpunkte
        if (g.visible(0, 222, SCR_W, 14)) {
            float pos = -slide / SCR_W;
            for (int p = 0; p < 2; p++) {
                float act = 1.f - fminf(1.f, fabsf(pos - p));
                int w = 7 + (int)(act * 12);
                int x = SCR_W / 2 - 16 + p * 26 - w / 2 + 4;
                g.fillRoundRect(x, 226, w, 7, 3, lerp565(col::CARD2, col::ACCENT, (int)(act * 100), 100));
            }
        }
    }

    void onTouch(const TouchEv& e) override {
        switch (e.type) {
            case TouchEv::MOVE:
                if (!dragging && abs(e.dx()) > 12 && abs(e.dx()) > abs(e.dy())) dragging = true;
                if (dragging) {
                    float s = -page * SCR_W + e.dx();
                    if (s > 30) s = 30;
                    if (s < -SCR_W - 30) s = -SCR_W - 30;
                    slide = s;
                    core::invalidate();
                }
                break;
            case TouchEv::UP:
                if (dragging) {
                    dragging = false;
                    if (e.dx() < -50 && page < 1) page++;
                    else if (e.dx() > 50 && page > 0) page--;
                    slideTarget = -page * SCR_W;
                }
                break;
            case TouchEv::TAP: {
                if (e.y >= GRID_Y && e.y < GRID_Y + 2 * ROW_H) {
                    int c = e.x / COL_W, r = (e.y - GRID_Y) / ROW_H;
                    pressed = page * 8 + r * 4 + c;
                    pressedAt = core::now;
                } else if (e.y > 215) {
                    page = e.x > SCR_W / 2 ? 1 : 0;
                    slideTarget = -page * SCR_W;
                }
                break;
            }
            default: break;
        }
    }
};

Home inst;
}  // namespace

App* apps::home() { return &inst; }
