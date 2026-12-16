// Rechner und Bilder-Galerie
#include "apps.h"
#include "plat.h"
#include "photos.h"
#include "jpeg.h"
#include "perso.h"
#include "store.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

// ───────────────────────────────── Rechner
class Calc : public App {
    std::string cur = "0", hist;
    double acc = 0;
    char op = 0;
    bool fresh = true;
    int pressed = -1;
    uint32_t pressedAt = 0;

    const char* K[4][5] = {{"7", "8", "9", "÷", "C"}, {"4", "5", "6", "×", "⌫"}, {"1", "2", "3", "−", "%"}, {"0", ",", "±", "+", "="}};

    static std::string fmt(double v) {
        if (isnan(v) || isinf(v)) return "Fehler";
        char b[32];
        if (fabs(v) >= 1e12 || (fabs(v) < 1e-6 && v != 0)) snprintf(b, sizeof b, "%.6g", v);
        else {
            snprintf(b, sizeof b, "%.10f", v);
            char* p = b + strlen(b) - 1;
            while (*p == '0') *p-- = 0;
            if (*p == '.') *p = 0;
        }
        std::string s = b;
        for (auto& c : s) if (c == '.') c = ',';
        if (s == "-0") s = "0";
        return s;
    }
    double val() const {
        std::string s = cur;
        for (auto& c : s) if (c == ',') c = '.';
        return atof(s.c_str());
    }
    double apply(double a, double b, char o) {
        switch (o) {
            case '+': return a + b;
            case '-': return a - b;
            case '*': return a * b;
            case '/': return b == 0 ? NAN : a / b;
        }
        return b;
    }
    static const char* opSym(char o) { return o == '+' ? "+" : o == '-' ? "−" : o == '*' ? "×" : "÷"; }

    void press(int r, int c) {
        std::string k = K[r][c];
        if (cur == "Fehler" && k != "C") cur = "0";
        if ((k[0] >= '0' && k[0] <= '9')) {
            if (fresh || cur == "0") cur = k;
            else if (cur.size() < 14) cur += k;
            fresh = false;
        } else if (k == ",") {
            if (fresh) { cur = "0,"; fresh = false; }
            else if (cur.find(',') == std::string::npos) cur += ",";
        } else if (k == "C") {
            cur = "0"; acc = 0; op = 0; hist.clear(); fresh = true;
        } else if (k == "⌫") {
            if (!fresh && cur.size() > 1) cur.pop_back();
            else cur = "0";
            if (cur == "-") cur = "0";
        } else if (k == "±") {
            if (cur != "0") cur = cur[0] == '-' ? cur.substr(1) : "-" + cur;
        } else if (k == "%") {
            double v = val() / 100.0;
            if (op == '+' || op == '-') v = acc * v;
            cur = fmt(v);
            fresh = true;
        } else if (k == "=") {
            if (op) {
                hist = fmt(acc) + " " + opSym(op) + " " + cur + " =";
                cur = fmt(apply(acc, val(), op));
                op = 0;
            }
            fresh = true;
        } else {
            char o = k == "+" ? '+' : k == "−" ? '-' : k == "×" ? '*' : '/';
            if (op && !fresh) cur = fmt(apply(acc, val(), op));
            acc = val();
            op = o;
            hist = cur + " " + opSym(o);
            fresh = true;
        }
    }

public:
    const char* name() override { return "Rechner"; }
    bool portraitOK() override { return true; }
    bool animated() override { return pressed >= 0 && core::now - pressedAt < 200; }
    int keysY() const { return isPortrait() ? 116 : 102; }
    int kW() const { return (SCR_W - 20 - 16) / 5; }
    int kH() const { return isPortrait() ? 47 : 31; }
    void draw(Gfx& g) override {
        ui::header(g, "Rechner");
        int dh = isPortrait() ? 66 : 54;
        ui::card(g, 10, 42, SCR_W - 20, dh, col::CARD, 10);
        g.textFit(SCR_W - 22, 46, hist.c_str(), SCR_W - 40, F_SMALL, col::MUTE, AL_RIGHT);
        const Font& f = textWidth(cur, F_LARGE) < SCR_W - 40 ? F_LARGE : F_TITLE;
        g.text(SCR_W - 22, 42 + dh - f.lineH - 2, cur, f, col::TEXT, AL_RIGHT);
        int kw = kW(), kh = kH();
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 5; c++) {
                int x = 10 + c * (kw + 4), y = keysY() + r * (kh + 3);
                std::string k = K[r][c];
                uint16_t bg = col::CARD2;
                if (c == 3) bg = (op && opSym(op) == k && fresh) ? col::WHITE : col::ACCENT;
                if (k == "=") bg = col::GOOD;
                if (c == 4 && r < 3) bg = col::CARD;
                if (pressed == r * 5 + c && core::now - pressedAt < 200) bg = lerp565(bg, col::WHITE, 1, 3);
                uint16_t fg = (c == 3 && bg == col::WHITE) ? col::ACCENT : col::TEXT;
                if (k == "⌫") {
                    ui::button(g, x, y, kw, kh, "", bg, fg, F_MED);
                    float cx = x + kw / 2.f, cy = y + kh / 2.f;
                    g.line(cx - 8, cy, cx + 7, cy, 2.2f, fg);
                    g.line(cx - 8, cy, cx - 3, cy - 5, 2.2f, fg);
                    g.line(cx - 8, cy, cx - 3, cy + 5, 2.2f, fg);
                } else {
                    ui::button(g, x, y, kw, kh, K[r][c], bg, fg, F_MED);
                }
            }
    }
    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type != TouchEv::DOWN || e.y < keysY() - 2) return;
        int c = (e.x - 10) / (kW() + 4), r = (e.y - keysY()) / (kH() + 3);
        if (c < 0 || c > 4 || r < 0 || r > 3) return;
        pressed = r * 5 + c;
        pressedAt = core::now;
        apps::beep(1600, 15);
        press(r, c);
        core::invalidate();
    }
};
Calc calcInst;

// ───────────────────────────────── Bilder
const char* PIC_NAMES[6] = {"Katze 1", "Katze 2", "Katze 3", "Katze 4", "Katze 5", "Katze 6"};

class Photos : public App {
    int idx = 0;
    float slide = 0;  // Pixelverschiebung beim Wischen
    bool drag = false;
    bool show = false;      // Diashow
    bool ctrl = false;      // Bedienelemente sichtbar (nach Tippen, verschwinden von selbst)
    uint32_t ctrlUntil = 0;
    uint32_t lastSwitch = 0;
    // eigene Fotos (JPEG im Flash) werden nach dem Zeichnen direkt aufs Display dekodiert
    int user[store::NPHOTO];
    int nUser = 0;
    bool have = false, needPaint = false;
    uint32_t bgFrame = 0;
    bool dirtyOverlay = false;  // zuletzt mit Toast gezeichnet -> erst sauber neu zeichnen
    int wallJob = -1;  // Foto, das als Hintergrund gesetzt werden soll
    uint32_t wallJobFrame = 0;

    static const int TOP = 40, BOT = 48;  // Hoehe der Bedienleisten

    int count() const { return nUser + 6; }
    bool isUser(int i) const { return i < nUser; }
    void scan() {
        nUser = 0;
        size_t len;
        for (int i = 0; i < store::NPHOTO; i++)
            if (store::photo(i, len)) user[nUser++] = i;
        if (idx >= count()) idx = 0;
    }
    void repaint() {
        have = false;
        needPaint = false;
        core::invalidate();
    }
    void go(int d) {
        idx = (idx + d + count()) % count();
        repaint();
    }
    void showCtrl(bool on) {
        if (on) ctrlUntil = core::now + 4500;
        if (ctrl != on) { ctrl = on; repaint(); }
    }
    // Bild ganz ausfuellen (cover), um dx verschoben
    void drawBuiltin(Gfx& g, int i, int dx) {
        int S = SCR_W > SCR_H ? SCR_W : SCR_H;
        g.blitScaled((SCR_W - S) / 2 + dx, (SCR_H - S) / 2, S, S, PHOTOS[i - nUser], PHOTO_SIZE, PHOTO_SIZE);
    }
    // Knopf in der unteren Leiste: 0 = Hintergrund, 1 = Diashow
    void btnRect(int k, int& x, int& y, int& w, int& h) const {
        h = 30;
        y = SCR_H - BOT + (BOT - h) / 2;
        if (k == 0) { w = isPortrait() ? 128 : 140; x = 10; }
        else { w = isPortrait() ? 84 : 100; x = SCR_W - 10 - w; }
    }

public:
    const char* name() override { return "Bilder"; }
    bool portraitOK() override { return true; }
    int bgDim() override { return -1; }
    bool allowSaver() override { return !show; }
    void enter() override {
        slide = 0;
        show = false;
        ctrl = true;
        ctrlUntil = core::now + 3500;
        have = needPaint = false;
        wallJob = -1;
        scan();
        if (nUser) idx = 0;
    }
    bool animated() override { return drag || fabsf(slide) > 0.5f || show || ctrl || needPaint || wallJob >= 0; }
    bool keepBand(int) override {
        // Foto steht schon auf dem Display: nichts neu zeichnen
        return have && isUser(idx) && !needPaint && core::frameCount > bgFrame;
    }
    void tick() override {
        if (!drag && slide != 0) {
            slide *= 0.6f;
            if (fabsf(slide) < 0.5f) { slide = 0; core::invalidate(); }
        }
        if (ctrl && !drag && wallJob < 0 && (int32_t)(core::now - ctrlUntil) > 0) showCtrl(false);
        if (show && !ctrl && core::now - lastSwitch > 6000) {
            go(1);
            slide = isUser(idx) ? 0 : (float)SCR_W * 0.6f;
            lastSwitch = core::now;
        }
        if (needPaint && dirtyOverlay && !core::overlayActive()) { dirtyOverlay = false; core::invalidate(); return; }
        if (needPaint && wallJob < 0 && !dirtyOverlay && !core::overlayActive() && slide == 0 && !drag && core::frameCount > bgFrame && isUser(idx)) {
            size_t len;
            const uint8_t* d = store::photo(user[idx], len);
            needPaint = false;
            int y0 = ctrl ? TOP : 0, y1 = ctrl ? SCR_H - BOT : SCR_H;
            if (d && jpegDrawCover(d, len, 0, 0, SCR_W, SCR_H, y0, y1)) have = true;
        }
        if (wallJob >= 0 && core::frameCount > wallJobFrame) {
            int i = wallJob;
            wallJob = -1;
            bool ok = store::wallFromPhoto(i);
            if (ok) {
                perso::setWallSrc(i);
                perso::setWall(perso::W_CUSTOM);
                core::toast("Als Hintergrund gesetzt", 2200);
            } else {
                char b[64];
                snprintf(b, sizeof b, "Hat nicht geklappt: %s", store::lastError());
                core::toast(b, 3500);
            }
            repaint();
        }
    }
    void draw(Gfx& g) override {
        g.fill(rgb(0, 0, 0));
        for (int k = -1; k <= 1; k++) {
            if (k != 0 && (count() < 2 || slide == 0)) continue;
            int i = (idx + k + count()) % count();
            int dx = (int)slide + k * SCR_W;
            if (dx >= SCR_W || dx <= -SCR_W) continue;
            if (isUser(i)) {
                ui::icon(g, ui::IC_PHOTO, SCR_W / 2.f + dx, SCR_H / 2.f, 40, rgb(60, 66, 84));
                // diese Flaeche wird gerade neu gezeichnet -> Foto danach wieder drauf
                if (k == 0 && slide == 0) {
                    have = false;
                    needPaint = true;
                    bgFrame = core::frameCount;
                    dirtyOverlay = core::overlayActive();
                }
            } else {
                drawBuiltin(g, i, dx);
            }
        }
        if (ctrl) {
            // obere Leiste: Schliessen, Name, Zaehler
            g.fillRectA(0, 0, SCR_W, TOP, rgb(0, 0, 0), 170);
            g.fillCircleA(22, TOP / 2, 15, rgb(255, 255, 255), 40);
            g.line(16, TOP / 2 - 6, 28, TOP / 2 + 6, 2.4f, col::TEXT);
            g.line(28, TOP / 2 - 6, 16, TOP / 2 + 6, 2.4f, col::TEXT);
            char nm[40];
            if (isUser(idx)) snprintf(nm, sizeof nm, "Foto %d", user[idx] + 1);
            else snprintf(nm, sizeof nm, "%s", PIC_NAMES[idx - nUser]);
            g.textFit(46, (TOP - F_BODYB.lineH) / 2, nm, SCR_W - 110, F_BODYB, col::TEXT);
            char cnt[16];
            snprintf(cnt, sizeof cnt, "%d / %d", idx + 1, count());
            g.text(SCR_W - 12, (TOP - F_SMALL.lineH) / 2, cnt, F_SMALL, col::MUTE, AL_RIGHT);
            // untere Leiste
            g.fillRectA(0, SCR_H - BOT, SCR_W, BOT, rgb(0, 0, 0), 170);
            int x, y, w, h;
            if (isUser(idx)) {
                bool cur = perso::wall == perso::W_CUSTOM && perso::wallSrc == user[idx];
                btnRect(0, x, y, w, h);
                g.fillRoundRect(x, y, w, h, h / 2, cur ? col::GOOD : col::ACCENT);
                g.text(x + w / 2, y + (h - F_SMALL.lineH) / 2, cur ? "Ist Hintergrund" : "Als Hintergrund", F_SMALL, col::WHITE, AL_CENTER);
            } else {
                btnRect(0, x, y, w, h);
                g.text(x + 2, y + (h - F_SMALL.lineH) / 2, nUser ? "Beispielbild" : "Eigene Fotos: Begleit-App", F_SMALL, col::DIM);
            }
            btnRect(1, x, y, w, h);
            g.fillRoundRect(x, y, w, h, h / 2, show ? col::ACCENT : rgb(255, 255, 255));
            if (!show) g.fillRoundRectA(x, y, w, h, h / 2, rgb(30, 34, 50), 200);
            g.text(x + w / 2, y + (h - F_SMALL.lineH) / 2, show ? "Diashow an" : "Diashow", F_SMALL, col::TEXT, AL_CENTER);
        }
        if (wallJob >= 0) {
            ui::glass(g, SCR_W / 2 - 110, SCR_H / 2 - 26, 220, 52, 12, 235);
            ui::spinner(g, SCR_W / 2 - 80, SCR_H / 2, 10, col::ACCENT);
            g.text(SCR_W / 2 - 60, SCR_H / 2 - 9, "Hintergrund wird erstellt", F_BODY, col::TEXT);
        }
    }
    void onTouch(const TouchEv& e) override {
        if (wallJob >= 0) return;
        if (e.type == TouchEv::MOVE && (drag || (abs(e.dx()) > 12 && abs(e.dx()) > abs(e.dy())))) {
            drag = true;
            slide = (float)e.dx();
            have = false;
            needPaint = false;
            core::invalidate();
        } else if (e.type == TouchEv::UP && drag) {
            drag = false;
            if (e.dx() < -50) { go(1); slide += SCR_W; }
            else if (e.dx() > 50) { go(-1); slide -= SCR_W; }
            lastSwitch = core::now;
            core::invalidate();
        } else if (e.type == TouchEv::UP && !e.moved) {
            // nichts
        } else if (e.type == TouchEv::UP && e.dy() > 70 && abs(e.dx()) < 50) {
            core::home();  // nach unten wischen = zurueck
        } else if (e.type == TouchEv::TAP) {
            if (ctrl) {
                if (e.y < TOP && e.x < 60) { core::home(); return; }
                int x, y, w, h;
                btnRect(1, x, y, w, h);
                if (hitR(e, x, y, w, h)) {
                    show = !show;
                    lastSwitch = core::now;
                    if (show) showCtrl(false);
                    else { ctrlUntil = core::now + 4500; repaint(); }
                    return;
                }
                btnRect(0, x, y, w, h);
                if (isUser(idx) && hitR(e, x, y, w, h)) {
                    wallJob = user[idx];
                    wallJobFrame = core::frameCount + 1;
                    ctrlUntil = core::now + 4500;
                    repaint();
                    return;
                }
                if (e.y < TOP || e.y > SCR_H - BOT) { ctrlUntil = core::now + 4500; return; }
            }
            // Raender: blaettern, Mitte: Bedienung ein/aus
            if (e.x < SCR_W / 5) { go(-1); slide = -(float)SCR_W * 0.6f; lastSwitch = core::now; }
            else if (e.x > SCR_W - SCR_W / 5) { go(1); slide = (float)SCR_W * 0.6f; lastSwitch = core::now; }
            else showCtrl(!ctrl);
        }
    }
    static bool hitR(const TouchEv& e, int x, int y, int w, int h) {
        return e.x >= x - 6 && e.x < x + w + 6 && e.y >= y - 8 && e.y < y + h + 8;
    }
};
Photos photosInst;

// ───────────────────────────────── Hintergrundbild: nur das Bild, keine Apps
class WallView : public App {
    uint32_t hintUntil = 0;
public:
    const char* name() override { return "Hintergrundbild"; }
    bool portraitOK() override { return true; }
    bool allowSaver() override { return false; }  // Bilderrahmen: bleibt an
    int bgDim() override { return -1; }
    void enter() override { hintUntil = core::now + 2500; }
    bool animated() override { return hintUntil && (int32_t)(core::now - hintUntil) < 200; }
    void tick() override {
        if (hintUntil && (int32_t)(core::now - hintUntil) > 0) { hintUntil = 0; core::invalidate(); }
    }
    void draw(Gfx& g) override {
        ui::wallpaperFull(g);
        if (hintUntil) {
            const char* t = "Tippen zum Schließen";
            int w = textWidth(t, F_SMALL) + 24;
            g.fillRoundRectA((SCR_W - w) / 2, SCR_H - 34, w, 22, 11, rgb(0, 0, 0), 150);
            g.text(SCR_W / 2, SCR_H - 31, t, F_SMALL, col::TEXT, AL_CENTER);
        }
    }
    void onTouch(const TouchEv& e) override {
        if (e.type == TouchEv::TAP) core::home();
    }
};
WallView wallViewInst;
}  // namespace

App* apps::calc() { return &calcInst; }
App* apps::photos() { return &photosInst; }
App* apps::wallview() { return &wallViewInst; }
