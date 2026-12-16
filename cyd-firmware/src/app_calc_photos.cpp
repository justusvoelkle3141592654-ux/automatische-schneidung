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
    bool show = false;
    uint32_t lastSwitch = 0;
    // eigene Fotos (JPEG im Flash) werden nach dem Zeichnen direkt aufs Display dekodiert
    int user[store::NPHOTO];
    int nUser = 0;
    bool have = false, needPaint = false;
    uint32_t bgFrame = 0;
    bool dirtyOverlay = false;  // zuletzt mit Toast gezeichnet -> erst sauber neu zeichnen
    int wallJob = -1;  // Foto, das als Hintergrund gesetzt werden soll
    uint32_t wallJobFrame = 0;

    int count() const { return nUser + 6; }
    bool isUser(int i) const { return i < nUser; }
    void scan() {
        nUser = 0;
        size_t len;
        for (int i = 0; i < store::NPHOTO; i++)
            if (store::photo(i, len)) user[nUser++] = i;
        if (idx >= count()) idx = 0;
    }
    // Bildflaeche fuer eigene Fotos (4:3)
    int ux() const { return (SCR_W - 232) / 2; }
    int uy() const { return isPortrait() ? 50 : 41; }
    void go(int d) {
        idx = (idx + d + count()) % count();
        have = false;
        needPaint = false;
        core::invalidate();
    }

public:
    const char* name() override { return "Bilder"; }
    float pstep() const { return isPortrait() ? 244.f : 198.f; }
    bool portraitOK() override { return true; }
    void enter() override {
        slide = 0;
        show = false;
        have = needPaint = false;
        wallJob = -1;
        scan();
        if (nUser) idx = 0;
    }
    bool animated() override { return drag || fabsf(slide) > 0.5f || show || needPaint || wallJob >= 0; }
    bool keepBand(int y) override {
        if (!have || !isUser(idx) || core::frameCount <= bgFrame) return false;
        return y + BAND_H > uy() && y < uy() + 174;
    }
    void tick() override {
        if (!drag) {
            slide *= 0.6f;
            if (fabsf(slide) < 0.5f) slide = 0;
        }
        if (show && core::now - lastSwitch > 5000) {
            go(1);
            slide = isUser(idx) ? 0 : 200;
            lastSwitch = core::now;
        }
        if (needPaint && dirtyOverlay && !core::overlayActive()) { dirtyOverlay = false; core::invalidate(); return; }
        if (needPaint && wallJob < 0 && !dirtyOverlay && !core::overlayActive() && slide == 0 && !drag && core::frameCount > bgFrame && isUser(idx)) {
            size_t len;
            const uint8_t* d = store::photo(user[idx], len);
            needPaint = false;
            if (d && jpegDecodeToScreen(d, len, ux(), uy(), 232, 174)) have = true;
        }
        if (wallJob >= 0 && core::frameCount > wallJobFrame) {
            int i = wallJob;
            wallJob = -1;
            bool ok = store::wallFromPhoto(i);
            if (ok) {
                perso::setWallSrc(i);
                perso::setWall(perso::W_CUSTOM);
            }
            have = false;
            core::toast(ok ? "Als Hintergrund gesetzt" : "Das hat nicht geklappt", 2200);
            core::invalidate();
        }
    }
    void draw(Gfx& g) override {
        char title[32];
        snprintf(title, sizeof title, "Bilder  %d/%d", idx + 1, count());
        ui::header(g, title);
        const int S = isPortrait() ? 220 : 174;
        int y = isPortrait() ? 50 : 41;
        for (int k = -1; k <= 1; k++) {
            int i = (idx + k + count()) % count();
            if (k != 0 && count() < 2) continue;
            if (isUser(i)) {
                int x = ux() + (int)slide + k * (232 + 24);
                if (x > SCR_W || x + 232 < 0) continue;
                g.setClip(0, uy(), SCR_W, 174);
                g.fillRoundRect(x, uy(), 232, 174, 8, col::CARD);
                ui::icon(g, ui::IC_PHOTO, x + 116.f, uy() + 87.f, 40, col::DIM);
                g.resetClip();
                // diese Flaeche wird gerade neu gezeichnet -> Foto danach wieder drauf
                if (k == 0 && g.visible(x, uy(), 232, 174)) {
                    have = false;
                    needPaint = true;
                    bgFrame = core::frameCount;
                    dirtyOverlay = core::overlayActive();
                }
            } else {
                int x = (SCR_W - S) / 2 + (int)slide + k * (S + 24);
                if (x > SCR_W || x + S < 0) continue;
                g.setClip(0, y, SCR_W, S);
                g.blitScaled(x, y, S, S, PHOTOS[i - nUser], PHOTO_SIZE, PHOTO_SIZE);
                g.resetClip();
            }
        }
        // Pfeile & Info
        int ay = y + S / 2, by = SCR_H - 22;
        if (!isPortrait()) {
            g.fillCircleA(20, ay, 15, rgb(16, 22, 40), 200);
            ui::icon(g, ui::IC_BACK, 19, ay, 17, col::TEXT);
            g.fillCircleA(SCR_W - 20, ay, 15, rgb(16, 22, 40), 200);
            g.line(SCR_W - 23, ay - 7, SCR_W - 16, ay, 2.4f, col::TEXT);
            g.line(SCR_W - 16, ay, SCR_W - 23, ay + 7, 2.4f, col::TEXT);
        }
        char nm[24];
        if (isUser(idx)) snprintf(nm, sizeof nm, "Foto %d", user[idx] + 1);
        else snprintf(nm, sizeof nm, "%s", PIC_NAMES[idx - nUser]);
        if (isPortrait()) g.text(SCR_W / 2, by - 26, nm, F_BODYB, col::TEXT, AL_CENTER);
        else g.textFit(14, by, nm, isUser(idx) ? 110 : 150, F_BODYB, col::TEXT);
        if (isUser(idx)) {
            bool cur = perso::wall == perso::W_CUSTOM && perso::wallSrc == user[idx];
            g.fillRoundRect(SCR_W - 196, by - 2, 96, 20, 10, cur ? col::GOOD : col::ACCENT);
            g.text(SCR_W - 148, by + 1, cur ? "Ist Hintergrund" : "Als Hintergrund", F_SMALL, col::WHITE, AL_CENTER);
        } else if (!nUser && !isPortrait()) {
            g.text(SCR_W / 2 - 10, by + 1, "Eigene Fotos: Begleit-App", F_SMALL, col::DIM, AL_CENTER);
        }
        g.fillRoundRect(SCR_W - 92, by - 2, 80, 20, 10, show ? col::ACCENT : col::CARD);
        g.text(SCR_W - 52, by + 1, show ? "Diashow an" : "Diashow", F_SMALL, col::TEXT, AL_CENTER);
        if (wallJob >= 0) {
            ui::glass(g, SCR_W / 2 - 110, SCR_H / 2 - 26, 220, 52, 12, 235);
            ui::spinner(g, SCR_W / 2 - 80, SCR_H / 2, 10, col::ACCENT);
            g.text(SCR_W / 2 - 60, SCR_H / 2 - 9, "Hintergrund wird erstellt", F_BODY, col::TEXT);
        }
    }
    void onTouch(const TouchEv& e) override {
        if (wallJob >= 0) return;
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type == TouchEv::MOVE && (drag || (abs(e.dx()) > 10 && e.y0 > 40 && e.y0 < SCR_H - 40))) {
            drag = true;
            slide = (float)e.dx();
            have = false;
            core::invalidate();
        } else if (e.type == TouchEv::UP && drag) {
            drag = false;
            if (e.dx() < -50) { go(1); slide += pstep(); }
            else if (e.dx() > 50) { go(-1); slide -= pstep(); }
            core::invalidate();
        } else if (e.type == TouchEv::TAP) {
            int by = SCR_H - 22;
            if (e.y > by - 8 && e.x > SCR_W - 96) { show = !show; lastSwitch = core::now; }
            else if (e.y > by - 8 && isUser(idx) && e.x > SCR_W - 200 && e.x < SCR_W - 96) {
                wallJob = user[idx];
                wallJobFrame = core::frameCount + 1;
                have = false;
            }
            else if (e.x < 44) { go(-1); slide = -pstep(); }
            else if (e.x > SCR_W - 44) { go(1); slide = pstep(); }
            core::invalidate();
        }
    }
};
Photos photosInst;
}  // namespace

App* apps::calc() { return &calcInst; }
App* apps::photos() { return &photosInst; }
