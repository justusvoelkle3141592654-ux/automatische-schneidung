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

class Maze : public App {
    static const int T = 12, W = 26, H = 16, X0 = 4, Y0 = 42;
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
    int dotsLeft = 0, score = 0, best = 0, lives = 3, level = 1;
    int mode = 0;  // 0 bereit, 1 laeuft, 2 vorbei, 3 Treffer-Pause, 4 Level geschafft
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
        int ex[3] = {11, 14, 12}, ey[3] = {7, 7, 9};
        for (int i = 0; i < 3; i++) {
            en[i].x = ex[i] * T + T / 2.f; en[i].y = ey[i] * T + T / 2.f;
            en[i].homeX = ex[i]; en[i].homeY = ey[i];
            en[i].dir = i == 1 ? 0 : 2;
            en[i].speed = 1.2f + level * 0.08f;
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
    void newGame() { score = 0; lives = 3; level = 1; newLevel(); }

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
                frightUntil = core::now + (uint32_t)(7000 - level * 500 > 2500 ? 7000 - level * 500 : 2500);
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

public:
    const char* name() override { return "Labyrinth"; }
    void enter() override { best = loadBest("mzbest"); newGame(); mode = 0; }
    bool animated() override { return true; }
    void tick() override {
        if (mode == 3 || mode == 4) {
            if (core::now >= pauseUntil) {
                if (mode == 4) { level++; newLevel(); }
                else if (lives <= 0) { mode = 2; if (score > best) { best = score; saveBest("mzbest", best); } return; }
                else resetActors();
                mode = 1;
            }
            return;
        }
        if (mode != 1) return;
        stepPlayer();
        for (int i = 0; i < 3; i++) stepEnemy(i);
        // Kollisionen
        for (int i = 0; i < 3; i++) {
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

    void draw(Gfx& g) override {
        game::header(g, "Labyrinth", score, best);
        // Leben
        if (g.visible(0, 0, SCR_W, 36))
            for (int i = 0; i < lives; i++) g.fillRoundRect(118 + i * 12, 14, 9, 9, 3, rgb(60, 230, 230));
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
        for (int i = 0; i < 3; i++) drawEnemy(g, en[i], i);
        if (!(mode == 3 && (core::now / 150) % 2)) drawPlayer(g);
        g.resetClip();
        if (mode == 0) overlay(g, "Labyrinth", "Sammle alle Punkte, meide die Viren!", "Start");
        if (mode == 2) {
            char b[40];
            snprintf(b, sizeof b, "%d Punkte · Level %d", score, level);
            overlay(g, "Spiel vorbei", b, "Nochmal");
        }
        if (mode == 4) {
            char b[24];
            snprintf(b, sizeof b, "Level %d geschafft!", level);
            g.fillRoundRect(80, 112, 160, 34, 10, col::CARD);
            g.text(SCR_W / 2, 120, b, F_BODYB, col::GOOD, AL_CENTER);
        }
    }

    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (mode == 0 || mode == 2) {
            if (overlayHit(e)) { if (mode == 2) newGame(); mode = 1; startT = core::now; }
            return;
        }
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
};
Maze mazeInst;

// ───────────────────────────────── Blocksturz
const uint8_t SHAPES[7][4][4] = {
    // jeweils 4 Zellen als (x + y*4) in Grundstellung
    {{4, 5, 6, 7}}, {{0, 4, 5, 6}}, {{2, 4, 5, 6}}, {{1, 2, 5, 6}}, {{1, 2, 4, 5}}, {{1, 4, 5, 6}}, {{0, 1, 5, 6}},
};
const uint16_t PCOL[7] = {rgb(0, 210, 230), rgb(70, 110, 255), rgb(255, 150, 40), rgb(255, 210, 50),
                          rgb(70, 210, 110), rgb(180, 90, 255), rgb(255, 80, 90)};

class Blocks : public App {
    static const int CW = 10, FW = 10, FH = 20, X0 = 110, Y0 = 38;
    uint8_t f[FH][FW];
    int px = 0, py = 0, piece = 0, rot = 0, next = 0;
    int score = 0, best = 0, lines = 0, level = 1;
    int fall = 0, mode = 0;  // 0 bereit, 1 laeuft, 2 vorbei
    int clearRows[4], nClear = 0, clearT = 0;
    int held = -1, holdT = 0;
    int bag[7], bagN = 0;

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
    void spawn() {
        piece = next; next = draw7(); rot = 0; px = 3; py = -1;
        if (!fits(piece, rot, px, py)) {
            mode = 2;
            apps::beep(200, 400);
            if (score > best) { best = score; saveBest("blbest", best); }
        }
    }
    void lock() {
        int cx[4], cy[4];
        cells(piece, rot, cx, cy);
        for (int i = 0; i < 4; i++) {
            int Y = py + cy[i];
            if (Y < 0) { mode = 2; if (score > best) { best = score; saveBest("blbest", best); } return; }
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
    void removeRows() {
        for (int k = 0; k < nClear; k++) {
            int r = clearRows[k];
            for (int y = r; y > 0; y--) memcpy(f[y], f[y - 1], FW);
            memset(f[0], 0, FW);
        }
        const int pts[5] = {0, 100, 300, 500, 800};
        score += pts[nClear] * level;
        lines += nClear;
        level = 1 + lines / 10;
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
    void newGame() {
        memset(f, 0, sizeof f);
        score = 0; lines = 0; level = 1; bagN = 0; nClear = 0;
        next = draw7();
        spawn();
    }

    void cell(Gfx& g, int x, int y, uint16_t c, int s = CW) {
        g.fillRoundRect(x, y, s - 1, s - 1, 2, c);
        g.fillRect(x + 2, y + 1, s - 5, 2, lerp565(c, col::WHITE, 1, 2));
    }

public:
    const char* name() override { return "Blocksturz"; }
    void enter() override { best = loadBest("blbest"); newGame(); mode = 0; }
    bool animated() override { return true; }
    void tick() override {
        if (mode != 1) return;
        if (clearT > 0) { if (--clearT == 0) removeRows(); return; }
        if (held >= 0 && ++holdT > 6 && holdT % 3 == 0) move(held == 0 ? -1 : 1);
        int speed = 22 - level * 2;
        if (speed < 3) speed = 3;
        if (held == 2) speed = 2;  // schneller fallen
        if (++fall >= speed) {
            fall = 0;
            if (fits(piece, rot, px, py + 1)) py++;
            else lock();
        }
    }
    void draw(Gfx& g) override {
        game::header(g, "Blocksturz", score, best);
        // Feld
        g.fillRoundRect(X0 - 4, Y0 - 2, FW * CW + 8, FH * CW + 4, 6, rgb(16, 20, 38));
        for (int x = 1; x < FW; x++) g.vline(X0 + x * CW - 1, Y0, FH * CW, rgb(24, 30, 52));
        for (int y = 0; y < FH; y++) {
            int yy = Y0 + y * CW;
            if (!g.visible(X0, yy, FW * CW, CW)) continue;
            bool clearing = false;
            for (int k = 0; k < nClear; k++) if (clearRows[k] == y) clearing = true;
            for (int x = 0; x < FW; x++)
                if (f[y][x]) cell(g, X0 + x * CW, yy, clearing && (clearT / 2) % 2 ? col::WHITE : PCOL[f[y][x] - 1]);
        }
        if (mode == 1 && nClear == 0) {
            int cx[4], cy[4];
            cells(piece, rot, cx, cy);
            int gy = py;
            while (fits(piece, rot, px, gy + 1)) gy++;
            for (int i = 0; i < 4; i++)
                if (gy + cy[i] >= 0) g.roundRect(X0 + (px + cx[i]) * CW, Y0 + (gy + cy[i]) * CW, CW - 1, CW - 1, 2, lerp565(PCOL[piece], col::BG, 1, 2));
            for (int i = 0; i < 4; i++)
                if (py + cy[i] >= 0) cell(g, X0 + (px + cx[i]) * CW, Y0 + (py + cy[i]) * CW, PCOL[piece]);
        }
        // linke Seite: Werte + Pfeiltasten
        char b[16];
        g.text(10, 44, "Level", F_SMALL, col::MUTE);
        snprintf(b, sizeof b, "%d", level);
        g.text(10, 58, b, F_TITLE, col::TEXT);
        g.text(10, 90, "Reihen", F_SMALL, col::MUTE);
        snprintf(b, sizeof b, "%d", lines);
        g.text(10, 104, b, F_TITLE, col::TEXT);
        for (int k = 0; k < 2; k++) {
            int bx = 6 + k * 50;
            g.fillRoundRect(bx, 176, 46, 56, 10, held == k ? col::ACCENT : col::CARD2);
            float cx = bx + 23.f, cy = 204;
            if (k == 0) g.fillTriangle(cx + 7, cy - 10, cx + 7, cy + 10, cx - 9, cy, col::TEXT);
            else g.fillTriangle(cx - 7, cy - 10, cx - 7, cy + 10, cx + 9, cy, col::TEXT);
        }
        // rechte Seite: Vorschau + Drehen/Fallen
        g.text(222, 44, "Nächster", F_SMALL, col::MUTE);
        g.fillRoundRect(220, 60, 90, 52, 8, col::CARD);
        {
            int cx[4], cy[4];
            cells(next, 0, cx, cy);
            int minx = 9, maxx = 0, miny = 9, maxy = 0;
            for (int i = 0; i < 4; i++) { minx = cx[i] < minx ? cx[i] : minx; maxx = cx[i] > maxx ? cx[i] : maxx; miny = cy[i] < miny ? cy[i] : miny; maxy = cy[i] > maxy ? cy[i] : maxy; }
            int ox = 265 - (maxx - minx + 1) * 6, oy = 86 - (maxy - miny + 1) * 6;
            for (int i = 0; i < 4; i++) cell(g, ox + (cx[i] - minx) * 12, oy + (cy[i] - miny) * 12, PCOL[next], 12);
        }
        g.fillRoundRect(220, 120, 90, 50, 10, held == 2 ? col::ACCENT : col::CARD2);
        g.fillTriangle(255, 136, 275, 136, 265, 150, col::TEXT);
        g.fillRect(256, 153, 18, 3, col::TEXT);
        g.fillRoundRect(220, 176, 90, 56, 10, col::ACCENT);
        g.arc(265, 204, 12, 3.5f, 60, 330, col::WHITE);
        g.fillTriangle(268, 186, 278, 192, 268, 198, col::WHITE);
        if (mode == 0) overlay(g, "Blocksturz", "Tippe aufs Feld zum Drehen", "Start");
        if (mode == 2) {
            char s[40];
            snprintf(s, sizeof s, "%d Punkte · %d Reihen", score, lines);
            overlay(g, "Spiel vorbei", s, "Nochmal");
        }
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (mode != 1) {
            if (overlayHit(e)) { if (mode == 2) newGame(); mode = 1; }
            return;
        }
        if (e.type == TouchEv::DOWN) {
            holdT = 0;
            if (hit(e, 6, 170, 46, 66)) { held = 0; move(-1); }
            else if (hit(e, 56, 170, 46, 66)) { held = 1; move(1); }
            else if (hit(e, 216, 116, 98, 56)) held = 2;
            else if (hit(e, 216, 174, 98, 62)) rotate();
        } else if (e.type == TouchEv::UP) {
            if (held < 0 && e.x0 >= X0 && e.x0 < X0 + FW * CW && e.dy() > 40) hardDrop();
            held = -1;
        } else if (e.type == TouchEv::TAP && e.x >= X0 - 4 && e.x < X0 + FW * CW + 4 && e.y > Y0) {
            rotate();
        }
    }
};
Blocks blocksInst;

// ───────────────────────────────── Himmelsflug
class Fly : public App {
    float by = 120, vy = 0;
    struct Col { float x; int gap; bool passed; };
    Col cols[3];
    float speed = 2.4f;
    int score = 0, best = 0, mode = 0;
    float scroll = 0;
    const int GROUND = 214, GAP = 84, BX = 80;

    void reset() {
        by = 120; vy = 0; score = 0; speed = 2.4f;
        for (int i = 0; i < 3; i++) { cols[i].x = 340 + i * 140.f; cols[i].gap = 60 + rnd(100); cols[i].passed = false; }
    }

public:
    const char* name() override { return "Himmelsflug"; }
    void enter() override { best = loadBest("flbest"); reset(); mode = 0; }
    bool animated() override { return true; }
    void tick() override {
        scroll += mode == 2 ? 0 : speed;
        if (mode != 1) return;
        vy += 0.42f;
        if (vy > 7) vy = 7;
        by += vy;
        for (auto& c : cols) {
            c.x -= speed;
            if (c.x < -40) {
                float mx = 0;
                for (auto& o : cols) mx = o.x > mx ? o.x : mx;
                c.x = mx + 140; c.gap = 56 + rnd(104); c.passed = false;
            }
            if (!c.passed && c.x + 18 < BX) {
                c.passed = true; score++;
                apps::beep(1700, 30);
                if (score % 5 == 0) speed += 0.15f;
            }
            // Kollision (Kreis gegen Saeule)
            if (BX + 9 > c.x && BX - 9 < c.x + 36) {
                if (by - 8 < c.gap || by + 8 > c.gap + GAP) mode = 2;
            }
        }
        if (by > GROUND - 8 || by < 44) mode = 2;
        if (mode == 2) {
            apps::beep(200, 300);
            if (score > best) { best = score; saveBest("flbest", best); }
        }
    }
    void draw(Gfx& g) override {
        // Himmel (Abendstimmung) mit Parallax-Bergen und Wolken
        g.gradientV(0, 36, SCR_W, GROUND - 36, rgb(40, 60, 140), rgb(250, 160, 120));
        for (int i = 0; i < 4; i++) {
            float x = fmodf(i * 110 - scroll * 0.2f, 440) - 60;
            if (x < -60) x += 440;
            g.fillCircle(x, 70.f + (i % 2) * 22, 14, rgb(255, 225, 215));
            g.fillCircle(x + 16, 66.f + (i % 2) * 22, 18, rgb(255, 225, 215));
            g.fillCircle(x + 34, 72.f + (i % 2) * 22, 12, rgb(255, 225, 215));
        }
        for (int i = 0; i < 5; i++) {
            float x = fmodf(i * 90 - scroll * 0.45f, 450);
            if (x < -90) x += 450;
            float hx[6] = {x - 70, (float)GROUND, x, (float)GROUND - 60 - (i % 3) * 12, x + 70, (float)GROUND};
            g.fillPoly(hx, 3, rgb(90, 70, 130));
        }
        // Saeulen
        for (auto& c : cols) {
            int x = (int)c.x;
            if (x > SCR_W || x + 36 < 0) continue;
            g.setClip(0, 36, SCR_W, GROUND - 36);
            g.gradientH(x, 36, 36, c.gap - 36, rgb(110, 120, 150), rgb(60, 66, 92));
            g.gradientH(x, c.gap + GAP, 36, GROUND - c.gap - GAP, rgb(110, 120, 150), rgb(60, 66, 92));
            g.fillRoundRect(x - 4, c.gap - 12, 44, 12, 4, rgb(140, 150, 180));
            g.fillRoundRect(x - 4, c.gap + GAP, 44, 12, 4, rgb(140, 150, 180));
            g.resetClip();
        }
        // Boden
        g.fillRect(0, GROUND, SCR_W, SCR_H - GROUND, rgb(70, 150, 90));
        for (int i = 0; i < 12; i++) {
            float x = fmodf(i * 30 - scroll, 360);
            if (x < -30) x += 360;
            g.fillRect((int)x, GROUND + 4, 14, 3, rgb(90, 180, 110));
        }
        // Vogel (eigenes Design: runder Kolibri)
        float tilt = vy * 0.06f;
        g.fillCircle(BX, by, 9, rgb(255, 120, 150));
        float wing = sinf(core::now / 60.f) * 5;
        g.fillTriangle(BX - 6, by, BX + 2, by - 2, BX - 8, by - 6 - wing, rgb(255, 255, 255));
        g.fillCircle(BX + 4, by - 3, 2.6f, col::WHITE);
        g.fillCircle(BX + 5, by - 3 + tilt, 1.3f, col::BLACK);
        g.fillTriangle(BX + 8, by - 1 + tilt * 3, BX + 16, by + 1 + tilt * 4, BX + 8, by + 3 + tilt * 3, rgb(255, 190, 60));
        game::header(g, "Himmelsflug", score, best);
        if (mode == 0) overlay(g, "Himmelsflug", "Tippen lässt den Vogel steigen", "Start");
        if (mode == 2) {
            char b[32];
            snprintf(b, sizeof b, "%d Säulen geschafft", score);
            overlay(g, "Abgestürzt!", b, "Nochmal");
        }
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (mode != 1) {
            if (overlayHit(e)) { if (mode == 2) reset(); mode = 1; vy = -5.5f; }
            return;
        }
        if (e.type == TouchEv::DOWN) { vy = -5.6f; apps::beep(1100, 15); }
    }
};
Fly flyInst;
}  // namespace

App* apps::maze() { return &mazeInst; }
App* apps::blocks() { return &blocksInst; }
App* apps::fly() { return &flyInst; }
