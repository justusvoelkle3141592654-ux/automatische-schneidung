// Snake, TicTacToe und Quiz
#include "game_common.h"
#include <math.h>
#include <string.h>

using namespace game;

namespace {

// ───────────────────────────────── Snake
class Snake : public GameBase {
    static const int C = 12, MAXC = 26 * 26;
    int W = 26, H = 19, X0 = 4, Y0 = 6;
    int16_t bx[MAXC], by[MAXC];
    int len = 0, dir = 0, nextDir = 0, fx = 0, fy = 0;
    int bonusX = -1, bonusY = -1, bonusLeft = 0;
    int step = 0, interval = 5;
    bool swiped = false;

    void layout() {
        W = (SCR_W - 8) / C;
        H = (SCR_H - 8) / C;
        X0 = (SCR_W - W * C) / 2;
        Y0 = (SCR_H - H * C) / 2;
    }
    bool wrap() const { return diff == 0; }
    bool onSnake(int x, int y, int from = 0) const {
        for (int i = from; i < len; i++) if (bx[i] == x && by[i] == y) return true;
        return false;
    }
    void placeFood() {
        do { fx = rnd(W); fy = rnd(H); } while (onSnake(fx, fy));
    }

protected:
    const char* title() override { return "Snake"; }
    const char* key() override { return "sn"; }
    const char* intro() override { return "Wischen oder tippen zum Lenken. Leicht: durch die Wände gehen."; }
    void newGame() override {
        layout();
        len = 4; dir = nextDir = 0;
        for (int i = 0; i < len; i++) { bx[i] = W / 3 - i; by[i] = H / 2; }
        const int iv[3] = {6, 4, 3};
        interval = iv[diff];
        step = 0; bonusX = -1;
        placeFood();
    }
    void playTick() override {
        if (bonusLeft > 0 && --bonusLeft == 0) bonusX = -1;
        if (++step < interval) return;
        step = 0;
        dir = nextDir;
        int nx = bx[0] + DX[dir], ny = by[0] + DY[dir];
        if (wrap()) { nx = (nx + W) % W; ny = (ny + H) % H; }
        bool hitWall = nx < 0 || ny < 0 || nx >= W || ny >= H;
        if (hitWall || (onSnake(nx, ny, 0) && !(nx == bx[len - 1] && ny == by[len - 1]))) {
            apps::beep(220, 300);
            char b[40];
            snprintf(b, sizeof b, "%d Punkte · Länge %d", score, len);
            gameOver("Spiel vorbei", b);
            return;
        }
        bool grow = (nx == fx && ny == fy);
        bool bonus = (nx == bonusX && ny == bonusY);
        if ((grow || bonus) && len < MAXC - 1) len++;
        for (int i = len - 1; i > 0; i--) { bx[i] = bx[i - 1]; by[i] = by[i - 1]; }
        bx[0] = nx; by[0] = ny;
        if (grow) {
            score += 10 + diff * 5;
            apps::beep(1400, 40);
            placeFood();
            const int minIv[3] = {3, 2, 2};
            if (score % 50 == 0 && interval > minIv[diff]) interval--;
            if (rnd(4) == 0 && bonusX < 0) {
                do { bonusX = rnd(W); bonusY = rnd(H); } while (onSnake(bonusX, bonusY) || (bonusX == fx && bonusY == fy));
                bonusLeft = 24 * 6;
            }
        }
        if (bonus) { score += 50; bonusX = -1; apps::beep(2200, 80); }
    }
    void drawGame(Gfx& g) override {
        g.gradientV(0, 0, SCR_W, SCR_H, rgb(16, 40, 30), rgb(6, 16, 14));
        // Spielfeld: Schachbrett in zwei Gruentoenen, Rand je nach Modus
        g.fillRoundRect(X0 - 3, Y0 - 3, W * C + 6, H * C + 6, 8, wrap() ? rgb(40, 90, 70) : rgb(90, 200, 140));
        g.fillRect(X0, Y0, W * C, H * C, rgb(22, 50, 36));
        for (int y = 0; y < H; y++) {
            if (!g.visible(X0, Y0 + y * C, W * C, C)) continue;
            for (int x = (y & 1); x < W; x += 2) g.fillRect(X0 + x * C, Y0 + y * C, C, C, rgb(27, 60, 43));
        }
        // Futter: Apfel mit Glanz und Blatt
        float pulse = 1 + 0.08f * sinf(core::now / 150.f);
        float ax = X0 + fx * C + C / 2.f, ay = Y0 + fy * C + C / 2.f + 0.5f;
        g.fillCircleA(ax + 1, ay + 2, 5.f, rgb(0, 0, 0), 80);
        g.fillCircle(ax, ay, 5.f * pulse, rgb(240, 60, 70));
        g.fillCircle(ax - 1.6f, ay - 1.6f, 1.6f, rgb(255, 170, 170));
        g.line(ax, ay - 4, ax + 2.5f, ay - 7, 1.8f, rgb(110, 220, 100));
        if (bonusX >= 0 && (bonusLeft > 48 || (bonusLeft / 4) % 2)) {
            float sx = X0 + bonusX * C + C / 2.f, sy = Y0 + bonusY * C + C / 2.f;
            float st[20];
            for (int k = 0; k < 10; k++) {
                float a = k * 0.6283f + core::now / 400.f, r = (k & 1) ? 2.6f : 6.4f;
                st[k * 2] = sx + sinf(a) * r; st[k * 2 + 1] = sy - cosf(a) * r;
            }
            g.fillPoly(st, 10, rgb(255, 214, 70));
        }
        // Schlange (Schwanz zuerst, Kopf oben drauf)
        for (int i = len - 1; i >= 0; i--) {
            int x = X0 + bx[i] * C, y = Y0 + by[i] * C;
            if (!g.visible(x - 2, y - 2, C + 4, C + 4)) continue;
            uint16_t c = lerp565(rgb(150, 255, 140), rgb(30, 150, 90), i, len);
            if (i > 0) {  // Verbindung zum Vorgaenger
                int px = X0 + bx[i - 1] * C, py = Y0 + by[i - 1] * C;
                if (abs(px - x) <= C && abs(py - y) <= C)
                    g.fillRect((x + px) / 2 + 2, (y + py) / 2 + 2, C - 4, C - 4, c);
            }
            int ins = i == 0 ? 0 : 1;
            g.fillRoundRect(x + ins, y + ins, C - 2 * ins, C - 2 * ins, 5, c);
        }
        float hx = X0 + bx[0] * C + C / 2.f, hy = Y0 + by[0] * C + C / 2.f;
        float ex = DY[dir] * 2.8f, ey = DX[dir] * 2.8f;
        for (int s = -1; s <= 1; s += 2) {
            float px = hx + s * ex + DX[dir] * 1.5f, py = hy + s * ey + DY[dir] * 1.5f;
            g.fillCircle(px, py, 2.2f, col::WHITE);
            g.fillCircle(px + DX[dir] * 0.8f, py + DY[dir] * 0.8f, 1.1f, col::BLACK);
        }
    }
    void touchGame(const TouchEv& e) override {
        if (e.type == TouchEv::DOWN) swiped = false;
        if (e.type == TouchEv::MOVE && !swiped) {
            int d = swipeDir(e);
            if (d >= 0 && (d + 2) % 4 != dir) { nextDir = d; swiped = true; }
        }
        if (e.type == TouchEv::TAP) {
            float hx = X0 + bx[0] * C + C / 2.f, hy = Y0 + by[0] * C + C / 2.f;
            int d;
            if (dir == 0 || dir == 2) d = e.y < hy ? 3 : 1;
            else d = e.x < hx ? 2 : 0;
            nextDir = d;
        }
    }

public:
    const char* name() override { return "Snake"; }
    bool portraitOK() override { return true; }
};
Snake snakeInst;

// ───────────────────────────────── TicTacToe
class TTT : public GameBase {
    int b[9];
    int turn = 1, winner = 0;
    int line[3] = {-1, -1, -1};
    uint32_t aiAt = 0;
    bool over = false;
    int starter = 1;

    bool vsAI() const { return opt == 0; }
    int CS() const { return isPortrait() ? 72 : 68; }
    int BX() const { return (SCR_W - 3 * CS()) / 2; }
    int BY() const { return isPortrait() ? 74 : (SCR_H - 3 * CS()) / 2; }

    int check(int* l) const {
        static const int L[8][3] = {{0, 1, 2}, {3, 4, 5}, {6, 7, 8}, {0, 3, 6}, {1, 4, 7}, {2, 5, 8}, {0, 4, 8}, {2, 4, 6}};
        for (auto& w : L)
            if (b[w[0]] && b[w[0]] == b[w[1]] && b[w[1]] == b[w[2]]) {
                if (l) memcpy(l, w, sizeof w);
                return b[w[0]];
            }
        for (int i = 0; i < 9; i++) if (!b[i]) return 0;
        return 3;
    }
    int minimax(int p, int depth) {
        int r = check(nullptr);
        if (r == 2) return 10 - depth;
        if (r == 1) return depth - 10;
        if (r == 3) return 0;
        int bestV = p == 2 ? -100 : 100;
        for (int i = 0; i < 9; i++)
            if (!b[i]) {
                b[i] = p;
                int v = minimax(3 - p, depth + 1);
                b[i] = 0;
                bestV = p == 2 ? (v > bestV ? v : bestV) : (v < bestV ? v : bestV);
            }
        return bestV;
    }
    int bestMove() {
        const int errPct[3] = {55, 18, 0};  // Leicht, Mittel, Unschlagbar
        int fr[9], n = 0;
        for (int i = 0; i < 9; i++) if (!b[i]) fr[n++] = i;
        if (n == 0) return -1;
        if (rnd(100) < errPct[diff]) return fr[rnd(n)];
        int bv = -100, bm = -1, ties[9], nt = 0;
        for (int k = 0; k < n; k++) {
            int i = fr[k];
            b[i] = 2;
            int v = minimax(1, 0);
            b[i] = 0;
            if (v > bv) { bv = v; nt = 0; }
            if (v == bv) ties[nt++] = i;
        }
        bm = nt ? ties[rnd(nt)] : fr[0];
        return bm;
    }
    void finish() {
        int r = check(line);
        if (!r) return;
        over = true;
        winner = r;
        apps::beep(r == 1 ? 1800 : 600, 150);
        const char* t;
        if (r == 3) t = "Unentschieden";
        else if (vsAI()) t = r == 1 ? "Du gewinnst!" : "Der Computer gewinnt";
        else t = r == 1 ? "X gewinnt!" : "O gewinnt!";
        gameOver(t, nullptr);
    }
    void drawX(Gfx& g, float cx, float cy, float s, uint16_t c) {
        g.line(cx - s, cy - s, cx + s, cy + s, s * 0.42f, c);
        g.line(cx + s, cy - s, cx - s, cy + s, s * 0.42f, c);
    }

protected:
    const char* title() override { return "TicTacToe"; }
    const char* key() override { return "tt"; }
    bool hasBest() override { return false; }
    bool showScore() override { return false; }
    int optRows() override { return 2; }
    const char* optLabel(int r) override { return r == 0 ? "Gegner" : "Stärke des Computers"; }
    int optCount(int r) override { return r == 0 ? 2 : 3; }
    const char* optItem(int r, int i) override {
        static const char* A[2] = {"Computer", "2 Spieler"};
        static const char* D[3] = {"Leicht", "Mittel", "Profi"};
        return r == 0 ? A[i] : D[i];
    }
    bool optEnabled(int r) override { return r == 0 || vsAI(); }
    bool playAnimated() override { return aiAt != 0; }
    void newGame() override {
        memset(b, 0, sizeof b);
        winner = 0; over = false; line[0] = -1; aiAt = 0;
        starter = 3 - starter;  // abwechselnd beginnen
        turn = starter;
        if (vsAI() && turn == 2) aiAt = core::now + 600;
    }
    void playTick() override {
        if (aiAt && core::now >= aiAt) {
            aiAt = 0;
            int m = bestMove();
            if (m >= 0) { b[m] = 2; apps::beep(900, 20); finish(); if (!over) turn = 1; }
            core::invalidate();
        }
    }
    void drawGame(Gfx& g) override {
        int cs = CS(), bx = BX(), by = BY(), S = cs * 3;
        ui::glass(g, bx - 8, by - 8, S + 16, S + 16, 18, 190);
        for (int i = 1; i < 3; i++) {
            g.fillRoundRectA(bx + i * cs - 2, by + 8, 4, S - 16, 2, col::WHITE, 70);
            g.fillRoundRectA(bx + 8, by + i * cs - 2, S - 16, 4, 2, col::WHITE, 70);
        }
        const uint16_t XC = rgb(98, 160, 255), OC = rgb(255, 170, 70);
        for (int i = 0; i < 9; i++) {
            float cx = bx + (i % 3) * cs + cs / 2.f, cy = by + (i / 3) * cs + cs / 2.f;
            if (!g.visible((int)cx - 30, (int)cy - 30, 60, 60)) continue;
            bool win = over && winner != 3 && (i == line[0] || i == line[1] || i == line[2]);
            if (b[i] == 1) {
                drawX(g, cx + 1, cy + 2, 16, rgb(0, 0, 0));
                drawX(g, cx, cy, 16, win ? col::WHITE : XC);
            } else if (b[i] == 2) {
                g.ring(cx + 1, cy + 2, 18, 6.5f, rgb(0, 0, 0));
                g.ring(cx, cy, 18, 6.5f, win ? col::WHITE : OC);
            }
        }
        if (over && winner != 3) {
            float x0 = bx + (line[0] % 3) * cs + cs / 2.f, y0 = by + (line[0] / 3) * cs + cs / 2.f;
            float x1 = bx + (line[2] % 3) * cs + cs / 2.f, y1 = by + (line[2] / 3) * cs + cs / 2.f;
            g.line(x0, y0, x1, y1, 6, col::GOOD);
        }
        if (over || state == MENU) return;
        // dezente Anzeige, wer dran ist
        float ix, iy;
        if (isPortrait()) { ix = SCR_W / 2.f - 30; iy = 44; }
        else { ix = bx / 2.f; iy = SCR_H / 2.f - 10; }
        if (turn == 1) drawX(g, ix, iy, 8, XC);
        else g.ring(ix, iy, 9, 3.5f, OC);
        const char* who = (vsAI() && turn == 2) ? "denkt …" : "ist dran";
        if (isPortrait()) ui::shadowText(g, (int)ix + 16, (int)iy - 8, who, F_BODY, col::TEXT);
        else ui::shadowText(g, (int)ix, (int)iy + 16, who, F_SMALL, col::MUTE, AL_CENTER);
    }
    void touchGame(const TouchEv& e) override {
        if (e.type != TouchEv::TAP || over || aiAt) return;
        int cs = CS(), bx = BX(), by = BY();
        if (e.x < bx || e.x >= bx + 3 * cs || e.y < by || e.y >= by + 3 * cs) return;
        int i = (e.y - by) / cs * 3 + (e.x - bx) / cs;
        if (b[i]) return;
        b[i] = turn;
        apps::beep(1500, 20);
        finish();
        if (!over) {
            turn = 3 - turn;
            if (vsAI() && turn == 2) aiAt = core::now + 450;
        }
        core::invalidate();
    }

public:
    const char* name() override { return "TicTacToe"; }
    bool portraitOK() override { return true; }
    int bgDim() override { return 2; }
};
TTT tttInst;

// ───────────────────────────────── Quiz
struct Q { const char* q; const char* a[4]; uint8_t ok; };
const char* CATS[5] = {"3D-Druck", "Technik", "Allgemein", "Tiere", "Wissen"};
const Q QS[5][6] = {
    {{"Welches Material wird beim FDM-Druck am häufigsten benutzt?", {"PLA", "Beton", "Glas", "Papier"}, 0},
     {"Wofür steht die Abkürzung FDM?", {"Fast Data Mode", "Final Draft Model", "Fused Deposition Modeling", "Flex Druck Material"}, 2},
     {"Wie groß ist eine typische Standard-Düse?", {"4 mm", "0,4 mm", "40 mm", "14 mm"}, 1},
     {"Was ist ein „Brim“ beim 3D-Druck?", {"Rand für bessere Haftung", "Ein Druckfehler", "Die Düse", "Ein Filament-Typ"}, 0},
     {"Welche Düsentemperatur passt etwa für PLA?", {"60 °C", "1000 °C", "500 °C", "200 °C"}, 3},
     {"Wie nennt man die Software, die Modelle in Schichten zerlegt?", {"Slicer", "Compiler", "Browser", "Treiber"}, 0}},
    {{"Was misst man in Ohm?", {"Widerstand", "Spannung", "Leistung", "Frequenz"}, 0},
     {"Wofür steht WLAN?", {"Wireless LAN", "Wired Local Net", "World Link Area", "Web Local Access"}, 0},
     {"Welches Bauteil speichert Daten dauerhaft?", {"RAM", "Cache", "SSD", "Register"}, 2},
     {"Was bedeutet CPU?", {"Central Processing Unit", "Computer Power Unit", "Central Power Use", "Core Process Utility"}, 0},
     {"Welche Einheit misst Stromstärke?", {"Volt", "Watt", "Ampere", "Ohm"}, 2},
     {"Wie viele Bits hat ein Byte?", {"4", "8", "16", "10"}, 1}},
    {{"Wie viele Kontinente gibt es üblicherweise?", {"5", "6", "7", "8"}, 2},
     {"Welches ist das größte Säugetier der Welt?", {"Elefant", "Blauwal", "Giraffe", "Nashorn"}, 1},
     {"In welchem Land steht der Eiffelturm?", {"Italien", "Spanien", "Frankreich", "Deutschland"}, 2},
     {"Wie viele Tage hat ein Schaltjahr?", {"364", "365", "366", "367"}, 2},
     {"Welcher Planet ist der Sonne am nächsten?", {"Merkur", "Venus", "Erde", "Mars"}, 0},
     {"An welchem Fluss liegt Jülich?", {"Rhein", "Rur", "Mosel", "Ruhr"}, 1}},
    {{"Wie viele Beine hat eine Spinne?", {"6", "8", "10", "12"}, 1},
     {"Welches Tier ist das schnellste Landtier?", {"Löwe", "Gepard", "Pferd", "Strauß"}, 1},
     {"Was fressen Pandas hauptsächlich?", {"Fleisch", "Fisch", "Bambus", "Beeren"}, 2},
     {"Wie nennt man eine Gruppe von Wölfen?", {"Rudel", "Herde", "Schwarm", "Kolonie"}, 0},
     {"Welches Tier kann seine Farbe wechseln?", {"Frosch", "Chamäleon", "Eidechse", "Salamander"}, 1},
     {"Wie viele Stunden schläft eine Katze ungefähr am Tag?", {"4", "8", "15", "22"}, 2}},
    {{"Welches Element hat das Symbol O?", {"Gold", "Sauerstoff", "Eisen", "Silber"}, 1},
     {"Was misst ein Thermometer?", {"Druck", "Temperatur", "Feuchtigkeit", "Gewicht"}, 1},
     {"Wie viele Knochen hat ein Erwachsener etwa?", {"106", "206", "306", "406"}, 1},
     {"Was ist H₂O?", {"Sauerstoff", "Wasserstoff", "Wasser", "Salz"}, 2},
     {"Welche Kraft zieht Dinge zur Erde?", {"Magnetismus", "Reibung", "Gravitation", "Spannung"}, 2},
     {"Wie schnell ist das Licht ungefähr?", {"300 km/s", "300.000 km/s", "3 Mio. km/s", "30 km/s"}, 1}},
};

class Quiz : public GameBase {
    int idx = 0, right = 0, picked = -1;  // picked: -1 offen, -2 Zeit abgelaufen
    uint8_t oc[6], oi[6];                 // Kategorie und Frage je Runde
    uint32_t pickedAt = 0, qStart = 0;
    std::vector<std::string> qLines;
    std::vector<std::string> aLines[4];

    uint32_t limit() const { const uint32_t L[3] = {0, 20000, 10000}; return L[diff]; }
    const Q& cur() const { return QS[oc[idx]][oi[idx]]; }
    void prep() {
        qLines = wrapLines(cur().q, SCR_W - 60, F_MED, 3);
        for (int i = 0; i < 4; i++) aLines[i] = wrapLines(cur().a[i], 134, F_BODYB, 2);
        qStart = core::now;
    }
    void choose(int i) {
        picked = i;
        pickedAt = core::now;
        bool ok = i == cur().ok;
        if (ok) { right++; score = right; }
        apps::beep(ok ? 1800 : 300, ok ? 90 : 200);
    }
    static void ansRect(int i, int& x, int& y, int& w, int& h) {
        w = 148; h = 62;
        x = 8 + (i % 2) * 156;
        y = 104 + (i / 2) * 68;
    }

protected:
    const char* title() override { return "Quiz"; }
    const char* key() override { return "qz"; }
    bool hasBest() override { return false; }
    bool showScore() override { return false; }
    int optRows() override { return 2; }
    const char* optLabel(int r) override { return r == 0 ? "Kategorie" : "Zeit pro Frage"; }
    int optCount(int r) override { return r == 0 ? 6 : 3; }
    const char* optItem(int r, int i) override {
        static const char* D[3] = {"Ohne Limit", "20 Sek.", "10 Sek."};
        if (r == 1) return D[i];
        return i < 5 ? CATS[i] : "Gemischt";
    }
    bool playAnimated() override { return picked != -1 || limit() > 0; }
    void newGame() override {
        idx = 0; right = 0; picked = -1;
        if (opt < 5) {
            int ord[6];
            for (int i = 0; i < 6; i++) ord[i] = i;
            for (int i = 5; i > 0; i--) { int j = rnd(i + 1); int t = ord[i]; ord[i] = ord[j]; ord[j] = t; }
            for (int i = 0; i < 6; i++) { oc[i] = (uint8_t)opt; oi[i] = (uint8_t)ord[i]; }
        } else {
            int all[30];
            for (int i = 0; i < 30; i++) all[i] = i;
            for (int i = 0; i < 6; i++) {
                int j = i + rnd(30 - i);
                int t = all[i]; all[i] = all[j]; all[j] = t;
                oc[i] = (uint8_t)(all[i] / 6); oi[i] = (uint8_t)(all[i] % 6);
            }
        }
        prep();
    }
    void playTick() override {
        if (picked == -1 && limit() && core::now - qStart > limit()) {
            picked = -2; pickedAt = core::now;
            apps::beep(300, 200);
        }
        if (picked != -1 && core::now - pickedAt > 1400) {
            picked = -1;
            if (++idx >= 6) {
                idx = 5;
                char b[32];
                snprintf(b, sizeof b, "%d von 6 richtig", right);
                gameOver(right >= 5 ? "Ausgezeichnet!" : right >= 3 ? "Gut gemacht!" : "Weiter üben!", b);
            } else prep();
            core::invalidate();
        }
    }
    void drawGame(Gfx& g) override {
        // Fortschritt
        for (int i = 0; i < 6; i++) {
            int x = 44 + i * 45;
            uint16_t c = i < idx ? col::ACCENT : (i == idx ? col::WHITE : rgb(60, 70, 100));
            g.fillRoundRectA(x, 8, 40, 5, 2, c, i <= idx ? 255 : 160);
        }
        if (limit() && picked == -1) {
            uint32_t el = core::now - qStart;
            float f = el >= limit() ? 0 : 1.f - (float)el / limit();
            int w = (int)(266 * f);
            uint16_t c = f > 0.3f ? col::GOOD : col::BAD;
            g.fillRoundRectA(44, 18, 266, 4, 2, rgb(0, 0, 0), 120);
            if (w > 0) g.fillRoundRect(44, 18, w, 4, 2, c);
        }
        int y = 30 + (3 - (int)qLines.size()) * 10;
        for (auto& l : qLines) { ui::shadowText(g, SCR_W / 2, y, l.c_str(), F_MED, col::TEXT, AL_CENTER); y += 21; }
        const Q& q = cur();
        for (int i = 0; i < 4; i++) {
            int x, by, w, h;
            ansRect(i, x, by, w, h);
            if (!g.visible(x, by, w, h)) continue;
            if (picked != -1 && i == q.ok) g.gradRoundRect(x, by, w, h, 12, rgb(70, 220, 130), rgb(30, 160, 90));
            else if (picked == i) g.gradRoundRect(x, by, w, h, 12, rgb(255, 100, 110), rgb(200, 50, 70));
            else ui::glass(g, x, by, w, h, 12, 200);
            auto& ls = aLines[i];
            int ty = by + (ls.size() == 1 ? 22 : 13);
            for (auto& l : ls) { g.text(x + w / 2, ty, l, F_BODYB, col::TEXT, AL_CENTER); ty += 18; }
        }
    }
    void touchGame(const TouchEv& e) override {
        if (e.type != TouchEv::TAP || picked != -1) return;
        for (int i = 0; i < 4; i++) {
            int x, y, w, h;
            ansRect(i, x, y, w, h);
            if (hit(e, x, y, w, h)) { choose(i); core::invalidate(); return; }
        }
    }

public:
    const char* name() override { return "Quiz"; }
    int bgDim() override { return 2; }
};
Quiz quizInst;
}  // namespace

App* apps::snake() { return &snakeInst; }
App* apps::ttt() { return &tttInst; }
App* apps::quiz() { return &quizInst; }
