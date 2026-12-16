// Labyrinth (Verfolgungsjagd), Blocksturz (fallende Bloecke), Himmelsflug
#include "game_common.h"
#include <math.h>
#include <string.h>

using namespace game;

namespace {

// ───────────────────────────────── Labyrinth
const char* MAZE[16] = {
    "##########################",
    "#o......................o#",
    "#.##.###.###..###.###.##.#",
    "#........................#",
    "#.##.#.############.#.##.#",
    "#....#..............#....#",
    "####.###.##.##.##.###.####",
    "    .#.....E  E.....#.    ",
    "####.#.###.####.###.#.####",
    "#........................#",
    "#.##.####.#.##.#.####.##.#",
    "#o.#......#.PP.#......#.o#",
    "#..#.#.##.#.##.#.##.#.#..#",
    "#.##.#.##.#.##.#.##.#.##.#",
    "#........................#",
    "##########################",
};

class Maze : public GameBase {
    static const int T = 12, W = 26, H = 16, X0 = 4, Y0 = 24;
    char grid[H][W + 1];
    struct Actor {
        float x, y;  // Pixel (Mitte), relativ zum Feld
        int dir, want;
        float speed;
        int homeX, homeY;
        uint32_t releaseAt;
        bool eaten;
    };
    Actor pl, en[3];
    int dotsLeft = 0, lives = 3, level = 1;
    int mode = 1;  // 1 laeuft, 3 Treffer-Pause, 4 Level geschafft
    int nEn() const { return diff == 0 ? 2 : 3; }
    uint32_t frightUntil = 0, pauseUntil = 0, startT = 0;
    int eatChain = 0;
    bool swiped = false;

    bool open(int tx, int ty) const {
        if (ty < 0 || ty >= H) return false;
        tx = (tx + W) % W;
        return grid[ty][tx] != '#';
    }
    static int tileOf(float p) { return (int)floorf(p / T); }

    void resetActors() {
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
                if (MAZE[y][x] == 'P' && (x == 0 || MAZE[y][x - 1] != 'P')) { pl.homeX = x; pl.homeY = y; }
        pl.x = pl.homeX * T + T; pl.y = pl.homeY * T + T / 2.f;  // zwischen den beiden P
        pl.x = pl.homeX * T + T / 2.f;
        pl.dir = pl.want = 2;
        pl.speed = 1.45f + level * 0.08f;
        const float es[3] = {1.0f, 1.2f, 1.42f};
        int ex[3] = {11, 14, 12}, ey[3] = {7, 7, 9};
        for (int i = 0; i < 3; i++) {
            en[i].x = ex[i] * T + T / 2.f; en[i].y = ey[i] * T + T / 2.f;
            en[i].homeX = ex[i]; en[i].homeY = ey[i];
            en[i].dir = i == 1 ? 0 : 2;
            en[i].speed = es[diff] + level * 0.08f;
            en[i].releaseAt = core::now + 1500 + i * 2500;
            en[i].eaten = false;
        }
        frightUntil = 0;
    }
    void newLevel() {
        dotsLeft = 0;
        for (int y = 0; y < H; y++) {
            strcpy(grid[y], MAZE[y]);
            for (int x = 0; x < W; x++) {
                char c = grid[y][x];
                if (c == 'P' || c == 'E') grid[y][x] = ' ';
                if (c == '.' || c == 'o') dotsLeft++;
            }
        }
        resetActors();
    }
    void newGame() override { const int lv[3] = {4, 3, 2}; score = 0; lives = lv[diff]; level = 1; mode = 1; startT = core::now; newLevel(); }

    bool atCenter(const Actor& a) const {
        float cx = tileOf(a.x) * T + T / 2.f, cy = tileOf(a.y) * T + T / 2.f;
        return fabsf(a.x - cx) < a.speed * 0.51f + 0.01f && fabsf(a.y - cy) < a.speed * 0.51f + 0.01f;
    }
    void snap(Actor& a) {
        a.x = tileOf(a.x) * T + T / 2.f;
        a.y = tileOf(a.y) * T + T / 2.f;
    }
    void advance(Actor& a, float sp) {
        a.x += DX[a.dir] * sp;
        a.y += DY[a.dir] * sp;
        if (a.x < -T / 2.f) a.x += W * T;
        if (a.x >= W * T - T / 2.f + T) a.x -= W * T;
    }

    void stepPlayer() {
        if (atCenter(pl)) {
            int tx = tileOf(pl.x), ty = tileOf(pl.y);
            if (pl.want != pl.dir && open(tx + DX[pl.want], ty + DY[pl.want])) { snap(pl); pl.dir = pl.want; }
            if (!open(tx + DX[pl.dir], ty + DY[pl.dir])) { snap(pl); return; }
            // Punkte fressen
            char& c = grid[ty][(tx + W) % W];
            if (c == '.') { c = ' '; score += 10; dotsLeft--; if (dotsLeft % 4 == 0) apps::beep(1900, 8); }
            else if (c == 'o') {
                c = ' '; score += 50; dotsLeft--;
                { const int fb[3] = {8500, 7000, 5000}; int fm = fb[diff] - level * 500; frightUntil = core::now + (uint32_t)(fm > 2000 ? fm : 2000); }
                eatChain = 0;
                apps::beep(700, 120);
            }
        } else if ((pl.want + 2) % 4 == pl.dir) {
            pl.dir = pl.want;  // Umkehren geht jederzeit
        }
        advance(pl, pl.speed);
    }

    void stepEnemy(int i) {
        Actor& e = en[i];
        if (core::now < e.releaseAt) return;
        bool fright = core::now < frightUntil && !e.eaten;
        float sp = fright ? e.speed * 0.55f : e.speed;
        if (atCenter(e)) {
            int tx = tileOf(e.x), ty = tileOf(e.y);
            // Ziel waehlen
            int px = tileOf(pl.x), py = tileOf(pl.y);
            int gx = px, gy = py;
            if (i == 1) { gx = px + DX[pl.dir] * 4; gy = py + DY[pl.dir] * 4; }
            if (i == 2 && ((core::now - startT) / 7000) % 2 == 0) { gx = 0; gy = H; }
            int bestD = -1;
            long bestV = 0;
            int opts[4], n = 0;
            for (int d = 0; d < 4; d++) {
                if (d == (e.dir + 2) % 4) continue;
                if (!open(tx + DX[d], ty + DY[d])) continue;
                opts[n++] = d;
                long dx = tx + DX[d] - gx, dy = ty + DY[d] - gy;
                long v = dx * dx + dy * dy;
                if (bestD < 0 || v < bestV) { bestD = d; bestV = v; }
            }
            if (n == 0) bestD = (e.dir + 2) % 4;
            else if (fright || rnd(10) == 0) bestD = opts[rnd(n)];
            if (bestD != e.dir) snap(e);
            e.dir = bestD;
        }
        advance(e, sp);
    }

protected:
    const char* title() override { return "Labyrinth"; }
    const char* key() override { return "mz"; }
    const char* intro() override { return "Sammle alle Punkte und meide die Viren. Große Punkte machen sie harmlos."; }
    void playTick() override {
        if (mode == 3 || mode == 4) {
            if (core::now >= pauseUntil) {
                if (mode == 4) { level++; newLevel(); }
                else if (lives <= 0) {
                    char b[40];
                    snprintf(b, sizeof b, "%d Punkte · Level %d", score, level);
                    gameOver("Spiel vorbei", b);
                    return;
                }
                else resetActors();
                mode = 1;
            }
            return;
        }
        stepPlayer();
        for (int i = 0; i < nEn(); i++) stepEnemy(i);
        for (int i = 0; i < nEn(); i++) {
            Actor& e = en[i];
            float dx = e.x - pl.x, dy = e.y - pl.y;
            if (fabsf(dx) > W * T / 2) dx = W * T - fabsf(dx);
            if (dx * dx + dy * dy < 81) {
                if (core::now < frightUntil && !e.eaten) {
                    eatChain++;
                    score += 100 * (1 << eatChain);
                    e.eaten = true;
                    e.x = e.homeX * T + T / 2.f; e.y = e.homeY * T + T / 2.f;
                    e.releaseAt = core::now + 2500;
                    apps::beep(2400, 60);
                } else if (!(core::now < frightUntil && e.eaten && core::now < e.releaseAt)) {
                    lives--;
                    apps::beep(180, 400);
                    mode = 3;
                    pauseUntil = core::now + 1500;
                    return;
                }
            }
            if (core::now >= frightUntil) e.eaten = false;
        }
        if (dotsLeft <= 0) { mode = 4; pauseUntil = core::now + 2000; apps::beep(2000, 200); }
    }

    void drawWall(Gfx& g, int x, int y) {
        int px = X0 + x * T, py = Y0 + y * T;
        const uint16_t WALL = rgb(96, 88, 255), FILL = rgb(22, 20, 60);
        g.fillRect(px, py, T, T, FILL);
        if (!open(x, y - 1) || y == 0) {} else g.fillRect(px, py, T, 2, WALL);
        if (y < H - 1 && open(x, y + 1)) g.fillRect(px, py + T - 2, T, 2, WALL);
        if (x > 0 && open(x - 1, y)) g.fillRect(px, py, 2, T, WALL);
        if (x < W - 1 && open(x + 1, y)) g.fillRect(px + T - 2, py, 2, T, WALL);
    }

    void drawEnemy(Gfx& g, const Actor& e, int i) {
        float cx = X0 + e.x, cy = Y0 + e.y;
        bool fright = core::now < frightUntil && !e.eaten;
        bool blinkEnd = fright && frightUntil - core::now < 1500 && (core::now / 200) % 2;
        const uint16_t cols[3] = {rgb(255, 70, 90), rgb(255, 150, 40), rgb(230, 80, 230)};
        uint16_t c = fright ? (blinkEnd ? col::WHITE : rgb(70, 110, 255)) : cols[i];
        if (e.eaten && core::now < e.releaseAt) c = rgb(60, 60, 80);
        float rot = core::now / 300.f + i;
        for (int k = 0; k < 8; k++) {
            float a = rot + k * 0.785f;
            g.line(cx + cosf(a) * 4, cy + sinf(a) * 4, cx + cosf(a) * 7.5f, cy + sinf(a) * 7.5f, 1.6f, c);
        }
        g.fillCircle(cx, cy, 5.2f, c);
        g.fillCircle(cx - 2, cy - 1, 1.5f, col::WHITE);
        g.fillCircle(cx + 2, cy - 1, 1.5f, col::WHITE);
    }

    void drawPlayer(Gfx& g) {
        float cx = X0 + pl.x, cy = Y0 + pl.y;
        float bob = sinf(core::now / 90.f) * 0.6f;
        g.fillRoundRect((int)(cx - 6), (int)(cy - 6 + bob), 12, 12, 4, rgb(60, 230, 230));
        // Visier zeigt die Laufrichtung
        float vx = cx + DX[pl.dir] * 2.5f, vy = cy + bob + DY[pl.dir] * 2.5f;
        g.fillRoundRect((int)(vx - 3.5f), (int)(vy - 2), 7, 4, 2, rgb(10, 40, 60));
        g.fillCircle(vx + DX[pl.dir] * 1.2f, vy, 1.2f, rgb(120, 255, 255));
        g.line(cx, cy - 6 + bob, cx + 2, cy - 9 + bob, 1.2f, rgb(60, 230, 230));
    }

    void drawGame(Gfx& g) override {
        g.gradientV(0, 0, SCR_W, SCR_H, rgb(14, 12, 40), rgb(6, 6, 18));
        // Leben und Level unten
        if (g.visible(0, Y0 + H * T, SCR_W, SCR_H - Y0 - H * T)) {
            int ly = Y0 + H * T + 6;
            for (int i = 0; i < lives; i++) g.fillRoundRect(10 + i * 14, ly + 2, 10, 10, 3, rgb(60, 230, 230));
            char lb[16];
            snprintf(lb, sizeof lb, "Level %d", level);
            g.text(SCR_W - 10, ly, lb, F_SMALL, col::MUTE, AL_RIGHT);
        }
        int y0 = (g.bandY - Y0) / T - 1, y1 = (g.bandY + BAND_H - Y0) / T + 1;
        if (y0 < 0) y0 = 0;
        if (y1 > H - 1) y1 = H - 1;
        for (int y = y0; y <= y1; y++)
            for (int x = 0; x < W; x++) {
                char c = grid[y][x];
                int px = X0 + x * T, py = Y0 + y * T;
                if (c == '#') drawWall(g, x, y);
                else if (c == '.') g.fillRect(px + 5, py + 5, 2, 2, rgb(255, 220, 160));
                else if (c == 'o') {
                    float r = 3 + 0.8f * sinf(core::now / 120.f);
                    g.fillCircle(px + T / 2.f, py + T / 2.f, r, rgb(255, 230, 120));
                }
            }
        g.setClip(X0, Y0, W * T, H * T);
        for (int i = 0; i < nEn(); i++) drawEnemy(g, en[i], i);
        if (!(mode == 3 && (core::now / 150) % 2)) drawPlayer(g);
        g.resetClip();
        if (mode == 4) {
            char b[24];
            snprintf(b, sizeof b, "Level %d geschafft!", level);
            ui::glass(g, 80, 112, 160, 34, 10, 220);
            g.text(SCR_W / 2, 120, b, F_BODYB, col::GOOD, AL_CENTER);
        }
    }

    void touchGame(const TouchEv& e) override {
        if (e.type == TouchEv::DOWN) swiped = false;
        if (e.type == TouchEv::MOVE && !swiped) {
            int d = swipeDir(e, 14);
            if (d >= 0) { pl.want = d; swiped = true; }
        }
        if (e.type == TouchEv::TAP) {
            float dx = e.x - (X0 + pl.x), dy = e.y - (Y0 + pl.y);
            pl.want = fabsf(dx) > fabsf(dy) ? (dx > 0 ? 0 : 2) : (dy > 0 ? 1 : 3);
        }
    }

public:
    const char* name() override { return "Labyrinth"; }
};
Maze mazeInst;

// ───────────────────────────────── Blocksturz
const uint8_t SHAPES[7][4][4] = {
    // jeweils 4 Zellen als (x + y*4) in Grundstellung
    {{4, 5, 6, 7}}, {{0, 4, 5, 6}}, {{2, 4, 5, 6}}, {{1, 2, 5, 6}}, {{1, 2, 4, 5}}, {{1, 4, 5, 6}}, {{0, 1, 5, 6}},
};
const uint16_t PCOL[7] = {rgb(0, 210, 230), rgb(70, 110, 255), rgb(255, 150, 40), rgb(255, 210, 50),
                          rgb(70, 210, 110), rgb(180, 90, 255), rgb(255, 80, 90)};

class Blocks : public GameBase {
    static const int FW = 10, FH = 20;
    uint8_t f[FH][FW];
    int px = 0, py = 0, piece = 0, rot = 0, next = 0;
    int lines = 0, level = 1;
    int fall = 0;
    int clearRows[4], nClear = 0, clearT = 0;
    int held = -1, holdT = 0;
    int bag[7], bagN = 0;

    // Aufteilung je nach Ausrichtung
    struct R { int x, y, w, h; };
    int CW() const { return isPortrait() ? 12 : 11; }
    int X0() const { return isPortrait() ? 8 : 105; }
    int Y0() const { return isPortrait() ? 8 : 10; }
    R nextBox() const { return isPortrait() ? R{138, 36, 94, 60} : R{6, 38, 92, 62}; }
    R levelBox() const { return isPortrait() ? R{138, 104, 94, 44} : R{6, 108, 92, 44}; }
    R linesBox() const { return isPortrait() ? R{138, 154, 94, 44} : R{222, 38, 92, 44}; }
    // 0 links, 1 rechts, 2 schneller fallen, 3 drehen
    R btn(int k) const {
        if (isPortrait()) return R{8 + k * 58, 258, 52, 56};
        switch (k) {
            case 0: return R{6, 172, 44, 62};
            case 1: return R{54, 172, 44, 62};
            case 2: return R{222, 106, 92, 60};
            default: return R{222, 172, 92, 62};
        }
    }

    void cells(int p, int r, int* cx, int* cy) const {
        for (int i = 0; i < 4; i++) {
            int v = SHAPES[p][0][i];
            int x = v % 4, y = v / 4;
            int n = p == 0 ? 4 : (p == 3 ? 4 : 3);
            for (int k = 0; k < r; k++) { int t = x; x = n - 1 - y; y = t; }
            if (p == 3) { x = v % 4; y = v / 4; }  // O dreht nicht
            cx[i] = x; cy[i] = y;
        }
    }
    bool fits(int p, int r, int x, int y) const {
        int cx[4], cy[4];
        cells(p, r, cx, cy);
        for (int i = 0; i < 4; i++) {
            int X = x + cx[i], Y = y + cy[i];
            if (X < 0 || X >= FW || Y >= FH) return false;
            if (Y >= 0 && f[Y][X]) return false;
        }
        return true;
    }
    int draw7() {
        if (bagN == 0) {
            for (int i = 0; i < 7; i++) bag[i] = i;
            for (int i = 6; i > 0; i--) { int j = rnd(i + 1); int t = bag[i]; bag[i] = bag[j]; bag[j] = t; }
            bagN = 7;
        }
        return bag[--bagN];
    }
    void lose() {
        apps::beep(200, 400);
        char s[40];
        snprintf(s, sizeof s, "%d Punkte · %d Reihen", score, lines);
        gameOver("Spiel vorbei", s);
    }
    void spawn() {
        piece = next; next = draw7(); rot = 0; px = 3; py = -1;
        if (!fits(piece, rot, px, py)) lose();
    }
    void lock() {
        int cx[4], cy[4];
        cells(piece, rot, cx, cy);
        for (int i = 0; i < 4; i++) {
            int Y = py + cy[i];
            if (Y < 0) { lose(); return; }
            f[Y][px + cx[i]] = (uint8_t)(piece + 1);
        }
        nClear = 0;
        for (int y = 0; y < FH; y++) {
            bool full = true;
            for (int x = 0; x < FW; x++) if (!f[y][x]) full = false;
            if (full) clearRows[nClear++] = y;
        }
        if (nClear) { clearT = 8; apps::beep(1600 + nClear * 200, 120); }
        else { apps::beep(500, 15); spawn(); }
    }
    int startLevel() const { const int s[3] = {1, 4, 7}; return s[diff]; }
    void removeRows() {
        for (int k = 0; k < nClear; k++) {
            int r = clearRows[k];
            for (int y = r; y > 0; y--) memcpy(f[y], f[y - 1], FW);
            memset(f[0], 0, FW);
        }
        const int pts[5] = {0, 100, 300, 500, 800};
        score += pts[nClear] * level;
        lines += nClear;
        level = startLevel() + lines / 10;
        nClear = 0;
        spawn();
    }
    void move(int dx) { if (fits(piece, rot, px + dx, py)) { px += dx; apps::beep(900, 6); } }
    void rotate() {
        int nr = (rot + 1) % 4;
        const int kick[5] = {0, -1, 1, -2, 2};
        for (int k : kick) if (fits(piece, nr, px + k, py)) { px += k; rot = nr; apps::beep(1200, 8); return; }
    }
    void hardDrop() {
        while (fits(piece, rot, px, py + 1)) { py++; score += 2; }
        lock();
    }

    void cell(Gfx& g, int x, int y, uint16_t c, int s) {
        if (!g.visible(x, y, s, s)) return;
        g.fillRoundRect(x, y, s - 1, s - 1, 2, lerp565(c, col::BLACK, 1, 3));
        g.fillRoundRect(x, y, s - 2, s - 2, 2, c);
        g.fillRect(x + 2, y + 1, s - 6, 2, lerp565(c, col::WHITE, 1, 2));
    }
    void ctrl(Gfx& g, int k) {
        R r = btn(k);
        if (!g.visible(r.x, r.y, r.w, r.h)) return;
        bool on = held == k;
        if (on || k == 3) g.gradRoundRect(r.x, r.y, r.w, r.h, 12, on ? rgb(120, 176, 255) : rgb(98, 156, 255), rgb(60, 104, 230));
        else ui::glass(g, r.x, r.y, r.w, r.h, 12, 190);
        float cx = r.x + r.w / 2.f, cy = r.y + r.h / 2.f;
        uint16_t c = col::WHITE;
        if (k == 0) g.fillTriangle(cx + 7, cy - 10, cx + 7, cy + 10, cx - 9, cy, c);
        else if (k == 1) g.fillTriangle(cx - 7, cy - 10, cx - 7, cy + 10, cx + 9, cy, c);
        else if (k == 2) { g.fillTriangle(cx - 10, cy - 7, cx + 10, cy - 7, cx, cy + 6, c); g.fillRect((int)cx - 9, (int)cy + 9, 18, 3, c); }
        else { g.arc(cx, cy, 11, 3.5f, 60, 330, c); g.fillTriangle(cx + 3, cy - 18, cx + 13, cy - 12, cx + 3, cy - 6, c); }
    }

protected:
    const char* title() override { return "Blocksturz"; }
    const char* key() override { return "bl"; }
    const char* intro() override { return "Tippe aufs Feld zum Drehen, nach unten wischen lässt den Stein fallen."; }
    void newGame() override {
        memset(f, 0, sizeof f);
        lines = 0; level = startLevel(); bagN = 0; nClear = 0; held = -1; fall = 0;
        next = draw7();
        spawn();
    }
    void playTick() override {
        if (clearT > 0) { if (--clearT == 0) removeRows(); return; }
        if (held >= 0 && held < 2 && ++holdT > 6 && holdT % 3 == 0) move(held == 0 ? -1 : 1);
        int speed = 22 - level * 2;
        if (speed < 3) speed = 3;
        if (held == 2) speed = 2;
        if (++fall >= speed) {
            fall = 0;
            if (fits(piece, rot, px, py + 1)) py++;
            else lock();
        }
    }
    void drawGame(Gfx& g) override {
        int CWv = CW(), x0 = X0(), y0 = Y0();
        g.gradientV(0, 0, SCR_W, SCR_H, rgb(18, 22, 50), rgb(8, 10, 24));
        // Feld
        g.fillRoundRectA(x0 - 4, y0 - 4, FW * CWv + 8, FH * CWv + 8, 8, rgb(0, 0, 0), 150);
        g.alpha = 50;
        g.roundRect(x0 - 4, y0 - 4, FW * CWv + 8, FH * CWv + 8, 8, col::WHITE);
        g.alpha = 255;
        for (int y = 0; y < FH; y++) {
            int yy = y0 + y * CWv;
            if (!g.visible(x0, yy, FW * CWv, CWv)) continue;
            for (int x = 1; x < FW; x++) g.pixel(x0 + x * CWv - 1, yy + CWv - 1, rgb(50, 60, 96));
            bool clearing = false;
            for (int k = 0; k < nClear; k++) if (clearRows[k] == y) clearing = true;
            for (int x = 0; x < FW; x++)
                if (f[y][x]) cell(g, x0 + x * CWv, yy, clearing && (clearT / 2) % 2 ? col::WHITE : PCOL[f[y][x] - 1], CWv);
        }
        if (state != MENU && nClear == 0) {
            int cx[4], cy[4];
            cells(piece, rot, cx, cy);
            int gy = py;
            while (fits(piece, rot, px, gy + 1)) gy++;
            for (int i = 0; i < 4; i++)
                if (gy + cy[i] >= 0) g.roundRect(x0 + (px + cx[i]) * CWv, y0 + (gy + cy[i]) * CWv, CWv - 1, CWv - 1, 2, lerp565(PCOL[piece], col::BG, 1, 2));
            for (int i = 0; i < 4; i++)
                if (py + cy[i] >= 0) cell(g, x0 + (px + cx[i]) * CWv, y0 + (py + cy[i]) * CWv, PCOL[piece], CWv);
        }
        // Vorschau
        R nb = nextBox();
        if (g.visible(nb.x, nb.y, nb.w, nb.h)) {
            g.fillRoundRectA(nb.x, nb.y, nb.w, nb.h, 10, rgb(0, 0, 0), 110);
            g.text(nb.x + nb.w / 2, nb.y + 4, "Nächster", F_SMALL, col::MUTE, AL_CENTER);
            int cx[4], cy[4];
            cells(next, 0, cx, cy);
            int minx = 9, maxx = 0, miny = 9, maxy = 0;
            for (int i = 0; i < 4; i++) { minx = cx[i] < minx ? cx[i] : minx; maxx = cx[i] > maxx ? cx[i] : maxx; miny = cy[i] < miny ? cy[i] : miny; maxy = cy[i] > maxy ? cy[i] : maxy; }
            int ox = nb.x + nb.w / 2 - (maxx - minx + 1) * 6, oy = nb.y + 36 - (maxy - miny + 1) * 6;
            for (int i = 0; i < 4; i++) cell(g, ox + (cx[i] - minx) * 12, oy + (cy[i] - miny) * 12, PCOL[next], 12);
        }
        char b[16];
        R lb = levelBox();
        snprintf(b, sizeof b, "%d", level);
        statBox(g, lb.x, lb.y, lb.w, "Level", b);
        R rb = linesBox();
        snprintf(b, sizeof b, "%d", lines);
        statBox(g, rb.x, rb.y, rb.w, "Reihen", b);
        for (int k = 0; k < 4; k++) ctrl(g, k);
    }
    void touchGame(const TouchEv& e) override {
        int CWv = CW(), x0 = X0(), y0 = Y0();
        if (e.type == TouchEv::DOWN) {
            holdT = 0;
            for (int k = 0; k < 4; k++) {
                R r = btn(k);
                if (!hit(e, r.x - 3, r.y - 3, r.w + 6, r.h + 6)) continue;
                if (k == 0) { held = 0; move(-1); }
                else if (k == 1) { held = 1; move(1); }
                else if (k == 2) held = 2;
                else rotate();
                return;
            }
        } else if (e.type == TouchEv::UP) {
            if (held < 0 && e.x0 >= x0 && e.x0 < x0 + FW * CWv && e.dy() > 40) hardDrop();
            held = -1;
        } else if (e.type == TouchEv::TAP && held < 0 && e.x >= x0 - 4 && e.x < x0 + FW * CWv + 4 && e.y >= y0 && e.y < y0 + FH * CWv) {
            rotate();
        }
    }

public:
    const char* name() override { return "Blocksturz"; }
    bool portraitOK() override { return true; }
};
Blocks blocksInst;

// ───────────────────────────────── Himmelsflug
class Fly : public GameBase {
    float by = 120, vy = 0;
    struct Col { float x; int gap; bool passed; };
    Col cols[3];
    float speed = 2.4f;
    float scroll = 0;
    const int BX = 80;
    int GROUND() const { return SCR_H - 24; }
    int GAP() const { const int G[3] = {104, 86, 72}; return G[diff]; }
    float spacing() const { const float S[3] = {170, 145, 130}; return S[diff]; }
    int gapY() { return 30 + rnd(GROUND() - GAP() - 60); }

protected:
    const char* title() override { return "Himmelsflug"; }
    const char* key() override { return "fl"; }
    const char* intro() override { return "Tippen lässt den Vogel steigen. Fliege durch die Lücken."; }
    void newGame() override {
        by = 110; vy = -4.5f;
        const float sp[3] = {2.0f, 2.4f, 2.8f};
        speed = sp[diff];
        for (int i = 0; i < 3; i++) { cols[i].x = 360 + i * spacing(); cols[i].gap = gapY(); cols[i].passed = false; }
    }
    void playTick() override {
        scroll += speed;
        vy += 0.42f;
        if (vy > 7) vy = 7;
        by += vy;
        bool dead = false;
        for (auto& c : cols) {
            c.x -= speed;
            if (c.x < -44) {
                float mx = 0;
                for (auto& o : cols) mx = o.x > mx ? o.x : mx;
                c.x = mx + spacing(); c.gap = gapY(); c.passed = false;
            }
            if (!c.passed && c.x + 18 < BX) {
                c.passed = true; score++;
                apps::beep(1700, 30);
                if (score % 5 == 0) speed += 0.15f;
            }
            if (BX + 9 > c.x && BX - 9 < c.x + 36)
                if (by - 8 < c.gap || by + 8 > c.gap + GAP()) dead = true;
        }
        if (by > GROUND() - 8 || by < 6) dead = true;
        if (dead) {
            apps::beep(200, 300);
            char b[32];
            snprintf(b, sizeof b, "%d Säulen geschafft", score);
            gameOver("Abgestürzt!", b);
        }
    }
    void drawGame(Gfx& g) override {
        int GR = GROUND();
        if (state == MENU) scroll += 0;  // Standbild im Menue
        g.gradientV(0, 0, SCR_W, GR, rgb(36, 54, 130), rgb(250, 160, 120));
        g.fillCircleA(250, 150, 34, rgb(255, 220, 150), 110);
        g.fillCircle(250, 150, 22, rgb(255, 214, 140));
        for (int i = 0; i < 4; i++) {
            float x = fmodf(i * 110 - scroll * 0.2f, 440) - 60;
            if (x < -60) x += 440;
            float y = 40.f + (i % 2) * 26;
            g.alpha = 200;
            g.fillCircle(x, y + 4, 14, rgb(255, 230, 220));
            g.fillCircle(x + 16, y, 18, rgb(255, 230, 220));
            g.fillCircle(x + 34, y + 6, 12, rgb(255, 230, 220));
            g.alpha = 255;
        }
        for (int i = 0; i < 5; i++) {
            float x = fmodf(i * 90 - scroll * 0.45f, 450);
            if (x < -90) x += 450;
            float hx[6] = {x - 70, (float)GR, x, (float)GR - 60 - (i % 3) * 14, x + 70, (float)GR};
            g.fillPoly(hx, 3, rgb(96, 74, 136));
        }
        // Saeulen
        const int GP = GAP();
        g.setClip(0, 0, SCR_W, GR);
        for (auto& c : cols) {
            int x = (int)c.x;
            if (x > SCR_W || x + 40 < 0) continue;
            g.gradientH(x, 0, 36, c.gap - 4, rgb(120, 214, 140), rgb(40, 130, 80));
            g.gradientH(x, c.gap + GP + 4, 36, GR - c.gap - GP, rgb(120, 214, 140), rgb(40, 130, 80));
            g.gradRoundRect(x - 4, c.gap - 14, 44, 14, 4, rgb(150, 236, 160), rgb(60, 160, 96));
            g.gradRoundRect(x - 4, c.gap + GP, 44, 14, 4, rgb(150, 236, 160), rgb(60, 160, 96));
        }
        g.resetClip();
        // Boden
        g.fillRect(0, GR, SCR_W, SCR_H - GR, rgb(70, 150, 90));
        g.fillRect(0, GR, SCR_W, 3, rgb(120, 200, 120));
        for (int i = 0; i < 12; i++) {
            float x = fmodf(i * 30 - scroll, 360);
            if (x < -30) x += 360;
            g.fillRect((int)x, GR + 8, 14, 3, rgb(90, 180, 110));
        }
        // Vogel (runder Kolibri)
        float tilt = vy * 0.06f;
        g.fillCircleA(BX + 2, by + 3, 9, rgb(0, 0, 0), 60);
        g.fillCircle(BX, by, 9, rgb(255, 120, 150));
        float wing = sinf(core::now / 60.f) * 5;
        g.fillTriangle(BX - 6, by, BX + 2, by - 2, BX - 8, by - 6 - wing, col::WHITE);
        g.fillCircle(BX + 4, by - 3, 2.6f, col::WHITE);
        g.fillCircle(BX + 5, by - 3 + tilt, 1.3f, col::BLACK);
        g.fillTriangle(BX + 8, by - 1 + tilt * 3, BX + 16, by + 1 + tilt * 4, BX + 8, by + 3 + tilt * 3, rgb(255, 190, 60));
    }
    void touchGame(const TouchEv& e) override {
        if (e.type == TouchEv::DOWN) { vy = -5.6f; apps::beep(1100, 15); }
    }

public:
    const char* name() override { return "Himmelsflug"; }
};
Fly flyInst;
}  // namespace

App* apps::maze() { return &mazeInst; }
App* apps::blocks() { return &blocksInst; }
App* apps::fly() { return &flyInst; }
