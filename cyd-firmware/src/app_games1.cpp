// Snake, TicTacToe und Quiz
#include "game_common.h"
#include <math.h>
#include <string.h>

using namespace game;

namespace {

// ───────────────────────────────── Snake
class Snake : public App {
    static const int C = 12, W = 26, H = 16, X0 = 4, Y0 = 42;
    int bx[W * H], by[W * H];
    int len = 0, dir = 0, nextDir = 0, fx = 0, fy = 0, score = 0, best = 0;
    int bonusX = -1, bonusY = -1, bonusLeft = 0;
    int step = 0, interval = 5;
    int mode = 0;  // 0 bereit, 1 laeuft, 2 vorbei
    bool swiped = false;

    bool onSnake(int x, int y, int from = 0) const {
        for (int i = from; i < len; i++) if (bx[i] == x && by[i] == y) return true;
        return false;
    }
    void placeFood() {
        do { fx = rnd(W); fy = rnd(H); } while (onSnake(fx, fy));
    }
    void reset() {
        len = 4; dir = nextDir = 0;
        for (int i = 0; i < len; i++) { bx[i] = 8 - i; by[i] = H / 2; }
        score = 0; interval = 5; step = 0; bonusX = -1;
        placeFood();
    }

public:
    const char* name() override { return "Snake"; }
    void enter() override { best = loadBest("snbest"); reset(); mode = 0; }
    bool animated() override { return true; }
    void tick() override {
        if (mode != 1) return;
        if (bonusLeft > 0 && --bonusLeft == 0) bonusX = -1;
        if (++step < interval) return;
        step = 0;
        dir = nextDir;
        int nx = bx[0] + DX[dir], ny = by[0] + DY[dir];
        if (nx < 0 || ny < 0 || nx >= W || ny >= H || onSnake(nx, ny, 0)) {
            if (!(nx == bx[len - 1] && ny == by[len - 1])) {
                mode = 2;
                apps::beep(220, 300);
                if (score > best) { best = score; saveBest("snbest", best); }
                return;
            }
        }
        bool grow = (nx == fx && ny == fy);
        bool bonus = (nx == bonusX && ny == bonusY);
        if (grow || bonus) {
            if (len < W * H - 1) len++;
        }
        for (int i = len - 1; i > 0; i--) { bx[i] = bx[i - 1]; by[i] = by[i - 1]; }
        bx[0] = nx; by[0] = ny;
        if (grow) {
            score += 10;
            apps::beep(1400, 40);
            placeFood();
            if (score % 50 == 0 && interval > 2) interval--;
            if (rnd(4) == 0 && bonusX < 0) {
                do { bonusX = rnd(W); bonusY = rnd(H); } while (onSnake(bonusX, bonusY) || (bonusX == fx && bonusY == fy));
                bonusLeft = 24 * 6;
            }
        }
        if (bonus) { score += 50; bonusX = -1; apps::beep(2200, 80); }
    }
    void draw(Gfx& g) override {
        game::header(g, "Snake", score, best);
        // Spielfeld mit dezentem Schachbrett
        g.fillRoundRect(X0 - 2, Y0 - 2, W * C + 4, H * C + 4, 6, rgb(18, 34, 26));
        for (int y = 0; y < H; y++) {
            if (!g.visible(X0, Y0 + y * C, W * C, C)) continue;
            for (int x = (y & 1); x < W; x += 2) g.fillRect(X0 + x * C, Y0 + y * C, C, C, rgb(22, 42, 32));
        }
        // Futter
        float pulse = 1 + 0.12f * sinf(core::now / 150.f);
        g.fillCircle(X0 + fx * C + C / 2.f, Y0 + fy * C + C / 2.f + 0.5f, 4.6f * pulse, rgb(255, 72, 72));
        g.line(X0 + fx * C + C / 2.f, Y0 + fy * C + 1.5f, X0 + fx * C + C / 2.f + 2, Y0 + fy * C - 1.f, 1.6f, rgb(90, 200, 90));
        if (bonusX >= 0 && (bonusLeft > 48 || (bonusLeft / 4) % 2))
            g.fillCircle(X0 + bonusX * C + C / 2.f, Y0 + bonusY * C + C / 2.f, 5.2f, rgb(255, 210, 60));
        // Schlange (Kopf zuletzt)
        for (int i = len - 1; i >= 0; i--) {
            int x = X0 + bx[i] * C, y = Y0 + by[i] * C;
            if (!g.visible(x - 1, y - 1, C + 2, C + 2)) continue;
            uint16_t c = lerp565(rgb(120, 240, 120), rgb(30, 140, 70), i, len);
            g.fillRoundRect(x + 1, y + 1, C - 2, C - 2, 4, c);
            if (i > 0) {  // Verbindung zum Vorgaenger
                int px = X0 + bx[i - 1] * C, py = Y0 + by[i - 1] * C;
                if (abs(px - x) <= C && abs(py - y) <= C)
                    g.fillRect((x + px) / 2 + 2, (y + py) / 2 + 2, C - 4, C - 4, c);
            }
        }
        // Augen
        float hx = X0 + bx[0] * C + C / 2.f, hy = Y0 + by[0] * C + C / 2.f;
        float ex = DY[dir] * 2.6f, ey = DX[dir] * 2.6f;
        g.fillCircle(hx + ex + DX[dir] * 1.5f, hy + ey + DY[dir] * 1.5f, 1.8f, col::WHITE);
        g.fillCircle(hx - ex + DX[dir] * 1.5f, hy - ey + DY[dir] * 1.5f, 1.8f, col::WHITE);
        if (mode == 0) overlay(g, "Snake", "Wischen oder tippen zum Lenken", "Start");
        if (mode == 2) {
            char b[40];
            snprintf(b, sizeof b, "%d Punkte%s", score, score >= best && score > 0 ? " – neuer Rekord!" : "");
            overlay(g, "Spiel vorbei", b, "Nochmal");
        }
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (mode != 1) {
            if (overlayHit(e)) { if (mode == 2) reset(); mode = 1; }
            return;
        }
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
};
Snake snakeInst;

// ───────────────────────────────── TicTacToe
class TTT : public App {
    int b[9];
    int turn = 1, winner = 0, mode = 0;  // mode 0 = gegen KI, 1 = zu zweit
    int line[3] = {-1, -1, -1};
    int wins[3] = {0, 0, 0};  // X, O, unentschieden
    uint32_t aiAt = 0;
    bool over = false;
    static const int CS = 62, BX = 14, BY = 44;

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
        int best = p == 2 ? -100 : 100;
        for (int i = 0; i < 9; i++)
            if (!b[i]) {
                b[i] = p;
                int v = minimax(3 - p, depth + 1);
                b[i] = 0;
                best = p == 2 ? (v > best ? v : best) : (v < best ? v : best);
            }
        return best;
    }
    int bestMove() {
        // kleine Fehlerquote, damit man auch mal gewinnen kann
        if (rnd(100) < 15) {
            int free[9], n = 0;
            for (int i = 0; i < 9; i++) if (!b[i]) free[n++] = i;
            if (n) return free[rnd(n)];
        }
        int bv = -100, bm = -1;
        for (int i = 0; i < 9; i++)
            if (!b[i]) {
                b[i] = 2;
                int v = minimax(1, 0);
                b[i] = 0;
                if (v > bv) { bv = v; bm = i; }
            }
        return bm;
    }
    void finish() {
        int r = check(line);
        if (r) {
            over = true;
            winner = r;
            wins[r == 3 ? 2 : r - 1]++;
            apps::beep(r == 1 ? 1800 : 600, 150);
        }
    }
    void newGame() {
        memset(b, 0, sizeof b);
        turn = 1; winner = 0; over = false; line[0] = -1; aiAt = 0;
    }

public:
    const char* name() override { return "TicTacToe"; }
    void enter() override { newGame(); }
    bool animated() override { return aiAt != 0; }
    void tick() override {
        if (aiAt && core::now >= aiAt) {
            aiAt = 0;
            int m = bestMove();
            if (m >= 0) { b[m] = 2; apps::beep(900, 20); finish(); if (!over) turn = 1; }
            core::invalidate();
        }
    }
    void draw(Gfx& g) override {
        ui::header(g, "TicTacToe");
        g.fillRoundRect(BX - 4, BY - 4, CS * 3 + 8, CS * 3 + 8, 12, col::CARD);
        for (int i = 1; i < 3; i++) {
            g.fillRoundRect(BX + i * CS - 2, BY + 6, 4, CS * 3 - 12, 2, col::LINE);
            g.fillRoundRect(BX + 6, BY + i * CS - 2, CS * 3 - 12, 4, 2, col::LINE);
        }
        for (int i = 0; i < 9; i++) {
            float cx = BX + (i % 3) * CS + CS / 2.f, cy = BY + (i / 3) * CS + CS / 2.f;
            bool win = over && winner != 3 && (i == line[0] || i == line[1] || i == line[2]);
            if (b[i] == 1) {
                uint16_t c = win ? col::WHITE : col::ACCENT;
                g.line(cx - 16, cy - 16, cx + 16, cy + 16, 7, c);
                g.line(cx + 16, cy - 16, cx - 16, cy + 16, 7, c);
            } else if (b[i] == 2) {
                g.ring(cx, cy, 18, 6.5f, win ? col::WHITE : col::WARN);
            }
        }
        if (over && winner != 3) {
            float x0 = BX + (line[0] % 3) * CS + CS / 2.f, y0 = BY + (line[0] / 3) * CS + CS / 2.f;
            float x1 = BX + (line[2] % 3) * CS + CS / 2.f, y1 = BY + (line[2] / 3) * CS + CS / 2.f;
            g.line(x0, y0, x1, y1, 5, col::GOOD);
        }
        // rechte Seite
        int rx = 218;
        ui::pill(g, rx, 46, 44, 24, "KI", mode == 0);
        ui::pill(g, rx + 48, 46, 50, 24, "2 Sp.", mode == 1);
        const char* st;
        if (over) st = winner == 3 ? "Unentschieden" : (winner == 1 ? (mode == 0 ? "Du gewinnst!" : "X gewinnt!") : (mode == 0 ? "KI gewinnt" : "O gewinnt!"));
        else st = turn == 1 ? (mode == 0 ? "Du bist dran" : "X ist dran") : (mode == 0 ? "KI denkt ..." : "O ist dran");
        g.textFit(rx, 84, st, 98, F_BODYB, over ? col::GOOD : col::TEXT);
        char s[24];
        snprintf(s, sizeof s, "%d", wins[0]);
        g.text(rx, 112, mode == 0 ? "Du (X)" : "X", F_SMALL, col::MUTE);
        g.text(rx + 96, 110, s, F_MED, col::ACCENT, AL_RIGHT);
        snprintf(s, sizeof s, "%d", wins[1]);
        g.text(rx, 134, mode == 0 ? "KI (O)" : "O", F_SMALL, col::MUTE);
        g.text(rx + 96, 132, s, F_MED, col::WARN, AL_RIGHT);
        snprintf(s, sizeof s, "%d", wins[2]);
        g.text(rx, 156, "Remis", F_SMALL, col::MUTE);
        g.text(rx + 96, 154, s, F_MED, col::TEXT, AL_RIGHT);
        ui::button(g, rx, 188, 98, 36, "Neues Spiel", col::ACCENT, col::WHITE, F_BODYB);
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type != TouchEv::TAP) return;
        if (hit(e, 218, 44, 44, 28)) { mode = 0; newGame(); }
        else if (hit(e, 266, 44, 50, 28)) { mode = 1; newGame(); }
        else if (hit(e, 218, 186, 100, 40)) newGame();
        else if (!over && !aiAt && e.x >= BX && e.x < BX + 3 * CS && e.y >= BY && e.y < BY + 3 * CS) {
            int i = (e.y - BY) / CS * 3 + (e.x - BX) / CS;
            if (!b[i]) {
                b[i] = turn;
                apps::beep(1500, 20);
                finish();
                if (!over) {
                    turn = 3 - turn;
                    if (mode == 0 && turn == 2) aiAt = core::now + 450;
                }
            }
        }
        core::invalidate();
    }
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

class Quiz : public App {
    int view = 0;  // 0 Kategorie, 1 Frage, 2 Ergebnis
    int cat = 0, idx = 0, score = 0, picked = -1;
    int order[6];
    uint32_t pickedAt = 0;
    std::vector<std::string> qLines;

    void startCat(int c) {
        cat = c; idx = 0; score = 0; picked = -1; view = 1;
        for (int i = 0; i < 6; i++) order[i] = i;
        for (int i = 5; i > 0; i--) { int j = rnd(i + 1); int t = order[i]; order[i] = order[j]; order[j] = t; }
        prep();
    }
    void prep() { qLines = wrapLines(QS[cat][order[idx]].q, SCR_W - 40, F_MED, 3); }

public:
    const char* name() override { return "Quiz"; }
    void enter() override { view = 0; }
    bool animated() override { return picked >= 0; }
    void tick() override {
        if (picked >= 0 && core::now - pickedAt > 1300) {
            picked = -1;
            if (++idx >= 6) view = 2;
            else prep();
            core::invalidate();
        }
    }
    void draw(Gfx& g) override {
        ui::header(g, view == 0 ? "Quiz" : CATS[cat]);
        if (view == 0) {
            g.text(SCR_W / 2, 46, "Wähle eine Kategorie", F_BODY, col::MUTE, AL_CENTER);
            const uint16_t cc[5] = {rgb(255, 140, 90), rgb(82, 140, 255), rgb(52, 208, 120), rgb(255, 196, 64), rgb(170, 120, 255)};
            for (int i = 0; i < 5; i++) {
                int x = 12 + (i % 2) * 152, y = 70 + (i / 2) * 54;
                if (i == 4) x = 12 + 76;
                g.gradRoundRect(x, y, 144, 46, 10, cc[i], lerp565(cc[i], col::BLACK, 1, 3));
                g.text(x + 72, y + 14, CATS[i], F_MED, col::WHITE, AL_CENTER);
            }
            return;
        }
        if (view == 2) {
            char b[32];
            snprintf(b, sizeof b, "%d von 6 richtig", score);
            g.text(SCR_W / 2, 70, score >= 5 ? "Ausgezeichnet!" : score >= 3 ? "Gut gemacht!" : "Weiter üben!", F_TITLE, col::TEXT, AL_CENTER);
            g.text(SCR_W / 2, 104, b, F_MED, col::ACCENT, AL_CENTER);
            for (int i = 0; i < 6; i++) g.fillCircle(SCR_W / 2 - 50 + i * 20.f, 140, 6, i < score ? col::GOOD : col::CARD2);
            ui::button(g, 30, 176, 125, 40, "Nochmal", col::ACCENT, col::WHITE, F_BODYB);
            ui::button(g, 165, 176, 125, 40, "Kategorien", col::CARD2, col::TEXT, F_BODYB);
            return;
        }
        const Q& q = QS[cat][order[idx]];
        // Fortschritt
        for (int i = 0; i < 6; i++) g.fillRoundRect(14 + i * 50, 42, 44, 4, 2, i < idx ? col::ACCENT : (i == idx ? col::TEXT : col::CARD2));
        int y = 54;
        for (auto& l : qLines) { g.text(SCR_W / 2, y, l, F_MED, col::TEXT, AL_CENTER); y += 20; }
        for (int i = 0; i < 4; i++) {
            int x = 12 + (i % 2) * 152, by = 124 + (i / 2) * 54;
            uint16_t bg = col::CARD2;
            if (picked >= 0) {
                if (i == q.ok) bg = col::GOOD;
                else if (i == picked) bg = col::BAD;
            }
            g.fillRoundRect(x, by, 144, 46, 10, bg);
            auto ls = wrapLines(q.a[i], 132, F_BODYB, 2);
            int ty = by + (ls.size() == 1 ? 15 : 6);
            for (auto& l : ls) { g.text(x + 72, ty, l, F_BODYB, col::TEXT, AL_CENTER); ty += 17; }
        }
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) {
            if (view == 0) core::home();
            else { view = 0; picked = -1; core::invalidate(); }
            return;
        }
        if (e.type != TouchEv::TAP) return;
        if (view == 0) {
            for (int i = 0; i < 5; i++) {
                int x = 12 + (i % 2) * 152, y = 70 + (i / 2) * 54;
                if (i == 4) x = 12 + 76;
                if (hit(e, x, y, 144, 46)) startCat(i);
            }
        } else if (view == 2) {
            if (e.y > 170 && e.x < 160) startCat(cat);
            else if (e.y > 170) view = 0;
        } else if (picked < 0) {
            for (int i = 0; i < 4; i++) {
                int x = 12 + (i % 2) * 152, by = 124 + (i / 2) * 54;
                if (hit(e, x, by, 144, 46)) {
                    picked = i;
                    pickedAt = core::now;
                    bool ok = i == QS[cat][order[idx]].ok;
                    if (ok) score++;
                    apps::beep(ok ? 1800 : 300, ok ? 90 : 200);
                }
            }
        }
        core::invalidate();
    }
};
Quiz quizInst;
}  // namespace

App* apps::snake() { return &snakeInst; }
App* apps::ttt() { return &tttInst; }
App* apps::quiz() { return &quizInst; }
