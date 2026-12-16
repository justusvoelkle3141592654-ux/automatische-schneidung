// Hauptschleife: Touch auswerten, App aktualisieren, Bild in Streifen rendern.
// Feste Taktung auf 24 Bilder pro Sekunde.
#include "core.h"
#include "apps.h"
#include "plat.h"
#include <stdio.h>

namespace core {
uint32_t now = 0;
uint32_t frameCount = 0;

static App* cur = nullptr;
static bool dirty = true;
static std::string toastMsg;
static uint32_t toastUntil = 0;

static const uint32_t FRAME_MS = 1000 / 24;  // 41 ms

static int rotPref = 0;
static int saver = 0;  // Minuten bis zur Nachtuhr (0 = aus)
void setSaverMinutes(int m) { saver = m; plat::putInt("saver", m); }
int saverMinutes() { return saver; }
static uint32_t lastInput = 0;

static void applyRotation() {
    int want = (cur && cur->portraitOK()) ? rotPref : 0;
    if (want != plat::rotation()) plat::setRotation(want);
}
void go(App* a) {
    if (cur) cur->leave();
    cur = a;
    applyRotation();
    if (cur) cur->enter();
    dirty = true;
}
void setRotationPref(int r) {
    rotPref = r;
    plat::putInt("rot", r);
    if (cur) { applyRotation(); cur->enter(); }
    dirty = true;
}
int rotationPref() { return rotPref; }
uint32_t idleMs() { return now - lastInput; }
void home() { go(apps::home()); }
App* current() { return cur; }
void invalidate() { dirty = true; }

void toast(const std::string& msg, uint32_t ms) {
    toastMsg = msg;
    toastUntil = now + ms;
    dirty = true;
}

void drawOverlays(Gfx& g) {
    if (now < toastUntil && !toastMsg.empty()) {
        int w = textWidth(toastMsg, F_BODYB) + 28;
        if (w > 300) w = 300;
        int x = (SCR_W - w) / 2, y = SCR_H - 46;
        g.fillRoundRect(x, y, w, 32, 16, col::CARD2);
        g.roundRect(x, y, w, 32, 16, col::LINE);
        g.textFit(SCR_W / 2, y + 8, toastMsg.c_str(), w - 20, F_BODYB, col::TEXT, AL_CENTER);
    }
    apps::drawAlarmOverlay(g);
}

// ── Touch → Ereignisse
static bool tDown = false, tLongSent = false;
static TouchEv ev;
static uint32_t tStart = 0;
static int lastX = 0, lastY = 0, missCount = 0;

static void dispatch(TouchEv::Type t) {
    ev.type = t;
    lastInput = now;
    if (apps::alarmOverlayTouch(ev)) { dirty = true; return; }
    if (cur) cur->onTouch(ev);
}

static void pollTouch() {
    int x, y;
    bool down = plat::touchRead(x, y);
    if (down) {
        missCount = 0;
        if (!tDown) {
            tDown = true; tLongSent = false; tStart = now;
            ev = TouchEv();
            ev.x = ev.x0 = x; ev.y = ev.y0 = y; ev.moved = false;
            lastX = x; lastY = y;
            dispatch(TouchEv::DOWN);
        } else {
            // leichte Glaettung gegen Zittern
            x = (x + lastX) / 2; y = (y + lastY) / 2;
            lastX = x; lastY = y;
            ev.x = x; ev.y = y;
            if (!ev.moved && (abs(ev.dx()) > 9 || abs(ev.dy()) > 9)) ev.moved = true;
            dispatch(TouchEv::MOVE);
            if (!ev.moved && !tLongSent && now - tStart > 650) { tLongSent = true; dispatch(TouchEv::LONG); }
        }
    } else if (tDown) {
        // kurze Aussetzer des Touchcontrollers ueberbruecken
        if (++missCount < 2) return;
        tDown = false;
        dispatch(TouchEv::UP);
        if (!ev.moved && !tLongSent && now - tStart < 650) dispatch(TouchEv::TAP);
    }
}

static void render() {
    static Gfx g;
    plat::frameBegin();
    bool overlay = now < toastUntil || apps::alarmActive();
    for (int b = 0; b < BAND_COUNT; b++) {
        if (!overlay && cur && cur->keepBand(b * BAND_H)) continue;
        uint16_t* buf = plat::bandBuffer();
        g.beginBand(buf, b * BAND_H);
        int dim = cur ? cur->bgDim() : 2;
        if (dim < 0) g.fill(col::BG);
        else ui::background(g, dim);
        if (cur) cur->draw(g);
        g.resetClip();
        drawOverlays(g);
        plat::pushBand(b * BAND_H, buf);
    }
    plat::frameEnd();
}

void setup() {
    now = plat::millis();
    lastInput = now;
    rotPref = plat::getInt("rot", 0);
    saver = plat::getInt("saver", 0);
    {
        int w = plat::getInt("wall", 1);  // 0 aus, 1 Katze, 2 eigenes Bild
        ui::wallOn = w != 0;
        ui::wallCustom = w == 2;
    }
    apps::init();
    go(plat::getInt("tcal", 0) ? apps::home() : apps::calibration());
}

void frame() {
    uint32_t start = plat::millis();
    now = start;
    plat::serviceNetwork();
    pollTouch();
    apps::globalTick();
    // Nachtuhr nach laengerer Pause
    if (saver > 0 && cur && cur->allowSaver() && !apps::alarmActive() && now - lastInput > (uint32_t)saver * 60000u)
        apps::startNightClock();
    if (cur) cur->tick();
    bool anim = cur && cur->animated();
    if (now < toastUntil + FRAME_MS) anim = true;
    if (apps::alarmActive()) anim = true;
    // Statuszeile (Uhrzeit) einmal pro Minute auffrischen
    static int lastMin = -1;
    if (plat::timeValid()) {
        struct tm t;
        plat::localTime(t);
        if (t.tm_min != lastMin) { lastMin = t.tm_min; dirty = true; }
    }
    if (dirty || anim) {
        dirty = false;
        render();
        frameCount++;
    }
    uint32_t el = plat::millis() - start;
    if (el < FRAME_MS) plat::sleepMs(FRAME_MS - el);
}

}  // namespace core
