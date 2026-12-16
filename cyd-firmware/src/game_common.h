// Gemeinsamer Rahmen fuer alle Spiele:
//  - Vollbild-Spielfeld, die Kopfzeile faehrt nach dem Start nach oben weg
//    (kleiner Pause-Knopf bleibt), im Pause-/Startmenue ist sie wieder da
//  - Startmenue mit Schwierigkeitsgrad (und optional einer zweiten Auswahl)
//  - Pause-Menue und "Spiel vorbei"-Karte im Glas-Design
#pragma once
#include "apps.h"
#include "plat.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

namespace game {

inline int rnd(int n) { return n > 0 ? (int)(plat::randomU32() % (uint32_t)n) : 0; }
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

const uint16_t SEG_BG = rgb(20, 26, 46);

class GameBase : public App {
public:
    enum State { MENU, PLAY, PAUSE, OVER };

protected:
    int state = MENU;
    int diff = 1;  // 0 leicht, 1 mittel, 2 schwer
    int opt = 0;   // zweite Auswahl (z.B. Gegner, Kategorie)
    int score = 0, best = 0;
    bool newBest = false;
    bool startedPortrait = false;
    std::string overTitle, overSub;

    // ── von den Spielen zu fuellen
    virtual const char* title() = 0;
    virtual const char* key() = 0;  // Kuerzel fuer Einstellungen, z.B. "sn"
    virtual const char* intro() { return ""; }
    virtual void newGame() = 0;
    virtual void playTick() {}
    virtual void drawGame(Gfx& g) = 0;
    virtual void touchGame(const TouchEv& e) {}
    virtual bool playAnimated() { return true; }
    virtual bool showScore() { return true; }   // Punkte-Pille oben rechts
    virtual bool floatPause() { return true; }  // schwebender Pause-Knopf
    virtual bool hasBest() { return true; }
    // Auswahl im Startmenue: Zeile 0..optRows()-1; die letzte ist der Schwierigkeitsgrad
    virtual int optRows() { return 1; }
    virtual const char* optLabel(int row) { return "Schwierigkeit"; }
    virtual int optCount(int row) { return 3; }
    virtual const char* optItem(int row, int i) {
        static const char* D[3] = {"Leicht", "Mittel", "Schwer"};
        return D[i];
    }
    virtual bool optEnabled(int row) { return true; }
    int& optRef(int row) { return row == optRows() - 1 ? diff : opt; }

    // ── Hilfen fuer die Spiele
    void gameOver(const char* t, const char* sub) {
        state = OVER;
        overAt = core::now;
        overTitle = t;
        overSub = sub ? sub : "";
        newBest = false;
        if (hasBest() && score > best) {
            newBest = best > 0;
            best = score;
            char k[16];
            snprintf(k, sizeof k, "%sbest", key());
            saveBest(k, best);
        }
        core::invalidate();
    }
    void pause() { state = PAUSE; core::invalidate(); }
    void start() {
        char k[16];
        snprintf(k, sizeof k, "%sdiff", key());
        plat::putInt(k, diff);
        snprintf(k, sizeof k, "%sopt", key());
        plat::putInt(k, opt);
        score = 0;
        newGame();
        startedPortrait = isPortrait();
        state = PLAY;
        hudUntil = core::now + 2200;
        core::invalidate();
    }
    bool hudHidden() const { return hud < 0.5f; }
    // Bereich, den der schwebende Pause-Knopf belegt
    static bool inPauseBtn(int x, int y) { return x < 40 && y < 36; }

public:
    bool allowSaver() override { return state != PLAY; }
    int bgDim() override { return -1; }

    void enter() override {
        char k[16];
        snprintf(k, sizeof k, "%sbest", key());
        best = loadBest(k);
        snprintf(k, sizeof k, "%sdiff", key());
        diff = plat::getInt(k, 1);
        if (diff < 0 || diff > 2) diff = 1;
        snprintf(k, sizeof k, "%sopt", key());
        opt = plat::getInt(k, 0);
        if (optRows() > 1 && (opt < 0 || opt >= optCount(0))) opt = 0;
        if (state == PLAY) state = PAUSE;
        if (state == PAUSE && startedPortrait != isPortrait()) state = MENU;  // gedreht: Feld passt nicht mehr
        if (state == MENU || state == OVER) { score = 0; newGame(); state = MENU; }
        hud = 1;
    }
    void leave() override {
        if (state == PLAY) state = PAUSE;
    }

    bool animated() override {
        bool hudMoving = (hud > 0.01f && hud < 0.99f) || (state == PLAY && hud > 0.5f && core::now >= hudUntil);
        if (state == PLAY) return playAnimated() || hudMoving;
        if (state == OVER && core::now - overAt < 800) return true;
        return hudMoving;
    }

    void tick() override {
        float target = (state != PLAY || core::now < hudUntil) ? 1.f : 0.f;
        float d = target - hud;
        hud += d * 0.28f;
        if (fabsf(d) < 0.02f) hud = target;
        if (state == PLAY) playTick();
    }

    void draw(Gfx& g) override {
        drawGame(g);
        if (state == PLAY) {
            if (hud < 0.6f) drawFloat(g);
        } else {
            if (state != OVER || core::now - overAt >= 700) {
                g.fillRectA(0, 0, SCR_W, SCR_H, rgb(0, 0, 0), 120);
                if (state == MENU) drawMenu(g);
                else if (state == PAUSE) drawPause(g);
                else drawOver(g);
            }
        }
        if (hud > 0.02f) drawHeader(g, (int)(-(1 - hud) * (ui::HEADER_H + 2)));
    }

    void onTouch(const TouchEv& e) override {
        if (state == PLAY) {
            if (!hudHidden()) {
                if (ui::backHit(e)) { pause(); return; }
                if (e.y0 < ui::HEADER_H && e.type == TouchEv::TAP) return;
            } else if (floatPause() && inPauseBtn(e.x0, e.y0)) {
                if (e.type == TouchEv::TAP) pause();
                return;
            }
            touchGame(e);
            return;
        }
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type != TouchEv::TAP) return;
        if (state == MENU) touchMenu(e);
        else if (state == PAUSE) touchPause(e);
        else if (core::now - overAt >= 700) touchOver(e);
    }

private:
    float hud = 1;
    uint32_t hudUntil = 0, overAt = 0;
    std::vector<std::string> introLines;
    int introW = -1;

    void drawHeader(Gfx& g, int yo) {
        const int H = ui::HEADER_H;
        if (!g.visible(0, yo, SCR_W, H)) return;
        g.fillRectA(0, yo, SCR_W, H, rgb(8, 11, 22), 185);
        g.fillRectA(0, yo + H - 1, SCR_W, 1, rgb(255, 255, 255), 30);
        float cy = yo + 18.f;
        g.fillCircleA(18, cy, 13, rgb(255, 255, 255), 34);
        if (state == PLAY) {  // im Spiel: Pause statt Zurueck
            g.fillRoundRect(13, (int)cy - 6, 4, 12, 1, col::TEXT);
            g.fillRoundRect(20, (int)cy - 6, 4, 12, 1, col::TEXT);
        } else {
            g.line(21, cy - 7, 14, cy, 2.4f, col::TEXT);
            g.line(14, cy, 21, cy + 7, 2.4f, col::TEXT);
        }
        g.textFit(40, yo + 9, title(), SCR_W - 140, F_MED, col::TEXT);
        if (showScore() && state != MENU) {
            char b[24];
            snprintf(b, sizeof b, "%d", score);
            g.text(SCR_W - 12, yo + 2, b, F_MED, col::TEXT, AL_RIGHT);
            if (hasBest()) {
                snprintf(b, sizeof b, "Rekord %d", best);
                g.text(SCR_W - 12, yo + 20, b, F_SMALL, col::MUTE, AL_RIGHT);
            }
        } else {
            std::string t = ui::clockStr();
            g.text(SCR_W - 12, yo + 10, t, F_BODYB, col::MUTE, AL_RIGHT);
        }
    }

    void drawFloat(Gfx& g) {
        if (floatPause() && g.visible(0, 0, 40, 36)) {
            g.fillCircleA(17, 16, 12.5f, rgb(0, 0, 0), 120);
            g.alpha = 60;
            g.ring(17, 16, 12.5f, 1, col::WHITE);
            g.alpha = 255;
            g.fillRoundRect(12, 10, 4, 12, 1, col::WHITE);
            g.fillRoundRect(19, 10, 4, 12, 1, col::WHITE);
        }
        if (showScore() && g.visible(SCR_W - 90, 0, 90, 30)) {
            char b[16];
            snprintf(b, sizeof b, "%d", score);
            int w = textWidth(b, F_BODYB) + 22;
            if (w < 40) w = 40;
            g.fillRoundRectA(SCR_W - 6 - w, 4, w, 24, 12, rgb(0, 0, 0), 120);
            g.text(SCR_W - 6 - w / 2, 9, b, F_BODYB, col::WHITE, AL_CENTER);
        }
    }

    // ── Startmenue
    struct MenuL {
        int x, y, w, h, titleY, introY, btnY, bestY;
        int rowY[3], perLine[3];
        bool showTitle;
    };
    MenuL menuL() {
        MenuL m;
        m.w = SCR_W - 24 < 276 ? SCR_W - 24 : 276;
        m.x = (SCR_W - m.w) / 2;
        if (introW != m.w) { introLines = wrapLines(intro(), m.w - 28, F_SMALL, 2); introW = m.w; }
        int h = 12;
        const int titleH = 30;
        m.introY = h;
        h += introLines.empty() ? 0 : (int)introLines.size() * 14 + 8;
        for (int r = 0; r < optRows(); r++) {
            int n = optCount(r);
            m.perLine[r] = n > 3 ? 3 : n;
            int lines = (n + m.perLine[r] - 1) / m.perLine[r];
            m.rowY[r] = h;
            h += 16 + lines * 30 + 4;
        }
        m.btnY = h + 2;
        h += 46;
        m.bestY = h;
        if (hasBest() && best > 0) h += 16;
        h += 8;
        int avail = SCR_H - ui::HEADER_H - 8;
        m.showTitle = h + titleH <= avail;
        int off = m.showTitle ? titleH : 0;
        m.titleY = 12;
        m.introY += off;
        for (int r = 0; r < optRows(); r++) m.rowY[r] += off;
        m.btnY += off;
        m.bestY += off;
        h += off;
        m.h = h;
        m.y = ui::HEADER_H + (SCR_H - ui::HEADER_H - h) / 2;
        return m;
    }
    void segRect(const MenuL& m, int r, int i, int& x, int& y, int& w, int& h) {
        int pl = m.perLine[r];
        int iw = m.w - 24;
        w = (iw - (pl - 1) * 4) / pl;
        h = 26;
        x = m.x + 12 + (i % pl) * (w + 4);
        y = m.y + m.rowY[r] + 16 + (i / pl) * 30;
    }
    void drawMenu(Gfx& g) {
        MenuL m = menuL();
        ui::glass(g, m.x, m.y, m.w, m.h, 16, 225);
        int cx = m.x + m.w / 2;
        if (m.showTitle) g.text(cx, m.y + m.titleY, title(), F_TITLE, col::TEXT, AL_CENTER);
        int iy = m.y + m.introY;
        for (auto& l : introLines) { g.text(cx, iy, l, F_SMALL, col::MUTE, AL_CENTER); iy += 14; }
        for (int r = 0; r < optRows(); r++) {
            bool en = optEnabled(r);
            g.text(m.x + 14, m.y + m.rowY[r], optLabel(r), F_SMALL, en ? col::MUTE : col::DIM);
            for (int i = 0; i < optCount(r); i++) {
                int x, y, w, h;
                segRect(m, r, i, x, y, w, h);
                if (!g.visible(x, y, w, h)) continue;
                bool sel = optRef(r) == i;
                if (sel && en) g.gradRoundRect(x, y, w, h, 9, rgb(98, 156, 255), rgb(60, 104, 230));
                else g.fillRoundRect(x, y, w, h, 9, sel ? col::CARD2 : SEG_BG);
                g.textFit(x + w / 2, y + 6, optItem(r, i), w - 6, F_BODYB,
                          !en ? col::DIM : (sel ? col::WHITE : col::MUTE), AL_CENTER);
            }
        }
        int by = m.y + m.btnY;
        if (g.visible(m.x + 12, by, m.w - 24, 38)) {
            g.gradRoundRect(m.x + 12, by, m.w - 24, 38, 12, rgb(70, 214, 130), rgb(30, 160, 96));
            g.fillTriangle(cx - 40, by + 12, cx - 40, by + 26, cx - 29, by + 19, col::WHITE);
            g.text(cx + 8, by + 10, "Spielen", F_MED, col::WHITE, AL_CENTER);
        }
        if (hasBest() && best > 0) {
            char b[24];
            snprintf(b, sizeof b, "Rekord: %d", best);
            g.text(cx, m.y + m.bestY, b, F_SMALL, col::MUTE, AL_CENTER);
        }
    }
    void touchMenu(const TouchEv& e) {
        MenuL m = menuL();
        for (int r = 0; r < optRows(); r++) {
            if (!optEnabled(r)) continue;
            for (int i = 0; i < optCount(r); i++) {
                int x, y, w, h;
                segRect(m, r, i, x, y, w, h);
                if (hit(e, x, y - 2, w, h + 4)) { optRef(r) = i; apps::beep(1200, 10); core::invalidate(); return; }
            }
        }
        if (hit(e, m.x + 12, m.y + m.btnY - 2, m.w - 24, 42)) start();
    }

    // ── Pause
    void pauseL(int& x, int& y, int& w, int& h) {
        w = 210; h = 12 + 28 + 3 * 42 + 6;
        x = (SCR_W - w) / 2;
        y = ui::HEADER_H + (SCR_H - ui::HEADER_H - h) / 2;
    }
    void drawPause(Gfx& g) {
        int x, y, w, h;
        pauseL(x, y, w, h);
        ui::glass(g, x, y, w, h, 16, 225);
        g.text(SCR_W / 2, y + 12, "Pause", F_TITLE, col::TEXT, AL_CENTER);
        const char* L[3] = {"Weiter", "Neu starten", "Schwierigkeit"};
        for (int i = 0; i < 3; i++) {
            int by = y + 44 + i * 42;
            if (i == 0) {
                if (g.visible(x + 14, by, w - 28, 36))
                    g.gradRoundRect(x + 14, by, w - 28, 36, 11, rgb(98, 156, 255), rgb(60, 104, 230));
                g.text(SCR_W / 2, by + 10, L[i], F_MED, col::WHITE, AL_CENTER);
            } else {
                ui::button(g, x + 14, by, w - 28, 36, L[i], col::CARD2, col::TEXT, F_BODYB);
            }
        }
    }
    void touchPause(const TouchEv& e) {
        int x, y, w, h;
        pauseL(x, y, w, h);
        for (int i = 0; i < 3; i++) {
            if (!hit(e, x + 14, y + 42 + i * 42, w - 28, 40)) continue;
            if (i == 0) { state = PLAY; hudUntil = core::now + 900; }
            else if (i == 1) start();
            else { score = 0; newGame(); state = MENU; }
            core::invalidate();
            return;
        }
    }

    // ── Spiel vorbei
    void overL(int& x, int& y, int& w, int& h, int& btnY) {
        w = SCR_W - 24 < 260 ? SCR_W - 24 : 260;
        h = 14 + 30 + (overSub.empty() ? 0 : 36) + (newBest ? 20 : 0);
        btnY = h;
        h += 38 + 14;
        x = (SCR_W - w) / 2;
        y = ui::HEADER_H + (SCR_H - ui::HEADER_H - h) / 2;
    }
    void drawOver(Gfx& g) {
        int x, y, w, h, by;
        overL(x, y, w, h, by);
        ui::glass(g, x, y, w, h, 16, 225);
        int cy = y + 14;
        g.textFit(SCR_W / 2, cy, overTitle.c_str(), w - 20, F_TITLE, col::TEXT, AL_CENTER);
        cy += 30;
        if (!overSub.empty()) {
            auto ls = wrapLines(overSub.c_str(), w - 24, F_BODY, 2);
            for (auto& l : ls) { g.text(SCR_W / 2, cy, l, F_BODY, col::MUTE, AL_CENTER); cy += 16; }
            cy = y + 14 + 30 + 36;
        }
        if (newBest) g.text(SCR_W / 2, cy, "Neuer Rekord!", F_BODYB, col::GOOD, AL_CENTER);
        int bw = (w - 34) / 2;
        int byy = y + by;
        if (g.visible(x + 12, byy, bw, 38))
            g.gradRoundRect(x + 12, byy, bw, 38, 12, rgb(98, 156, 255), rgb(60, 104, 230));
        g.text(x + 12 + bw / 2, byy + 11, "Nochmal", F_BODYB, col::WHITE, AL_CENTER);
        ui::button(g, x + 22 + bw, byy, bw, 38, "Menü", col::CARD2, col::TEXT, F_BODYB);
    }
    void touchOver(const TouchEv& e) {
        int x, y, w, h, by;
        overL(x, y, w, h, by);
        int bw = (w - 34) / 2;
        if (hit(e, x + 8, y + by - 4, bw + 8, 46)) start();
        else if (hit(e, x + 18 + bw, y + by - 4, bw + 8, 46)) { score = 0; newGame(); state = MENU; core::invalidate(); }
    }
};

// Wert mit Beschriftung in einer dunklen Glas-Pille (Seitenleisten der Spiele)
inline void statBox(Gfx& g, int x, int y, int w, const char* label, const char* value) {
    if (!g.visible(x, y, w, 44)) return;
    g.fillRoundRectA(x, y, w, 44, 10, rgb(0, 0, 0), 110);
    g.text(x + w / 2, y + 5, label, F_SMALL, col::MUTE, AL_CENTER);
    g.text(x + w / 2, y + 19, value, F_MED, col::WHITE, AL_CENTER);
}

}  // namespace game
