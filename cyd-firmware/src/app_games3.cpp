// 2048 (Zahlen schieben), Sudoku und Wuerfel & Zufall
#include "game_common.h"
#include <math.h>
#include <string.h>

using namespace game;

namespace {

// ───────────────────────────────── 2048
class Merge : public GameBase {
    static const int MAXN = 5;
    uint8_t v[MAXN * MAXN];   // Exponent: 0 leer, 1 = 2, 2 = 4 ...
    uint8_t pop[MAXN * MAXN]; // Aufploppen neuer/verschmolzener Steine
    int N = 4;
    bool won = false, swiped = false;
    struct Sprite { uint8_t from, to, val; };
    Sprite spr[MAXN * MAXN];
    int nSpr = 0, animT = 0;
    static const int ANIM = 5;

    int S() const { return (SCR_W < SCR_H ? SCR_W : SCR_H) - 24; }
    int BX() const { return (SCR_W - S()) / 2; }
    int BY() const { return isPortrait() ? (SCR_H - S()) / 2 + 12 : 12; }
    int GAP() const { return N == 5 ? 5 : 6; }
    int CELL() const { return (S() - (N + 1) * GAP()) / N; }
    void cellXY(int i, float& x, float& y) const {
        x = BX() + GAP() + (i % N) * (CELL() + GAP());
        y = BY() + GAP() + (i / N) * (CELL() + GAP());
    }
    int idx(int d, int line, int k) const {
        switch (d) {
            case 0: return line * N + (N - 1 - k);  // rechts
            case 2: return line * N + k;            // links
            case 1: return (N - 1 - k) * N + line;  // unten
            default: return k * N + line;           // oben
        }
    }
    void addRandom() {
        int fr[MAXN * MAXN], n = 0;
        for (int i = 0; i < N * N; i++) if (!v[i]) fr[n++] = i;
        if (!n) return;
        int i = fr[rnd(n)];
        int p4 = diff == 2 ? 35 : 10;
        v[i] = rnd(100) < p4 ? 2 : 1;
        pop[i] = 6;
    }
    bool canMove() const {
        for (int i = 0; i < N * N; i++) {
            if (!v[i]) return true;
            if (i % N < N - 1 && v[i] == v[i + 1]) return true;
            if (i / N < N - 1 && v[i] == v[i + N]) return true;
        }
        return false;
    }
    void doMove(int d) {
        uint8_t nv[MAXN * MAXN];
        memset(nv, 0, sizeof nv);
        nSpr = 0;
        bool merged[MAXN * MAXN] = {false};
        for (int line = 0; line < N; line++) {
            int out = 0;
            bool canMerge = false;
            for (int k = 0; k < N; k++) {
                int i = idx(d, line, k);
                if (!v[i]) continue;
                if (canMerge && nv[idx(d, line, out - 1)] == v[i]) {
                    int t = idx(d, line, out - 1);
                    nv[t]++;
                    merged[t] = true;
                    score += 1 << nv[t];
                    spr[nSpr++] = {(uint8_t)i, (uint8_t)t, v[i]};
                    canMerge = false;
                } else {
                    int t = idx(d, line, out);
                    nv[t] = v[i];
                    spr[nSpr++] = {(uint8_t)i, (uint8_t)t, v[i]};
                    out++;
                    canMerge = true;
                }
            }
        }
        if (memcmp(nv, v, N * N) == 0) { nSpr = 0; return; }
        memcpy(v, nv, sizeof nv);
        memset(pop, 0, sizeof pop);
        for (int i = 0; i < N * N; i++) if (merged[i]) pop[i] = 6;
        animT = ANIM;
        addRandom();
        apps::beep(1000, 8);
        for (int i = 0; i < N * N; i++)
            if (v[i] >= 11 && !won) { won = true; core::toast("2048 geschafft! Weiter geht's."); apps::beep(2200, 200); }
        if (!canMove()) {
            int mx = 0;
            for (int i = 0; i < N * N; i++) mx = v[i] > mx ? v[i] : mx;
            char b[40];
            snprintf(b, sizeof b, "%d Punkte · größter Stein %d", score, 1 << mx);
            gameOver("Keine Züge mehr", b);
        }
    }
    static uint16_t tileCol(int e) {
        static const uint16_t C[12] = {
            rgb(70, 80, 110), rgb(236, 240, 250), rgb(200, 220, 255), rgb(120, 200, 255), rgb(80, 150, 255),
            rgb(120, 110, 255), rgb(180, 100, 255), rgb(255, 110, 200), rgb(255, 120, 120), rgb(255, 160, 70),
            rgb(255, 200, 60), rgb(80, 230, 140)};
        return C[e < 12 ? e : 11];
    }
    void tile(Gfx& g, float x, float y, int e, float sc) {
        int c = CELL();
        int s = (int)(c * sc);
        int tx = (int)(x + (c - s) / 2.f), ty = (int)(y + (c - s) / 2.f);
        if (!g.visible(tx, ty, s, s)) return;
        uint16_t bg = tileCol(e);
        g.gradRoundRect(tx, ty, s, s, 8, lerp565(bg, col::WHITE, 1, 5), bg);
        char b[8];
        snprintf(b, sizeof b, "%d", 1 << e);
        int len = (int)strlen(b);
        const Font& f = len <= 2 ? (c > 40 ? F_TITLE : F_MED) : (len == 3 ? F_MED : F_BODYB);
        uint16_t fg = e <= 2 ? rgb(40, 50, 80) : col::WHITE;
        g.text(tx + s / 2, ty + (s - f.lineH) / 2, b, f, fg, AL_CENTER);
    }

protected:
    const char* title() override { return "2048"; }
    const char* key() override { return "zz"; }
    const char* intro() override { return "Wische, um gleiche Zahlen zu verschmelzen. Leicht: großes 5×5-Feld."; }
    void newGame() override {
        N = diff == 0 ? 5 : 4;
        memset(v, 0, sizeof v);
        memset(pop, 0, sizeof pop);
        won = false; nSpr = 0; animT = 0;
        addRandom();
        addRandom();
    }
    bool playAnimated() override {
        if (animT > 0) return true;
        for (int i = 0; i < N * N; i++) if (pop[i]) return true;
        return false;
    }
    void playTick() override {
        if (animT > 0) animT--;
        else for (int i = 0; i < N * N; i++) if (pop[i]) pop[i]--;
    }
    void drawGame(Gfx& g) override {
        int s = S(), bx = BX(), by = BY();
        ui::glass(g, bx, by, s, s, 14, 200);
        for (int i = 0; i < N * N; i++) {
            float x, y;
            cellXY(i, x, y);
            g.fillRoundRectA((int)x, (int)y, CELL(), CELL(), 8, rgb(255, 255, 255), 22);
        }
        if (animT > 0) {
            float t = 1.f - (float)animT / ANIM;
            for (int k = 0; k < nSpr; k++) {
                float x0, y0, x1, y1;
                cellXY(spr[k].from, x0, y0);
                cellXY(spr[k].to, x1, y1);
                tile(g, x0 + (x1 - x0) * t, y0 + (y1 - y0) * t, spr[k].val, 1);
            }
            return;
        }
        for (int i = 0; i < N * N; i++) {
            if (!v[i]) continue;
            float x, y;
            cellXY(i, x, y);
            float sc = 1;
            if (pop[i]) sc = 1 + 0.12f * sinf((6 - pop[i]) * 0.52f);
            tile(g, x, y, v[i], sc);
        }
    }
    void touchGame(const TouchEv& e) override {
        if (e.type == TouchEv::DOWN) swiped = false;
        if ((e.type == TouchEv::MOVE || e.type == TouchEv::UP) && !swiped && animT == 0) {
            int d = swipeDir(e, 22);
            if (d >= 0) { swiped = true; doMove(d); core::invalidate(); }
        }
    }

public:
    const char* name() override { return "2048"; }
    bool portraitOK() override { return true; }
    int bgDim() override { return 2; }
};
Merge mergeInst;

// ───────────────────────────────── Sudoku
class Sudoku : public GameBase {
    uint8_t sol[81], cur[81];
    bool given[81];
    int sel = -1;
    uint32_t elapsed = 0, lastT = 0;

    bool okPlace(const uint8_t* b, int i, int d) const {
        int r = i / 9, c = i % 9;
        for (int k = 0; k < 9; k++) {
            if (b[r * 9 + k] == d || b[k * 9 + c] == d) return false;
        }
        int br = r / 3 * 3, bc = c / 3 * 3;
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 3; x++)
                if (b[(br + y) * 9 + bc + x] == d) return false;
        return true;
    }
    // Iterativ (kein tiefer Rekursions-Stack - die Loop-Task auf dem ESP32 hat nur wenig Stack)
    void fill() {
        static uint8_t cand[81][9];
        static uint8_t idx[81];
        memset(sol, 0, sizeof sol);
        for (int i = 0; i < 81; i++) {
            for (int k = 0; k < 9; k++) cand[i][k] = (uint8_t)(k + 1);
            for (int k = 8; k > 0; k--) { int j = rnd(k + 1); uint8_t t = cand[i][k]; cand[i][k] = cand[i][j]; cand[i][j] = t; }
            idx[i] = 0;
        }
        int i = 0;
        while (i >= 0 && i < 81) {
            sol[i] = 0;
            bool placed = false;
            while (idx[i] < 9) {
                int d = cand[i][idx[i]++];
                if (okPlace(sol, i, d)) { sol[i] = (uint8_t)d; placed = true; break; }
            }
            if (placed) i++;
            else { idx[i] = 0; i--; }
        }
    }
    // Anzahl Loesungen (bis max) - fuer eindeutige Raetsel; iterative Tiefensuche mit MRV
    int solveCount(uint8_t* b, int max) const {
        static int16_t cell[81];
        static uint8_t next[81];
        int sp = 0, total = 0;
        bool descend = true;
        while (true) {
            if (descend) {
                int best = -1, bestN = 10;
                bool dead = false;
                for (int i = 0; i < 81; i++) {
                    if (b[i]) continue;
                    int n = 0;
                    for (int d = 1; d <= 9; d++) if (okPlace(b, i, d)) n++;
                    if (n == 0) { dead = true; break; }
                    if (n < bestN) { bestN = n; best = i; if (n == 1) break; }
                }
                if (!dead && best < 0) {
                    if (++total >= max) break;
                } else if (!dead) {
                    cell[sp] = (int16_t)best;
                    next[sp] = 1;
                    sp++;
                }
            }
            // naechste Ziffer auf oberster Ebene versuchen
            if (sp == 0) break;
            int c = cell[sp - 1];
            b[c] = 0;
            int d = next[sp - 1];
            while (d <= 9 && !okPlace(b, c, d)) d++;
            if (d > 9) { sp--; descend = false; continue; }
            b[c] = (uint8_t)d;
            next[sp - 1] = (uint8_t)(d + 1);
            descend = true;
        }
        for (int k = 0; k < sp; k++) b[cell[k]] = 0;
        return total;
    }
    bool conflict(int i) const {
        int d = cur[i];
        if (!d) return false;
        int r = i / 9, c = i % 9;
        for (int k = 0; k < 9; k++) {
            if (k != c && cur[r * 9 + k] == d) return true;
            if (k != r && cur[k * 9 + c] == d) return true;
        }
        int br = r / 3 * 3, bc = c / 3 * 3;
        for (int y = 0; y < 3; y++)
            for (int x = 0; x < 3; x++) {
                int j = (br + y) * 9 + bc + x;
                if (j != i && cur[j] == d) return true;
            }
        return false;
    }
    bool wrong(int i) const {
        if (!cur[i] || given[i]) return false;
        if (diff == 0) return cur[i] != sol[i];  // Leicht: Fehler sofort zeigen
        return conflict(i);
    }
    void checkDone() {
        for (int i = 0; i < 81; i++) if (!cur[i] || conflict(i)) return;
        char b[32];
        snprintf(b, sizeof b, "Zeit: %u:%02u", (unsigned)(elapsed / 60000), (unsigned)(elapsed / 1000 % 60));
        apps::beep(2000, 250);
        gameOver("Gelöst!", b);
    }
    int count(int d) const {
        int n = 0;
        for (int i = 0; i < 81; i++) if (cur[i] == d) n++;
        return n;
    }

    // Aufteilung
    int CS() const { return 25; }
    int GX() const { return isPortrait() ? 7 : 6; }
    int GY() const { return isPortrait() ? 6 : 8; }
    // k: 0..8 Ziffern, 9 Loeschen, 10 Pause
    void padRect(int k, int& x, int& y, int& w, int& h) const {
        if (isPortrait()) {
            w = 34; h = 36;
            int col, row;
            if (k < 6) { row = 0; col = k; }
            else if (k < 9) { row = 1; col = k - 6; }
            else if (k == 9) { row = 1; col = 3; w = 72; }
            else { row = 1; col = 5; }
            x = 6 + col * 38; y = 240 + row * 40;
        } else {
            w = 24; h = 52;
            int col, row;
            if (k < 9) { row = k / 3; col = k % 3; }
            else if (k == 9) { row = 3; col = 0; w = 51; }
            else { row = 3; col = 2; }
            x = 238 + col * 27; y = 8 + row * 58;
        }
    }

protected:
    const char* title() override { return "Sudoku"; }
    const char* key() override { return "su"; }
    const char* intro() override { return "Jede Ziffer einmal pro Zeile, Spalte und Block. Leicht zeigt Fehler sofort."; }
    bool hasBest() override { return false; }
    bool showScore() override { return false; }
    bool floatPause() override { return false; }
    bool playAnimated() override { return false; }
    void newGame() override {
        fill();
        memcpy(cur, sol, sizeof sol);
        const int giv[3] = {42, 33, 27};
        int ord[81];
        for (int i = 0; i < 81; i++) ord[i] = i;
        for (int i = 80; i > 0; i--) { int j = rnd(i + 1); int t = ord[i]; ord[i] = ord[j]; ord[j] = t; }
        // Felder leeren, solange das Raetsel eindeutig loesbar bleibt
        int left = 81;
        for (int k = 0; k < 81 && left > giv[diff]; k++) {
            uint8_t keep = cur[ord[k]];
            cur[ord[k]] = 0;
            uint8_t tmp[81];
            memcpy(tmp, cur, sizeof tmp);
            if (solveCount(tmp, 2) != 1) cur[ord[k]] = keep;
            else left--;
        }
        for (int i = 0; i < 81; i++) given[i] = cur[i] != 0;
        sel = -1;
        elapsed = 0;
        lastT = core::now;
    }
    void playTick() override {
        uint32_t d = core::now - lastT;
        lastT = core::now;
        if (d < 200) elapsed += d;
    }
    void drawGame(Gfx& g) override {
        int cs = CS(), gx = GX(), gy = GY(), S = cs * 9;
        g.fillRoundRectA(gx - 3, gy - 3, S + 6, S + 6, 8, rgb(10, 14, 30), 225);
        int sr = sel >= 0 ? sel / 9 : -1, sc = sel >= 0 ? sel % 9 : -1;
        int sd = sel >= 0 ? cur[sel] : 0;
        for (int i = 0; i < 81; i++) {
            int r = i / 9, c = i % 9;
            int x = gx + c * cs, y = gy + r * cs;
            if (!g.visible(x, y, cs, cs)) continue;
            bool rel = sel >= 0 && (r == sr || c == sc || (r / 3 == sr / 3 && c / 3 == sc / 3));
            if (i == sel) g.fillRect(x, y, cs, cs, rgb(60, 100, 200));
            else if (sd && cur[i] == sd) g.fillRect(x, y, cs, cs, rgb(40, 62, 120));
            else if (rel) g.fillRect(x, y, cs, cs, rgb(26, 34, 62));
            if (cur[i]) {
                char b[2] = {(char)('0' + cur[i]), 0};
                uint16_t fc = given[i] ? col::TEXT : (wrong(i) ? col::BAD : rgb(130, 180, 255));
                g.text(x + cs / 2, y + (cs - F_MED.lineH) / 2 + 1, b, given[i] ? F_MED : F_MED, fc, AL_CENTER);
            }
        }
        for (int k = 0; k <= 9; k++) {
            bool thick = k % 3 == 0;
            uint16_t lc = thick ? rgb(150, 160, 200) : rgb(52, 62, 96);
            int t = thick ? 2 : 1;
            int o = thick ? (k == 9 ? -1 : 0) : 0;
            g.fillRect(gx + k * cs + o, gy, t, S + (k == 9 ? 1 : 0), lc);
            g.fillRect(gx, gy + k * cs + o, S + 1, t, lc);
        }
        // Ziffernblock
        for (int k = 0; k < 11; k++) {
            int x, y, w, h;
            padRect(k, x, y, w, h);
            if (!g.visible(x, y, w, h)) continue;
            if (k < 9) {
                bool full = count(k + 1) >= 9;
                ui::glass(g, x, y, w, h, 8, 200);
                char b[2] = {(char)('1' + k), 0};
                g.text(x + w / 2, y + (h - F_TITLE.lineH) / 2, b, F_TITLE, full ? col::DIM : col::TEXT, AL_CENTER);
            } else if (k == 9) {
                ui::glass(g, x, y, w, h, 8, 200);
                float cx = x + w / 2.f, cy = y + h / 2.f;
                float pp[10] = {cx - 12, cy, cx - 5, cy - 7, cx + 11, cy - 7, cx + 11, cy + 7, cx - 5, cy + 7};
                g.fillPoly(pp, 5, col::MUTE);
                g.line(cx - 1, cy - 3, cx + 5, cy + 3, 1.8f, col::BG);
                g.line(cx + 5, cy - 3, cx - 1, cy + 3, 1.8f, col::BG);
            } else {
                ui::glass(g, x, y, w, h, 8, 200);
                float cx = x + w / 2.f, cy = y + h / 2.f;
                g.fillRoundRect((int)cx - 6, (int)cy - 7, 4, 14, 1, col::MUTE);
                g.fillRoundRect((int)cx + 2, (int)cy - 7, 4, 14, 1, col::MUTE);
            }
        }
    }
    void touchGame(const TouchEv& e) override {
        if (e.type != TouchEv::TAP) return;
        int cs = CS(), gx = GX(), gy = GY();
        if (e.x >= gx && e.x < gx + 9 * cs && e.y >= gy && e.y < gy + 9 * cs) {
            int i = (e.y - gy) / cs * 9 + (e.x - gx) / cs;
            sel = sel == i ? -1 : i;
            core::invalidate();
            return;
        }
        for (int k = 0; k < 11; k++) {
            int x, y, w, h;
            padRect(k, x, y, w, h);
            if (!hit(e, x - 1, y - 2, w + 2, h + 4)) continue;
            if (k == 10) { pause(); return; }
            if (sel < 0 || given[sel]) { apps::beep(300, 30); return; }
            cur[sel] = k == 9 ? 0 : (uint8_t)(k + 1);
            apps::beep(1300, 10);
            core::invalidate();
            if (k < 9) checkDone();
            return;
        }
    }

public:
    const char* name() override { return "Sudoku"; }
    bool portraitOK() override { return true; }
    int bgDim() override { return 2; }
};
Sudoku sudokuInst;

// ───────────────────────────────── Wuerfel & Zufall
class Dice : public App {
    int tab = 0;
    int n = 2;
    int face[5] = {3, 5, 1, 6, 2};
    uint32_t rollUntil = 0, rollStart = 0;
    int coin = 0;  // 0 Kopf, 1 Zahl
    int rangeIdx = 1, number = 7;
    const int RANGES[4] = {6, 10, 100, 1000};

    bool rolling() const { return core::now < rollUntil; }
    void roll() {
        rollStart = core::now;
        rollUntil = core::now + (tab == 1 ? 1100 : 750);
        apps::beep(800, 20);
    }
    int diceS() const { return isPortrait() ? 62 : 56; }
    void diceXY(int i, int& x, int& y) const {
        int s = diceS(), gap = 10;
        int perRow = isPortrait() ? (n > 3 ? 3 : n) : n;
        int row = i / perRow, idx = i % perRow;
        int inRow = row == 0 ? (n < perRow ? n : perRow) : n - perRow;
        int rows = (n + perRow - 1) / perRow;
        int areaY = 80, areaH = SCR_H - 80 - 96;
        int totalH = rows * s + (rows - 1) * gap;
        x = (SCR_W - (inRow * s + (inRow - 1) * gap)) / 2 + idx * (s + gap);
        y = areaY + (areaH - totalH) / 2 + row * (s + gap);
    }
    void drawDie(Gfx& g, int x, int y, int s, int v, float wob) {
        int ox = (int)(sinf(wob) * 3), oy = (int)(cosf(wob * 1.3f) * 3);
        x += ox; y += oy;
        g.fillRoundRectA(x + 2, y + 4, s, s, 12, rgb(0, 0, 0), 110);
        g.gradRoundRect(x, y, s, s, 12, rgb(255, 255, 255), rgb(210, 216, 230));
        float p = s / 4.f, r = s / 11.f;
        float cx = x + s / 2.f, cy = y + s / 2.f;
        uint16_t pc = rgb(30, 36, 60);
        auto pip = [&](float dx, float dy) { g.fillCircle(cx + dx * p, cy + dy * p, r, pc); };
        if (v % 2 == 1) pip(0, 0);
        if (v >= 2) { pip(-1, -1); pip(1, 1); }
        if (v >= 4) { pip(1, -1); pip(-1, 1); }
        if (v == 6) { pip(-1, 0); pip(1, 0); }
    }
    void tabRect(int i, int& x, int& y, int& w, int& h) const {
        w = 76; h = 26;
        x = (SCR_W - 3 * w - 8) / 2 + i * (w + 4);
        y = 44;
    }
    void bottomBtns(int& y, int& mx, int& px) const {
        y = SCR_H - 50; mx = SCR_W / 2 - 100; px = SCR_W / 2 + 56;
    }

public:
    const char* name() override { return "Würfel"; }
    bool portraitOK() override { return true; }
    void enter() override { n = plat::getInt("dicen", 2); if (n < 1 || n > 5) n = 2; }
    bool wasRolling = false;
    bool animated() override { return rolling() || wasRolling; }
    void tick() override {
        if (!rolling()) { if (wasRolling) { wasRolling = false; core::invalidate(); } return; }
        wasRolling = true;
        if (core::frameCount % 3 == 0) {
            for (int i = 0; i < 5; i++) face[i] = 1 + rnd(6);
            number = 1 + rnd(RANGES[rangeIdx]);
        }
        if (core::now + 45 >= rollUntil) {
            coin = rnd(2);
            apps::beep(1500, 40);
        }
    }
    void draw(Gfx& g) override {
        ui::header(g, isPortrait() ? "Zufall" : "Würfel & Zufall");
        const char* T[3] = {"Würfel", "Münze", "Zahl"};
        for (int i = 0; i < 3; i++) {
            int x, y, w, h;
            tabRect(i, x, y, w, h);
            ui::pill(g, x, y, w, h, T[i], tab == i);
        }
        int by, mx, px;
        bottomBtns(by, mx, px);
        char b[32];
        if (tab == 0) {
            int s = diceS();
            float wob = rolling() ? core::now / 40.f : 0;
            for (int i = 0; i < n; i++) {
                int x, y;
                diceXY(i, x, y);
                drawDie(g, x, y, s, face[i], rolling() ? wob + i * 1.7f : 0);
            }
            int sum = 0;
            for (int i = 0; i < n; i++) sum += face[i];
            if (!rolling() && n > 1) {
                snprintf(b, sizeof b, "Summe %d", sum);
                ui::shadowText(g, SCR_W / 2, by - 30, b, F_MED, col::TEXT, AL_CENTER);
            } else if (!rolling()) {
                ui::shadowText(g, SCR_W / 2, by - 28, "Tippen zum Würfeln", F_BODY, col::MUTE, AL_CENTER);
            }
            ui::button(g, mx, by, 44, 40, "−", col::CARD2, col::TEXT, F_TITLE);
            ui::button(g, px, by, 44, 40, "+", col::CARD2, col::TEXT, F_TITLE);
            snprintf(b, sizeof b, n == 1 ? "%d Würfel" : "%d Würfel", n);
            ui::shadowText(g, SCR_W / 2, by + 11, b, F_BODYB, col::TEXT, AL_CENTER);
        } else if (tab == 1) {
            float cx = SCR_W / 2.f, cy = (SCR_H - 40) / 2.f + 28;
            float R = isPortrait() ? 70 : 58;
            float sc = 1, lift = 0;
            bool showFace = true;
            int shown = coin;
            if (rolling()) {
                float t = (core::now - rollStart) / 1100.f;
                float ang = t * 9 * 3.14159f;
                sc = fabsf(cosf(ang));
                if (sc < 0.08f) sc = 0.08f;
                shown = ((int)(ang / 3.14159f + 0.5f)) % 2;
                lift = sinf(t * 3.14159f) * 30;
                showFace = sc > 0.35f;
            }
            float pts[56];
            for (int k = 0; k < 28; k++) {
                float a = k * 6.28318f / 28;
                pts[k * 2] = cx + cosf(a) * R;
                pts[k * 2 + 1] = cy - lift + sinf(a) * R * sc;
            }
            g.fillCircleA(cx, cy + R * 0.9f + 8, R * 0.6f * (1 - lift / 60), rgb(0, 0, 0), 70);
            g.fillPoly(pts, 28, rgb(200, 150, 40));
            for (int k = 0; k < 28; k++) {
                float a = k * 6.28318f / 28;
                pts[k * 2] = cx + cosf(a) * (R - 6);
                pts[k * 2 + 1] = cy - lift + sinf(a) * (R - 6) * sc;
            }
            g.fillPoly(pts, 28, rgb(250, 206, 90));
            if (showFace) {
                int ty = (int)(cy - lift);
                if (shown == 0) {
                    g.text((int)cx, ty - 12, "KOPF", F_MED, rgb(140, 96, 20), AL_CENTER);
                } else {
                    g.text((int)cx, ty - 16, "1", F_LARGE, rgb(140, 96, 20), AL_CENTER);
                }
            }
            if (!rolling()) {
                ui::shadowText(g, SCR_W / 2, by - 4, coin == 0 ? "Kopf" : "Zahl", F_TITLE, col::TEXT, AL_CENTER);
                ui::shadowText(g, SCR_W / 2, by + 22, "Tippen zum Werfen", F_SMALL, col::MUTE, AL_CENTER);
            }
        } else {
            snprintf(b, sizeof b, "%d", number);
            int cy = (SCR_H - 40) / 2 + 4;
            ui::glass(g, SCR_W / 2 - 90, cy - 30, 180, 90, 18, 200);
            g.text(SCR_W / 2, cy - 18, b, F_HUGE, rolling() ? col::MUTE : col::WHITE, AL_CENTER);
            ui::shadowText(g, SCR_W / 2, by - 26, "Bereich ab 1 bis", F_SMALL, col::MUTE, AL_CENTER);
            for (int i = 0; i < 4; i++) {
                snprintf(b, sizeof b, "%d", RANGES[i]);
                int w = 52, x = (SCR_W - 4 * w - 12) / 2 + i * (w + 4);
                ui::pill(g, x, by, w, 30, b, rangeIdx == i);
            }
        }
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type != TouchEv::TAP) return;
        for (int i = 0; i < 3; i++) {
            int x, y, w, h;
            tabRect(i, x, y, w, h);
            if (hit(e, x, y - 4, w, h + 8)) { tab = i; rollUntil = 0; core::invalidate(); return; }
        }
        if (rolling()) return;
        int by, mx, px;
        bottomBtns(by, mx, px);
        if (tab == 0 && e.y >= by - 4) {
            if (e.x < mx + 54 && n > 1) n--;
            else if (e.x > px - 10 && n < 5) n++;
            plat::putInt("dicen", n);
            core::invalidate();
            return;
        }
        if (tab == 2 && e.y >= by - 4) {
            for (int i = 0; i < 4; i++) {
                int w = 52, x = (SCR_W - 4 * w - 12) / 2 + i * (w + 4);
                if (hit(e, x, by - 4, w, 38)) { rangeIdx = i; core::invalidate(); return; }
            }
            return;
        }
        if (e.y > 76) roll();
        core::invalidate();
    }
};
Dice diceInst;
}  // namespace

App* apps::game2048() { return &mergeInst; }
App* apps::sudoku() { return &sudokuInst; }
App* apps::dice() { return &diceInst; }
