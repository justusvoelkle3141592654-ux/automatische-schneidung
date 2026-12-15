// Gemeinsame Helfer fuer die Spiele
#pragma once
#include "apps.h"
#include "plat.h"
#include <stdio.h>

namespace game {

inline int rnd(int n) { return n > 0 ? (int)(plat::randomU32() % (uint32_t)n) : 0; }

// Kopfzeile mit Punkten und Rekord
inline void header(Gfx& g, const char* title, int score, int best) {
    ui::header(g, title);
    if (!g.visible(0, 0, SCR_W, ui::HEADER_H)) return;
    char b[32];
    snprintf(b, sizeof b, "%d", score);
    g.text(236, 1, b, F_MED, col::TEXT, AL_RIGHT);
    snprintf(b, sizeof b, "Rekord %d", best);
    g.text(236, 20, b, F_SMALL, col::MUTE, AL_RIGHT);
}

// Karte "Spiel vorbei" / "Bereit"
inline void overlay(Gfx& g, const char* title, const char* sub, const char* btn) {
    int w = 220, h = 112, x = (SCR_W - w) / 2, y = 78;
    if (!g.visible(x, y, w, h)) return;
    g.fillRoundRect(x, y, w, h, 14, col::CARD);
    g.roundRect(x, y, w, h, 14, col::LINE);
    g.text(SCR_W / 2, y + 12, title, F_TITLE, col::TEXT, AL_CENTER);
    g.textFit(SCR_W / 2, y + 40, sub, w - 20, F_BODY, col::MUTE, AL_CENTER);
    ui::button(g, x + 40, y + 64, w - 80, 34, btn, col::ACCENT, col::WHITE, F_BODYB);
}

inline bool overlayHit(const TouchEv& e) { return e.type == TouchEv::TAP && e.y > 60 && e.y < 200; }

inline int loadBest(const char* key) { return plat::getInt(key, 0); }
inline void saveBest(const char* key, int v) { plat::putInt(key, v); }

// Wischrichtung aus einem Zug: 0 rechts, 1 unten, 2 links, 3 oben, -1 keine
inline int swipeDir(const TouchEv& e, int minDist = 18) {
    int dx = e.dx(), dy = e.dy();
    if (abs(dx) < minDist && abs(dy) < minDist) return -1;
    if (abs(dx) > abs(dy)) return dx > 0 ? 0 : 2;
    return dy > 0 ? 1 : 3;
}
const int DX[4] = {1, 0, -1, 0};
const int DY[4] = {0, 1, 0, -1};

}  // namespace game
