// Uhr-App: Stoppuhr, Timer und Wecker. Timer und Wecker laufen auch weiter,
// wenn eine andere App offen ist, und loesen dann einen bildschirmfuellenden,
// blinkenden, lauten Alarm aus.
#include "apps.h"
#include "perso.h"
#include "plat.h"
#include <math.h>
#include <stdio.h>

namespace {

// ── Ton-Helfer
uint32_t beepUntil = 0;

// ── Gemeinsamer Zustand (global, damit Alarme ueberall greifen)
bool swRun = false;
uint32_t swStart = 0, swAcc = 0;
uint32_t laps[20];
int lapCount = 0;

bool tmRun = false;
uint32_t tmTotal = 5 * 60000, tmLeft = 5 * 60000, tmEnd = 0;

bool alOn = false;
int alH = 7, alM = 0;
int alLastFiredMin = -1;
uint32_t snoozeUntil = 0;

enum AlarmKind { AK_NONE, AK_TIMER, AK_ALARM };
AlarmKind alarmKind = AK_NONE;
uint32_t alarmStart = 0;

uint32_t swElapsed() { return swAcc + (swRun ? core::now - swStart : 0); }
uint32_t tmRemaining() {
    if (!tmRun) return tmLeft;
    return core::now >= tmEnd ? 0 : tmEnd - core::now;
}

void fmtSw(uint32_t ms, char* b, size_t n) {
    uint32_t m = ms / 60000, s = (ms / 1000) % 60, cs = (ms / 10) % 100;
    snprintf(b, n, "%02u:%02u.%02u", (unsigned)m, (unsigned)s, (unsigned)cs);
}
void fmtTm(uint32_t ms, char* b, size_t n) {
    uint32_t t = (ms + 999) / 1000;
    if (t >= 3600) snprintf(b, n, "%u:%02u:%02u", (unsigned)(t / 3600), (unsigned)((t / 60) % 60), (unsigned)(t % 60));
    else snprintf(b, n, "%02u:%02u", (unsigned)(t / 60), (unsigned)(t % 60));
}

void triggerAlarm(AlarmKind k) {
    alarmKind = k;
    alarmStart = core::now;
    core::invalidate();
}

void stopAlarm() {
    alarmKind = AK_NONE;
    plat::tone(0);
    plat::led(false, false, false);
    core::invalidate();
}

class ClockApp : public App {
    int tab = 0;

public:
    const char* name() override { return "Uhr"; }
    bool portraitOK() override { return true; }
    bool animated() override { return (tab == 0 && swRun) || (tab == 1 && tmRun) || tab == 2; }

    void bigButton(Gfx& g, int x, int y, int w, const char* label, uint16_t bg) { ui::button(g, x, y, w, 40, label, bg, col::WHITE, F_MED); }

    // ── Layout (quer und hochkant)
    bool P() const { return isPortrait(); }
    int swY() const { return P() ? 100 : 78; }
    int swBtnY() const { return P() ? 180 : 150; }
    int swBtnW() const { return (SCR_W - 50) / 2; }
    float tmCx() const { return P() ? SCR_W / 2.f : 92.f; }
    float tmCy() const { return P() ? 140.f : 138.f; }
    void presetRect(int i, int& x, int& y, int& w) const {
        if (P()) { w = (SCR_W - 40) / 3; x = 14 + (i % 3) * (w + 6); y = 214 + (i / 3) * 31; }
        else { w = 62; x = 178 + (i % 2) * 68; y = 78 + (i / 2) * 34; }
    }
    void tmBtnRect(int k, int& x, int& y, int& w) const {
        if (P()) { w = (SCR_W - 38) / 2; x = 14 + k * (w + 10); y = 278; }
        else { w = 62; x = 178 + k * 68; y = 182; }
    }
    int alY() const { return P() ? 110 : 88; }
    int alSwY() const { return P() ? 236 : 186; }

    void drawStopwatch(Gfx& g) {
        char b[20];
        fmtSw(swElapsed(), b, sizeof b);
        const Font& f = textWidth(b, F_HUGE) > SCR_W - 12 ? F_LARGE : F_HUGE;
        ui::shadowText(g, SCR_W / 2, swY() + (&f == &F_LARGE ? 12 : 0), b, f, col::TEXT, AL_CENTER);
        int bw = swBtnW(), by = swBtnY();
        bigButton(g, 20, by, bw, swRun ? "Stopp" : "Start", swRun ? col::BAD : col::GOOD);
        bigButton(g, 30 + bw, by, bw, swRun ? "Runde" : "Zurücksetzen", col::CARD2);
        int maxLaps = P() ? 4 : 2;
        for (int i = 0; i < lapCount && i < maxLaps; i++) {
            int idx = lapCount - 1 - i;
            char l[40], t[20];
            uint32_t prev = idx > 0 ? laps[idx - 1] : 0;
            fmtSw(laps[idx] - prev, t, sizeof t);
            snprintf(l, sizeof l, "Runde %d", idx + 1);
            int y = by + 48 + i * 19;
            g.text(30, y, l, F_BODY, col::MUTE);
            g.text(SCR_W - 30, y, t, F_BODYB, col::TEXT, AL_RIGHT);
        }
    }

    void drawTimer(Gfx& g) {
        uint32_t rem = tmRemaining();
        float frac = tmTotal ? (float)rem / tmTotal : 0;
        float cx = tmCx(), cy = tmCy(), r = 62;
        g.ring(cx, cy, r, 8, col::CARD2);
        if (frac > 0.002f) g.arc(cx, cy, r, 8, 0, 360 * frac, col::ACCENT);
        char b[20];
        fmtTm(rem, b, sizeof b);
        g.text((int)cx, (int)cy - 16, b, F_LARGE, col::TEXT, AL_CENTER);
        g.text((int)cx, (int)cy + 18, tmRun ? "läuft" : (rem < tmTotal ? "pausiert" : "bereit"), F_SMALL, col::MUTE, AL_CENTER);
        const int pre[6] = {1, 3, 5, 10, 15, 30};
        for (int i = 0; i < 6; i++) {
            char p[8];
            snprintf(p, sizeof p, "%d min", pre[i]);
            int x, y, w;
            presetRect(i, x, y, w);
            bool act = !tmRun && tmTotal == (uint32_t)pre[i] * 60000;
            ui::pill(g, x, y, w, 28, p, act);
        }
        int x, y, w;
        tmBtnRect(0, x, y, w);
        bigButton(g, x, y, w, tmRun ? "Pause" : "Start", tmRun ? col::WARN : col::GOOD);
        tmBtnRect(1, x, y, w);
        bigButton(g, x, y, w, "Reset", col::CARD2);
    }

    void drawAlarm(Gfx& g) {
        char b[8];
        snprintf(b, sizeof b, "%02d:%02d", alH, alM);
        int y = alY();
        ui::shadowText(g, SCR_W / 2, y, b, F_HUGE, alOn ? col::TEXT : col::DIM, AL_CENTER);
        int hx = SCR_W / 2 - 52, mx = SCR_W / 2 + 52;
        for (int k = 0; k < 2; k++) {
            int x = k ? mx : hx;
            g.fillTriangle((float)x - 10, (float)y - 4, (float)x + 10, (float)y - 4, (float)x, (float)y - 16, col::ACCENT);
            g.fillTriangle((float)x - 10, (float)y + 66, (float)x + 10, (float)y + 66, (float)x, (float)y + 78, col::ACCENT);
        }
        int sx = 24, sy = alSwY();
        ui::card(g, 12, sy - 10, SCR_W - 24, P() ? 74 : 48);
        g.text(sx, sy + 4, "Wecker", F_MED, col::TEXT);
        int tx = SCR_W - 76;
        g.fillRoundRect(tx, sy, 52, 28, 14, alOn ? col::GOOD : col::CARD2);
        g.fillCircle(alOn ? tx + 38.f : tx + 14.f, sy + 14.f, 11, col::WHITE);
        int iy = P() ? sy + 36 : sy + 7;
        int ix = P() ? sx : sx + 80;
        if (!plat::timeValid()) {
            g.text(ix, iy, "Keine Uhrzeit (WLAN)", F_SMALL, col::WARN);
        } else if (alOn) {
            struct tm t;
            plat::localTime(t);
            int nowM = t.tm_hour * 60 + t.tm_min, al = alH * 60 + alM;
            int diff = (al - nowM + 1440) % 1440;
            if (diff == 0) diff = 1440;
            char d[32];
            snprintf(d, sizeof d, "in %d h %02d min", diff / 60, diff % 60);
            g.text(ix, iy, d, F_BODY, col::MUTE);
        }
    }

    int tabW() const { return (SCR_W - 28 - 16) / 3; }

    void draw(Gfx& g) override {
        ui::header(g, "Uhr");
        const char* tabs[3] = {"Stoppuhr", "Timer", "Wecker"};
        for (int i = 0; i < 3; i++) ui::pill(g, 14 + i * (tabW() + 8), 44, tabW(), 24, tabs[i], tab == i);
        if (tab == 0) drawStopwatch(g);
        else if (tab == 1) drawTimer(g);
        else drawAlarm(g);
    }

    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type != TouchEv::TAP) return;
        apps::beep(1800, 25);
        if (e.y >= 40 && e.y < 72) {
            int t = (e.x - 14) / (tabW() + 8);
            if (t >= 0 && t < 3) tab = t;
            core::invalidate();
            return;
        }
        if (tab == 0) {
            int bw = swBtnW(), by = swBtnY();
            if (hit(e, 20, by, bw, 40)) {
                if (swRun) { swAcc += core::now - swStart; swRun = false; }
                else { swStart = core::now; swRun = true; }
            } else if (hit(e, 30 + bw, by, bw, 40)) {
                if (swRun) { if (lapCount < 20) laps[lapCount++] = swElapsed(); }
                else { swAcc = 0; lapCount = 0; }
            }
        } else if (tab == 1) {
            const int pre[6] = {1, 3, 5, 10, 15, 30};
            bool used = false;
            for (int i = 0; i < 6; i++) {
                int x, y, w;
                presetRect(i, x, y, w);
                if (hit(e, x, y, w, 28)) { used = true; if (!tmRun) tmTotal = tmLeft = pre[i] * 60000; }
            }
            int x0, y0, w0, x1, y1, w1;
            tmBtnRect(0, x0, y0, w0);
            tmBtnRect(1, x1, y1, w1);
            if (hit(e, x0, y0, w0, 40)) {
                if (tmRun) { tmLeft = tmRemaining(); tmRun = false; }
                else if (tmLeft > 0) { tmEnd = core::now + tmLeft; tmRun = true; }
            } else if (hit(e, x1, y1, w1, 40)) {
                tmRun = false; tmLeft = tmTotal;
            } else if (!used && fabsf(e.x - tmCx()) < 70 && fabsf(e.y - tmCy()) < 70 && !tmRun) {
                // Tippen auf den Ring: obere Haelfte +1 min, untere -1 min
                int d = e.y < tmCy() ? 60000 : -60000;
                int nt = (int)tmTotal + d;
                if (nt >= 60000 && nt <= 180 * 60000) tmTotal = tmLeft = nt;
            }
        } else {
            int hx = SCR_W / 2 - 52, mx = SCR_W / 2 + 52, y = alY();
            if (e.y < y + 30 && e.y > y - 28) {
                if (abs(e.x - hx) < 40) alH = (alH + 1) % 24;
                if (abs(e.x - mx) < 40) alM = (alM + 5) % 60;
            } else if (e.y > y + 40 && e.y < y + 92) {
                if (abs(e.x - hx) < 40) alH = (alH + 23) % 24;
                if (abs(e.x - mx) < 40) alM = (alM + 55) % 60;
            } else if (e.y > alSwY() - 12 && e.y < alSwY() + 40) {
                alOn = !alOn;
            }
            plat::putInt("alon", alOn);
            plat::putInt("alh", alH);
            plat::putInt("alm", alM);
            alLastFiredMin = -1;
        }
        core::invalidate();
    }
};
ClockApp inst;
}  // namespace

App* apps::clock() { return &inst; }

void apps::beep(uint32_t freq, uint32_t ms) {
    if (alarmKind != AK_NONE) return;
    if (!plat::getInt("sound", 1)) return;
    plat::tone(freq);
    beepUntil = core::now + ms;
}

void apps::init() {
    alOn = plat::getInt("alon", 0) != 0;
    alH = plat::getInt("alh", 7);
    alM = plat::getInt("alm", 0);
    if (plat::getInt("tcal", 0)) {
        plat::setTouchCalibration(plat::getInt("taxs", 0), plat::getInt("txa", 200), plat::getInt("txb", 3700),
                                  plat::getInt("tya", 240), plat::getInt("tyb", 3800));
    }
    plat::setBacklight((uint8_t)perso::brightness());
}

void apps::globalTick() {
    apps::newsRelease();
    apps::calendarTick();
    perso::tick();
    if (beepUntil && core::now >= beepUntil) { plat::tone(0); beepUntil = 0; }
    if (tmRun && tmRemaining() == 0) {
        tmRun = false; tmLeft = tmTotal;
        triggerAlarm(AK_TIMER);
    }
    if (snoozeUntil && core::now >= snoozeUntil) { snoozeUntil = 0; triggerAlarm(AK_ALARM); }
    if (alOn && plat::timeValid() && alarmKind == AK_NONE) {
        struct tm t;
        plat::localTime(t);
        int m = t.tm_hour * 60 + t.tm_min;
        if (t.tm_hour == alH && t.tm_min == alM && alLastFiredMin != m) {
            alLastFiredMin = m;
            triggerAlarm(AK_ALARM);
        }
    }
    if (alarmKind != AK_NONE) {
        uint32_t t = core::now - alarmStart;
        if (t > 5 * 60000) { stopAlarm(); return; }
        // Muster: 4 schnelle Pieptoene, Pause – sehr laut (Rechteck mit 50 %)
        uint32_t ph = t % 1000;
        bool on = ph < 560 && (ph % 140) < 90;
        plat::tone(on ? 2900 : 0);
        bool blink = (t / 250) % 2;
        plat::led(blink, false, !blink);
        plat::setBacklight(255);
    }
}

bool apps::alarmActive() { return alarmKind != AK_NONE; }

void apps::drawAlarmOverlay(Gfx& g) {
    if (alarmKind == AK_NONE) return;
    uint32_t t = core::now - alarmStart;
    bool flash = (t / 250) % 2;
    uint16_t bg = flash ? col::WHITE : col::BAD;
    uint16_t fg = flash ? col::BAD : col::WHITE;
    g.fillRect(0, 0, SCR_W, SCR_H, bg);
    ui::icon(g, ui::IC_BELL, SCR_W / 2.f, 46, 44 + (flash ? 6 : 0), fg);
    g.text(SCR_W / 2, 78, alarmKind == AK_TIMER ? "TIMER ABGELAUFEN" : "WECKER", F_TITLE, fg, AL_CENTER);
    char b[8];
    if (alarmKind == AK_ALARM) snprintf(b, sizeof b, "%02d:%02d", alH, alM);
    else snprintf(b, sizeof b, "00:00");
    g.text(SCR_W / 2, 104, b, F_HUGE, fg, AL_CENTER);
    if (alarmKind == AK_ALARM) {
        int bw = (SCR_W - 50) / 2, by = SCR_H - 56;
        ui::button(g, 20, by, bw, 44, "Schlummern", flash ? col::BAD : col::WHITE, flash ? col::WHITE : col::BAD, F_MED);
        ui::button(g, 30 + bw, by, bw, 44, "Aus", flash ? col::BAD : col::WHITE, flash ? col::WHITE : col::BAD, F_MED);
    } else {
        ui::button(g, SCR_W / 2 - 100, SCR_H - 56, 200, 44, "Aus", flash ? col::BAD : col::WHITE, flash ? col::WHITE : col::BAD, F_MED);
    }
}

bool apps::alarmOverlayTouch(const TouchEv& e) {
    if (alarmKind == AK_NONE) return false;
    if (e.type == TouchEv::TAP && e.y > SCR_H - 65) {
        if (alarmKind == AK_ALARM && e.x < SCR_W / 2) snoozeUntil = core::now + 5 * 60000;
        stopAlarm();
    }
    return true;
}
