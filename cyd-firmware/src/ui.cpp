#include "ui.h"
#include "perso.h"
#include "store.h"
#include "plat.h"
#include <math.h>
#include <stdio.h>

#include "wallpaper.h"

namespace ui {

void background(Gfx& g, int dim) {
    int d = dim + perso::wallDim;
    if (d > 3) d = 3;
    if (perso::wall == perso::W_CAT || perso::wall == perso::W_CUSTOM) {
        const uint16_t* c = perso::wall == perso::W_CUSTOM ? store::wallpaper(isPortrait()) : nullptr;
        g.wallpaper(c ? c : (isPortrait() ? WALL_PORT : WALL_LAND), d);
    } else if (perso::wall == perso::W_GRADIENT) {
        // Farbverlauf aus der Akzentfarbe: oben kraeftig, unten fast schwarz
        uint32_t a = perso::accent();
        int r = (a >> 16) & 255, gg = (a >> 8) & 255, b = a & 255;
        int k = 4 - d;  // Helligkeit 4/4 .. 1/4
        uint16_t top = rgb(r * k / 6, gg * k / 6, b * k / 6);
        uint16_t mid = rgb(r * k / 14 + 8, gg * k / 14 + 10, b * k / 14 + 22);
        g.gradientV(0, 0, SCR_W, SCR_H / 2, top, mid);
        g.gradientV(0, SCR_H / 2, SCR_W, SCR_H - SCR_H / 2, mid, col::BG);
    } else g.gradientV(0, 0, SCR_W, SCR_H, rgb(22, 30, 56), col::BG);
}

// Hintergrund ohne Abdunkelung (App "Hintergrundbild"); "Aus" zeigt das Katzenbild
void wallpaperFull(Gfx& g) {
    if (perso::wall == perso::W_GRADIENT) {
        int keep = perso::wallDim;
        perso::wallDim = 0;
        background(g, 0);
        perso::wallDim = keep;
        return;
    }
    const uint16_t* c = perso::wall == perso::W_CUSTOM ? store::wallpaper(isPortrait()) : nullptr;
    g.wallpaper(c ? c : (isPortrait() ? WALL_PORT : WALL_LAND), 0);
}

void shadowText(Gfx& g, int x, int y, const char* s, const Font& f, uint16_t c, Align al) {
    g.text(x + 1, y + 1, s, f, rgb(0, 0, 0), al);
    g.text(x, y, s, f, c, al);
}

void glass(Gfx& g, int x, int y, int w, int h, int r, uint8_t a) {
    if (!g.visible(x, y, w, h)) return;
    g.fillRoundRectA(x, y, w, h, r, rgb(16, 22, 40), a);
    g.alpha = 40;
    g.roundRect(x, y, w, h, r, rgb(255, 255, 255));
    g.alpha = 255;
}

std::string clockStr() {
    if (!plat::timeValid()) return "--:--";
    struct tm t;
    plat::localTime(t);
    char b[8];
    snprintf(b, sizeof b, "%02d:%02d", t.tm_hour, t.tm_min);
    return b;
}

void wifiIcon(Gfx& g, int x, int y, uint16_t c, int bars) {
    // 3 Boegen + Punkt, x/y = Mitte unten
    for (int i = 0; i < 3; i++) {
        float r = 4.f + i * 3.5f;
        uint16_t cc = (i < bars) ? c : col::DIM;
        g.arc((float)x, (float)y, r, 1.8f, -45, 45, cc);
    }
    g.fillCircle((float)x, (float)y - 1.f, 1.6f, bars > 0 ? c : col::DIM);
}

void statusIcons(Gfx& g, int rightX, int y) {
    std::string t = clockStr();
    int w = g.text(rightX, y, t, F_BODYB, col::TEXT, AL_RIGHT);
    int bars = 0;
    if (plat::wifiState() == plat::NET_CONNECTED) {
        int r = plat::wifiRssi();
        bars = r > -60 ? 3 : (r > -72 ? 2 : 1);
    }
    wifiIcon(g, rightX - w - 14, y + 12, plat::wifiState() == plat::NET_CONNECTED ? col::TEXT : col::DIM, bars);
}

void header(Gfx& g, const char* title, bool back, uint16_t accent) {
    if (!g.visible(0, 0, SCR_W, HEADER_H)) return;
    g.fillRectA(0, 0, SCR_W, HEADER_H, rgb(8, 11, 22), 170);
    g.fillRectA(0, HEADER_H - 1, SCR_W, 1, rgb(255, 255, 255), 30);
    int tx = 12;
    if (back) {
        g.fillCircleA(18, 18, 13, rgb(255, 255, 255), 34);
        g.line(21, 11, 14, 18, 2.4f, col::TEXT);
        g.line(14, 18, 21, 25, 2.4f, col::TEXT);
        tx = 40;
    }
    g.textFit(tx, 9, title, SCR_W - tx - 96, F_MED, col::TEXT);
    statusIcons(g, SCR_W - 10, 10);
    (void)accent;
}

bool backHit(const TouchEv& e) {
    return e.type == TouchEv::TAP && e.x < 44 && e.y < HEADER_H + 4;
}

void card(Gfx& g, int x, int y, int w, int h, uint16_t c, int r) {
    if (c == col::CARD) glass(g, x, y, w, h, r, 205);  // Standardkarte = Glas
    else g.fillRoundRect(x, y, w, h, r, c);
}

void button(Gfx& g, int x, int y, int w, int h, const char* label, uint16_t bg, uint16_t fg, const Font& f) {
    if (!g.visible(x, y, w, h)) return;
    g.fillRoundRect(x, y, w, h, h > 30 ? 10 : 8, bg);
    g.text(x + w / 2, y + (h - f.lineH) / 2, label, f, fg, AL_CENTER);
}

void pill(Gfx& g, int x, int y, int w, int h, const char* label, bool active) {
    if (!g.visible(x, y, w, h)) return;
    g.fillRoundRect(x, y, w, h, h / 2, active ? col::ACCENT : col::CARD);
    g.text(x + w / 2, y + (h - F_SMALL.lineH) / 2, label, F_SMALL, active ? col::WHITE : col::MUTE, AL_CENTER);
}

void spinner(Gfx& g, int cx, int cy, int r, uint16_t c) {
    float a = (core::now % 1000) * 0.36f;
    g.ring((float)cx, (float)cy, (float)r, 3, col::CARD2);
    g.arc((float)cx, (float)cy, (float)r, 3, a, a + 100, c);
}

void emptyState(Gfx& g, const char* title, const char* sub, int y) {
    g.text(SCR_W / 2, y, title, F_MED, col::TEXT, AL_CENTER);
    if (sub && *sub) {
        auto lines = wrapLines(sub, 270, F_BODY, 4);
        for (size_t i = 0; i < lines.size(); i++)
            g.text(SCR_W / 2, y + 26 + (int)i * 17, lines[i], F_BODY, col::MUTE, AL_CENTER);
    }
}

void scrollbar(Gfx& g, int x, int y, int h, int contentH, int offset) {
    if (contentH <= h) return;
    int bh = h * h / contentH;
    if (bh < 18) bh = 18;
    int by = y + (h - bh) * offset / (contentH - h);
    g.fillRoundRect(x, by, 3, bh, 1, col::LINE);
}

// ───────────────────────────────── Icons (Vektor, skalierbar)
void icon(Gfx& g, IconId id, float cx, float cy, float s, uint16_t c) {
    float u = s / 24.f;  // Entwurfsraster 24x24
#define P(px, py) (cx + ((px) - 12) * u), (cy + ((py) - 12) * u)
    float lw = 2.0f * u;
    switch (id) {
        case IC_NEWS:
            g.roundRect((int)(cx - 9 * u), (int)(cy - 8 * u), (int)(18 * u), (int)(16 * u), (int)(2 * u), c, (int)(1.8f * u + 0.5f));
            g.fillRect((int)(cx - 6 * u), (int)(cy - 5 * u), (int)(6 * u), (int)(5 * u), c);
            g.line(P(14, 8), P(18, 8), lw, c);
            g.line(P(14, 11), P(18, 11), lw, c);
            g.line(P(6, 15), P(18, 15), lw, c);
            break;
        case IC_WEATHER:
            g.fillCircle(P(9, 9), 4.5f * u, rgb(255, 210, 80));
            g.fillCircle(P(10, 15), 4.f * u, c);
            g.fillCircle(P(15, 13), 5.f * u, c);
            g.fillRoundRect((int)(cx - 6 * u), (int)(cy + 2 * u), (int)(14 * u), (int)(5 * u), (int)(2.5f * u), c);
            break;
        case IC_FUEL:
            g.roundRect((int)(cx - 8 * u), (int)(cy - 9 * u), (int)(11 * u), (int)(18 * u), (int)(2 * u), c, (int)(1.8f * u + 0.5f));
            g.fillRect((int)(cx - 6 * u), (int)(cy - 6 * u), (int)(7 * u), (int)(5 * u), c);
            g.line(P(15, 9), P(18, 11), lw, c);
            g.line(P(18, 11), P(18, 18), lw, c);
            g.line(P(18, 18), P(16, 18), lw, c);
            break;
        case IC_WAR: {  // Kerze (Gedenken)
            g.fillRoundRect((int)(cx - 3 * u), (int)(cy - 2 * u), (int)(6 * u), (int)(12 * u), (int)(1 * u), c);
            float fl[8] = {P(12, 3), P(14.5f, 7.5f), P(12, 10), P(9.5f, 7.5f)};
            g.fillPoly(fl, 4, rgb(255, 196, 70));
            g.line(P(6, 22), P(18, 22), lw, c);
            break;
        }
        case IC_NOTES:
            g.roundRect((int)(cx - 8 * u), (int)(cy - 9 * u), (int)(16 * u), (int)(18 * u), (int)(2 * u), c, (int)(1.8f * u + 0.5f));
            g.line(P(8, 8), P(16, 8), lw, c);
            g.line(P(8, 12), P(16, 12), lw, c);
            g.line(P(8, 16), P(13, 16), lw, c);
            break;
        case IC_CLOCK:
        case IC_BELL:
            if (id == IC_CLOCK) {
                g.ring(cx, cy, 9 * u, 1.9f * u, c);
                g.line(P(12, 12), P(12, 7), lw, c);
                g.line(P(12, 12), P(15.5f, 14), lw, c);
            } else {
                float b[10] = {P(6, 17), P(7.5f, 10), P(12, 5.5f), P(16.5f, 10), P(18, 17)};
                g.fillPoly(b, 5, c);
                g.fillCircle(P(12, 19.5f), 2.f * u, c);
            }
            break;
        case IC_CALC:
            g.roundRect((int)(cx - 8 * u), (int)(cy - 10 * u), (int)(16 * u), (int)(20 * u), (int)(2 * u), c, (int)(1.8f * u + 0.5f));
            g.fillRect((int)(cx - 5 * u), (int)(cy - 7 * u), (int)(10 * u), (int)(4 * u), c);
            for (int r = 0; r < 2; r++)
                for (int k = 0; k < 3; k++) g.fillCircle(P(8.5f + k * 3.5f, 13 + r * 4), 1.2f * u, c);
            break;
        case IC_PHOTO:
            g.roundRect((int)(cx - 10 * u), (int)(cy - 8 * u), (int)(20 * u), (int)(16 * u), (int)(2 * u), c, (int)(1.8f * u + 0.5f));
            g.fillTriangle(P(5, 18), P(10, 11), P(15, 18), c);
            g.fillTriangle(P(11, 18), P(15, 13), P(19, 18), c);
            g.fillCircle(P(16, 8.5f), 1.8f * u, c);
            break;
        case IC_VIDEO:
        case IC_PLAY:
            g.fillTriangle(P(8, 5), P(19, 12), P(8, 19), c);
            break;
        case IC_PAUSE:
            g.fillRoundRect((int)(cx - 6 * u), (int)(cy - 7 * u), (int)(4 * u), (int)(14 * u), 1, c);
            g.fillRoundRect((int)(cx + 2 * u), (int)(cy - 7 * u), (int)(4 * u), (int)(14 * u), 1, c);
            break;
        case IC_SNAKE:
            g.line(P(5, 17), P(10, 17), 3 * u, c);
            g.line(P(10, 17), P(10, 9), 3 * u, c);
            g.line(P(10, 9), P(17, 9), 3 * u, c);
            g.fillCircle(P(18, 9), 2.6f * u, c);
            g.fillCircle(P(17, 16), 1.8f * u, rgb(255, 90, 90));
            break;
        case IC_MAZE:
            g.line(P(4, 5), P(20, 5), lw, c);
            g.line(P(4, 5), P(4, 19), lw, c);
            g.line(P(20, 5), P(20, 19), lw, c);
            g.line(P(4, 19), P(20, 19), lw, c);
            g.line(P(8, 9), P(16, 9), lw, c);
            g.line(P(12, 9), P(12, 15), lw, c);
            g.fillCircle(P(8, 15), 1.6f * u, c);
            g.fillCircle(P(16, 15), 1.6f * u, c);
            break;
        case IC_BLOCKS: {
            int b = (int)(5.5f * u);
            int x0 = (int)(cx - b * 1.5f), y0 = (int)(cy - b);
            g.fillRoundRect(x0, y0, b - 1, b - 1, 1, c);
            g.fillRoundRect(x0 + b, y0, b - 1, b - 1, 1, c);
            g.fillRoundRect(x0 + 2 * b, y0, b - 1, b - 1, 1, c);
            g.fillRoundRect(x0 + b, y0 + b, b - 1, b - 1, 1, c);
            break;
        }
        case IC_FLY: {
            g.fillCircle(P(11, 13), 6 * u, c);
            float wing[6] = {P(6, 12), P(11, 9), P(9, 16)};
            g.fillPoly(wing, 3, rgb(255, 255, 255));
            g.fillTriangle(P(16, 11), P(21, 13), P(16, 15), rgb(255, 170, 50));
            break;
        }
        case IC_TTT:
            g.line(P(9.5f, 4), P(9.5f, 20), lw, c);
            g.line(P(14.5f, 4), P(14.5f, 20), lw, c);
            g.line(P(4, 9.5f), P(20, 9.5f), lw, c);
            g.line(P(4, 14.5f), P(20, 14.5f), lw, c);
            break;
        case IC_QUIZ:
            g.arc(cx, cy - 3 * u, 5 * u, 2.4f * u, -90, 150, c);
            g.line(P(14.4f, 12.2f), P(12, 14), 2.4f * u, c);
            g.line(P(12, 14), P(12, 15.5f), 2.4f * u, c);
            g.fillCircle(P(12, 19.5f), 1.6f * u, c);
            break;
        case IC_SETTINGS:
            for (int i = 0; i < 8; i++) {
                float a = i * 0.785398f;
                g.line(cx + sinf(a) * 6 * u, cy - cosf(a) * 6 * u, cx + sinf(a) * 10 * u, cy - cosf(a) * 10 * u, 3.4f * u, c);
            }
            g.ring(cx, cy, 7.5f * u, 3.2f * u, c);
            break;
        case IC_2048: {
            int b = (int)(8.5f * u), gp = (int)(1.5f * u) + 1;
            int x0 = (int)(cx - b - gp / 2.f), y0 = (int)(cy - b - gp / 2.f);
            g.fillRoundRect(x0, y0, b, b, 2, c);
            g.fillRoundRect(x0 + b + gp, y0, b, b, 2, rgb(255, 220, 120));
            g.fillRoundRect(x0, y0 + b + gp, b, b, 2, rgb(255, 220, 120));
            g.fillRoundRect(x0 + b + gp, y0 + b + gp, b, b, 2, c);
            break;
        }
        case IC_SUDOKU:
            g.roundRect((int)(cx - 9 * u), (int)(cy - 9 * u), (int)(18 * u), (int)(18 * u), (int)(2 * u), c, (int)(1.8f * u + 0.5f));
            g.line(P(9, 4), P(9, 20), lw * 0.7f, c);
            g.line(P(15, 4), P(15, 20), lw * 0.7f, c);
            g.line(P(4, 9), P(20, 9), lw * 0.7f, c);
            g.line(P(4, 15), P(20, 15), lw * 0.7f, c);
            g.fillCircle(P(6.5f, 6.5f), 1.4f * u, c);
            g.fillCircle(P(12, 12), 1.4f * u, c);
            g.fillCircle(P(17.5f, 17.5f), 1.4f * u, c);
            break;
        case IC_DICE:
            g.roundRect((int)(cx - 9 * u), (int)(cy - 9 * u), (int)(18 * u), (int)(18 * u), (int)(4 * u), c, (int)(1.8f * u + 0.5f));
            g.fillCircle(P(8, 8), 1.8f * u, c);
            g.fillCircle(P(12, 12), 1.8f * u, c);
            g.fillCircle(P(16, 16), 1.8f * u, c);
            break;
        case IC_TRAIN:
            g.roundRect((int)(cx - 7 * u), (int)(cy - 9 * u), (int)(14 * u), (int)(15 * u), (int)(3 * u), c, (int)(1.8f * u + 0.5f));
            g.fillRect((int)(cx - 5 * u), (int)(cy - 6 * u), (int)(10 * u), (int)(4 * u), c);
            g.fillCircle(P(9, 14), 1.4f * u, c);
            g.fillCircle(P(15, 14), 1.4f * u, c);
            g.line(P(9, 18), P(7, 21), lw, c);
            g.line(P(15, 18), P(17, 21), lw, c);
            break;
        case IC_BALL: {
            g.ring(cx, cy, 9 * u, 1.8f * u, c);
            float pent[10];
            for (int k = 0; k < 5; k++) {
                float a = k * 1.2566f;
                pent[k * 2] = cx + sinf(a) * 3.6f * u; pent[k * 2 + 1] = cy - cosf(a) * 3.6f * u;
            }
            g.fillPoly(pent, 5, c);
            for (int k = 0; k < 5; k++) {
                float a = k * 1.2566f;
                g.line(cx + sinf(a) * 3.6f * u, cy - cosf(a) * 3.6f * u, cx + sinf(a) * 8 * u, cy - cosf(a) * 8 * u, 1.4f * u, c);
            }
            break;
        }
        case IC_ALERT: {
            float tri[6] = {P(12, 3.5f), P(21, 19.5f), P(3, 19.5f)};
            g.fillPoly(tri, 3, c);
            g.line(P(12, 9), P(12, 14), 2.2f * u, rgb(200, 60, 60));
            g.fillCircle(P(12, 16.8f), 1.3f * u, rgb(200, 60, 60));
            break;
        }
        case IC_CAL:
            g.roundRect((int)(cx - 9 * u), (int)(cy - 7 * u), (int)(18 * u), (int)(16 * u), (int)(2 * u), c, (int)(1.8f * u + 0.5f));
            g.fillRect((int)(cx - 9 * u), (int)(cy - 7 * u), (int)(18 * u), (int)(4.5f * u), c);
            g.line(P(8, 3), P(8, 7), lw, c);
            g.line(P(16, 3), P(16, 7), lw, c);
            g.fillRect((int)(cx - 5 * u), (int)(cy + 1 * u), (int)(3 * u), (int)(3 * u), c);
            g.fillRect((int)(cx + 0 * u), (int)(cy + 1 * u), (int)(3 * u), (int)(3 * u), c);
            break;
        case IC_WEB:  // Globus
            g.ring(cx, cy, 9.5f * u, lw, c);
            g.line(P(2.5f, 12), P(21.5f, 12), lw * 0.8f, c);
            g.line(P(4, 7), P(20, 7), lw * 0.7f, c);
            g.line(P(4, 17), P(20, 17), lw * 0.7f, c);
            g.arc(cx + 9 * u, cy, 12 * u, lw * 0.8f, 230, 310, c);
            g.arc(cx - 9 * u, cy, 12 * u, lw * 0.8f, 50, 130, c);
            break;
        case IC_PALETTE: {  // Malerpalette mit Farbtupfern
            g.fillCircle(cx, cy, 10 * u, c);
            uint16_t hole = rgb(120, 60, 140);
            g.fillCircle(P(15.5f, 16), 2.4f * u, hole);
            g.fillCircle(P(7.5f, 9), 1.9f * u, rgb(255, 80, 90));
            g.fillCircle(P(12, 6.5f), 1.9f * u, rgb(255, 200, 60));
            g.fillCircle(P(16.5f, 9), 1.9f * u, rgb(70, 200, 120));
            g.fillCircle(P(7, 14.5f), 1.9f * u, rgb(70, 140, 255));
            break;
        }
        case IC_BACK:
            g.line(P(15, 5), P(8, 12), lw * 1.2f, c);
            g.line(P(8, 12), P(15, 19), lw * 1.2f, c);
            break;
        case IC_REFRESH:
            g.arc(cx, cy, 8 * u, lw, 40, 320, c);
            g.fillTriangle(P(14, 2), P(18, 7.5f), P(12, 8.5f), c);
            break;
        case IC_PLUS:
            g.line(P(12, 5), P(12, 19), lw * 1.2f, c);
            g.line(P(5, 12), P(19, 12), lw * 1.2f, c);
            break;
        case IC_TRASH:
            g.line(P(5, 7), P(19, 7), lw, c);
            g.line(P(10, 4.5f), P(14, 4.5f), lw, c);
            g.roundRect((int)(cx - 5.5f * u), (int)(cy - 4 * u), (int)(11 * u), (int)(14 * u), (int)(2 * u), c, (int)(1.8f * u + 0.5f));
            break;
        case IC_CHECK:
            g.line(P(5, 12.5f), P(10, 17.5f), lw * 1.2f, c);
            g.line(P(10, 17.5f), P(19, 7), lw * 1.2f, c);
            break;
        case IC_KEYBOARD:
            g.roundRect((int)(cx - 10 * u), (int)(cy - 6 * u), (int)(20 * u), (int)(12 * u), (int)(2 * u), c, (int)(1.6f * u + 0.5f));
            for (int k = 0; k < 4; k++) g.fillRect((int)(cx + (-6 + k * 4) * u), (int)(cy - 2.5f * u), (int)(2 * u), (int)(2 * u), c);
            g.fillRect((int)(cx - 5 * u), (int)(cy + 1.5f * u), (int)(10 * u), (int)(2 * u), c);
            break;
    }
#undef P
}

// ───────────────────────────────── Wetter-Symbole
const char* weatherText(int code) {
    switch (code) {
        case 0: return "Klar";
        case 1: return "Überwiegend klar";
        case 2: return "Teilweise bewölkt";
        case 3: return "Bedeckt";
        case 45: case 48: return "Nebel";
        case 51: case 53: case 55: return "Nieselregen";
        case 56: case 57: return "Gefrierender Niesel";
        case 61: return "Leichter Regen";
        case 63: return "Regen";
        case 65: return "Starker Regen";
        case 66: case 67: return "Gefrierender Regen";
        case 71: return "Leichter Schneefall";
        case 73: return "Schneefall";
        case 75: return "Starker Schneefall";
        case 77: return "Schneegriesel";
        case 80: case 81: return "Regenschauer";
        case 82: return "Heftige Schauer";
        case 85: case 86: return "Schneeschauer";
        case 95: return "Gewitter";
        case 96: case 99: return "Gewitter mit Hagel";
    }
    return "–";
}

static void cloud(Gfx& g, float cx, float cy, float s, uint16_t c) {
    g.fillCircle(cx - s * 0.35f, cy + s * 0.05f, s * 0.32f, c);
    g.fillCircle(cx + s * 0.1f, cy - s * 0.12f, s * 0.42f, c);
    g.fillCircle(cx + s * 0.5f, cy + s * 0.08f, s * 0.28f, c);
    g.fillRoundRect((int)(cx - s * 0.67f), (int)(cy + s * 0.02f), (int)(s * 1.45f), (int)(s * 0.36f), (int)(s * 0.18f), c);
}

void weatherIcon(Gfx& g, int code, bool day, float cx, float cy, float s, uint32_t t) {
    const uint16_t SUN = rgb(255, 200, 60), MOON = rgb(230, 230, 250);
    const uint16_t CL = rgb(220, 228, 240), CLD = rgb(150, 160, 180);
    float ph = (t % 6000) / 6000.f * 6.283f;
    bool sunny = code <= 2;
    if (code <= 2) {
        float sx = code == 0 ? cx : cx - s * 0.25f, sy = code == 0 ? cy : cy - s * 0.25f;
        float r = s * (code == 0 ? 0.32f : 0.26f);
        if (day) {
            for (int i = 0; i < 8; i++) {
                float a = i * 0.785f + ph * 0.25f;
                float l0 = r * 1.3f, l1 = r * 1.75f;
                g.line(sx + sinf(a) * l0, sy - cosf(a) * l0, sx + sinf(a) * l1, sy - cosf(a) * l1, s * 0.06f, SUN);
            }
            g.fillCircle(sx, sy, r, SUN);
        } else {
            g.fillCircle(sx, sy, r, MOON);
            g.fillCircle(sx + r * 0.45f, sy - r * 0.3f, r * 0.85f, col::BG);
        }
        if (code == 0) return;
    }
    float drift = sinf(ph) * s * 0.04f;
    if (code == 45 || code == 48) {
        for (int i = 0; i < 4; i++) {
            float o = sinf(ph + i) * s * 0.08f;
            g.fillRoundRect((int)(cx - s * 0.55f + o), (int)(cy - s * 0.3f + i * s * 0.2f), (int)(s * 1.1f), (int)(s * 0.09f),
                            (int)(s * 0.05f), CLD);
        }
        return;
    }
    bool dark = code >= 61 || code == 3;
    cloud(g, cx + drift, cy - (sunny ? 0 : s * 0.1f), s * 0.75f, dark ? CLD : CL);
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {  // Regen
        int n = code == 65 || code == 82 ? 5 : 3;
        for (int i = 0; i < n; i++) {
            float p = fmodf((t / 700.f) + i * 0.37f, 1.f);
            float x = cx - s * 0.35f + i * s * 0.7f / (n - 1 > 0 ? n - 1 : 1);
            float y = cy + s * 0.25f + p * s * 0.35f;
            g.line(x, y, x - s * 0.06f, y + s * 0.12f, s * 0.05f, rgb(90, 170, 255));
        }
    } else if (code >= 71 && code <= 86) {  // Schnee
        for (int i = 0; i < 3; i++) {
            float p = fmodf((t / 1600.f) + i * 0.33f, 1.f);
            float x = cx - s * 0.3f + i * s * 0.3f + sinf(ph * 3 + i) * s * 0.04f;
            g.fillCircle(x, cy + s * 0.25f + p * s * 0.35f, s * 0.05f, col::WHITE);
        }
    } else if (code >= 95) {  // Gewitter
        bool flash = (t % 2400) < 180;
        float b[12] = {cx + s * 0.05f, cy + s * 0.15f, cx - s * 0.12f, cy + s * 0.42f, cx + s * 0.02f, cy + s * 0.42f,
                       cx - s * 0.08f, cy + s * 0.65f, cx + s * 0.18f, cy + s * 0.33f, cx + s * 0.04f, cy + s * 0.33f};
        g.fillPoly(b, 3, flash ? col::WHITE : rgb(255, 210, 60));
        float b2[6] = {b[4], b[5], b[6], b[7], b[8], b[9]};
        g.fillPoly(b2, 3, flash ? col::WHITE : rgb(255, 210, 60));
    }
}

// ───────────────────────────────── Scroller
void Scroller::clamp() {
    float m = (float)maxOffset();
    if (offset < 0) { offset = 0; vel = 0; }
    if (offset > m) { offset = m; vel = 0; }
}

bool Scroller::handle(const TouchEv& e) {
    switch (e.type) {
        case TouchEv::DOWN:
            startOff = offset; vel = 0; lastY = (float)e.y; lastT = core::now; dragging = false;
            return false;
        case TouchEv::MOVE:
            if (!dragging && (e.dy() > 6 || e.dy() < -6)) dragging = true;
            if (dragging) {
                uint32_t dt = core::now - lastT;
                if (dt > 0) vel = vel * 0.4f + 0.6f * ((lastY - e.y) / (float)dt * 41.7f);
                lastY = (float)e.y; lastT = core::now;
                offset = startOff - e.dy();
                clamp();
                core::invalidate();
                return true;
            }
            return false;
        case TouchEv::UP:
            if (dragging) { dragging = false; return true; }
            return false;
        default:
            return e.moved;
    }
}

bool Scroller::tick() {
    if (dragging) return true;
    if (vel > 0.3f || vel < -0.3f) {
        offset += vel;
        vel *= 0.92f;
        clamp();
        return true;
    }
    vel = 0;
    return false;
}

void utf8PopBack(std::string& s) {
    if (s.empty()) return;
    size_t i = s.size() - 1;
    while (i > 0 && ((uint8_t)s[i] & 0xC0) == 0x80) i--;
    s.erase(i);
}

// ───────────────────────────────── Tastatur
namespace {
const char* ROWS_LO[3] = {"q w e r t z u i o p ü", "a s d f g h j k l ö ä", "y x c v b n m ß"};
const char* ROWS_UP[3] = {"Q W E R T Z U I O P Ü", "A S D F G H J K L Ö Ä", "Y X C V B N M ?"};
const char* ROWS_NUM[3] = {"1 2 3 4 5 6 7 8 9 0 €", "- / : ; ( ) & @ \" ' #", "! ? + = * % _ °"};

struct Key { int x, y, w, h; std::string label; int code; };

int splitRow(const char* row, std::string* out) {
    int n = 0;
    std::string cur;
    for (const char* p = row; ; p++) {
        if (*p == ' ' || *p == 0) { if (!cur.empty()) out[n++] = cur; cur.clear(); if (!*p) break; }
        else cur += *p;
    }
    return n;
}

int buildKeys(const Keyboard& kb, Key* keys) {
    const char** rows = kb.mode == 2 ? ROWS_NUM : (kb.mode == 1 || kb.shiftOnce ? ROWS_UP : ROWS_LO);
    int n = 0;
    const int kh = 29, gap = SCR_W < 300 ? 2 : 3;
    int kw = (SCR_W - 4 - 10 * gap) / 11;
    if (kw > 26) kw = 26;
    int total = 11 * (kw + gap) - gap;
    int x0 = (SCR_W - total) / 2;
    int sp = kw + 14;  // Breite Umschalt/Loeschen
    int y = kb.y + 4;
    for (int r = 0; r < 3; r++) {
        std::string lab[12];
        int cnt = splitRow(rows[r], lab);
        if (r == 2) {
            keys[n++] = {x0, y, sp, kh, kb.mode == 2 ? "abc" : "⇧", 100};
            int inner = total - 2 * sp - 2 * gap;
            int xs = x0 + sp + gap + (inner - (cnt * (kw + gap) - gap)) / 2;
            for (int i = 0; i < cnt; i++) keys[n++] = {xs + i * (kw + gap), y, kw, kh, lab[i], Keyboard::K_TEXT};
            keys[n++] = {x0 + total - sp, y, sp, kh, "⌫", Keyboard::K_BACKSPACE};
        } else {
            int xs = x0 + (total - (cnt * (kw + gap) - gap)) / 2;
            for (int i = 0; i < cnt; i++) keys[n++] = {xs + i * (kw + gap), y, kw, kh, lab[i], Keyboard::K_TEXT};
        }
        y += kh + gap;
    }
    // untere Reihe proportional: 123 , Leertaste . Enter Einklappen
    const int W[6] = {44, 26, 132, 26, 44, 23};
    int sum = 0;
    for (int i = 0; i < 6; i++) sum += W[i];
    int avail = total - 5 * gap, x = x0;
    const char* L[6] = {kb.mode == 2 ? "abc" : "123", ",", " ", ".", "↵", "▾"};
    const int C[6] = {101, Keyboard::K_TEXT, Keyboard::K_TEXT, Keyboard::K_TEXT, Keyboard::K_ENTER, Keyboard::K_HIDE};
    for (int i = 0; i < 6; i++) {
        int w = i == 5 ? x0 + total - x : W[i] * avail / sum;
        keys[n++] = {x, y, w, kh, L[i], C[i]};
        x += w + gap;
    }
    return n;
}
}  // namespace

void Keyboard::draw(Gfx& g) {
    if (!g.visible(0, y, SCR_W, H)) return;
    g.fillRect(0, y, SCR_W, H, col::BG2);
    Key keys[48];
    int n = buildKeys(*this, keys);
    for (int i = 0; i < n; i++) {
        Key& k = keys[i];
        bool special = k.code != K_TEXT || k.label == " ";
        bool pressed = (i == pressedKey) && core::now - pressedAt < 180;
        uint16_t bg = pressed ? col::ACCENT : (special ? col::CARD : col::CARD2);
        if (k.code == 100 && (mode == 1 || shiftOnce)) bg = col::ACCENT;
        g.fillRoundRect(k.x, k.y, k.w, k.h, 5, bg);
        const char* lab = k.label.c_str();
        if (k.label == "⇧") {
            float cx = k.x + k.w / 2.f, cy = k.y + k.h / 2.f;
            g.fillTriangle(cx - 7, cy + 1, cx, cy - 7, cx + 7, cy + 1, col::TEXT);
            g.fillRect((int)cx - 3, (int)cy + 1, 6, 6, col::TEXT);
        } else if (k.label == "⌫") {
            float cx = k.x + k.w / 2.f, cy = k.y + k.h / 2.f;
            g.line(cx - 7, cy, cx + 6, cy, 2, col::TEXT);
            g.line(cx - 7, cy, cx - 2, cy - 5, 2, col::TEXT);
            g.line(cx - 7, cy, cx - 2, cy + 5, 2, col::TEXT);
        } else if (k.label == "↵") {
            float cx = k.x + k.w / 2.f, cy = k.y + k.h / 2.f;
            g.line(cx + 7, cy - 6, cx + 7, cy + 2, 2, col::TEXT);
            g.line(cx + 7, cy + 2, cx - 6, cy + 2, 2, col::TEXT);
            g.line(cx - 6, cy + 2, cx - 2, cy - 2, 2, col::TEXT);
            g.line(cx - 6, cy + 2, cx - 2, cy + 6, 2, col::TEXT);
        } else if (k.label == "▾") {
            float cx = k.x + k.w / 2.f, cy = k.y + k.h / 2.f;
            g.fillTriangle(cx - 5, cy - 3, cx + 5, cy - 3, cx, cy + 4, col::TEXT);
        } else {
            g.text(k.x + k.w / 2, k.y + (k.h - F_MED.lineH) / 2 + 1, lab, F_MED, col::TEXT, AL_CENTER);
        }
    }
}

int Keyboard::onTouch(const TouchEv& e, std::string& out) {
    if (e.type != TouchEv::DOWN) return K_NONE;
    Key keys[48];
    int n = buildKeys(*this, keys);
    for (int i = 0; i < n; i++) {
        Key& k = keys[i];
        if (e.x >= k.x - 1 && e.x < k.x + k.w + 2 && e.y >= k.y - 1 && e.y < k.y + k.h + 2) {
            pressedKey = i; pressedAt = core::now;
            core::invalidate();
            if (k.code == 100) {
                if (mode == 2) mode = 0;
                else if (mode == 1) { mode = 0; shiftOnce = false; }
                else if (shiftOnce) { mode = 1; shiftOnce = false; }
                else shiftOnce = true;
                return K_NONE;
            }
            if (k.code == 101) { mode = mode == 2 ? 0 : 2; shiftOnce = false; return K_NONE; }
            if (k.code == K_TEXT) {
                out = k.label;
                if (shiftOnce) shiftOnce = false;
                return K_TEXT;
            }
            return k.code;
        }
    }
    return K_NONE;
}

}  // namespace ui
