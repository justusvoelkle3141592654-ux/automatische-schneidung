// Einstellungen, WLAN-Einrichtung (ueber den Browser) und Touch-Kalibrierung
#include "apps.h"
#include "plat.h"
#include <stdio.h>
#include <stdlib.h>

namespace {

// ───────────────────────────────── Kalibrierung
class Calibration : public App {
    const int PX[3] = {40, 280, 40};
    const int PY[3] = {40, 40, 200};
    int rx[3], ry[3];
    int step = 0;
    bool wasDown = false;
    uint32_t doneAt = 0;
    int sumX = 0, sumY = 0, samples = 0;

public:
    const char* name() override { return "Kalibrierung"; }
    void enter() override { step = 0; wasDown = true; doneAt = 0; samples = 0; }
    bool animated() override { return true; }
    void tick() override {
        if (doneAt) {
            if (core::now - doneAt > 900) core::home();
            return;
        }
        int x, y;
        bool down = plat::touchRaw(x, y);
        if (down && !wasDown) { sumX = sumY = samples = 0; }
        if (down) { sumX += x; sumY += y; samples++; }
        if (!down && wasDown && samples > 0) {
            rx[step] = sumX / samples; ry[step] = sumY / samples;
            samples = 0;
            if (++step == 3) finish();
        }
        wasDown = down;
    }
    void finish() {
        int dxx = abs(rx[1] - rx[0]), dxy = abs(ry[1] - ry[0]);
        int sw = (dxy > dxx) ? 1 : 0;
        int xa = sw ? ry[0] : rx[0], xb = sw ? ry[1] : rx[1];
        int ya = sw ? rx[0] : ry[0], yb = sw ? rx[2] : ry[2];
        if (xa == xb) xb = xa + 1;
        if (ya == yb) yb = ya + 1;
        plat::putInt("tcal", 1);
        plat::putInt("taxs", sw);
        plat::putInt("txa", xa); plat::putInt("txb", xb);
        plat::putInt("tya", ya); plat::putInt("tyb", yb);
        plat::setTouchCalibration(sw, xa, xb, ya, yb);
        doneAt = core::now;
    }
    void draw(Gfx& g) override {
        g.text(SCR_W / 2, 70, "Touch-Kalibrierung", F_TITLE, col::TEXT, AL_CENTER);
        if (doneAt) {
            g.text(SCR_W / 2, 110, "Fertig!", F_MED, col::GOOD, AL_CENTER);
            return;
        }
        g.text(SCR_W / 2, 100, "Tippe genau auf die Mitte des Kreuzes.", F_BODY, col::MUTE, AL_CENTER);
        char b[24];
        snprintf(b, sizeof b, "Punkt %d von 3", step + 1);
        g.text(SCR_W / 2, 122, b, F_BODYB, col::ACCENT, AL_CENTER);
        int x = PX[step], y = PY[step];
        float pulse = 10 + 4 * ((core::now / 60) % 10) / 10.f;
        g.ring((float)x, (float)y, pulse, 2, col::ACCENT);
        g.fillRect(x - 14, y, 29, 1, col::TEXT);
        g.fillRect(x, y - 14, 1, 29, col::TEXT);
    }
};
Calibration calib;

// ───────────────────────────────── Einstellungen
class Settings : public App {
    int view = 0;  // 0 Liste, 1 WLAN-Einrichtung
    int bright = 255;
    bool sound = true;
    ui::Scroller sc;

public:
    const char* name() override { return "Einstellungen"; }
    bool portraitOK() override { return true; }
    void enter() override {
        view = 0;
        bright = plat::getInt("bright", 255);
        sound = plat::getInt("sound", 1) != 0;
        sc.reset();
    }
    void leave() override {
        if (plat::wifiPortalActive() && plat::wifiState() == plat::NET_CONNECTED) plat::wifiStopPortal();
    }
    bool animated() override { return view == 1 || sc.tick(); }

    void row(Gfx& g, int y, const char* title, const char* sub, const char* right = nullptr) {
        if (!g.visible(0, y, SCR_W, 46)) return;
        ui::card(g, 10, y, SCR_W - 20, 44, col::CARD, 10);
        g.text(22, y + (sub ? 6 : 13), title, F_BODYB, col::TEXT);
        if (sub) g.textFit(22, y + 24, sub, SCR_W - (right ? 130 : 70), F_SMALL, col::MUTE);
        if (right) g.text(SCR_W - 24, y + 14, right, F_BODYB, col::ACCENT, AL_RIGHT);
        else g.line(SCR_W - 30, (float)y + 16, SCR_W - 24, (float)y + 22, 2, col::DIM), g.line(SCR_W - 24, (float)y + 22, SCR_W - 30, (float)y + 28, 2, col::DIM);
    }

    void drawWifi(Gfx& g) {
        ui::header(g, "WLAN einrichten");
        int y = 46 - 0;
        ui::card(g, 10, y, SCR_W - 20, 132, col::CARD, 12);
        g.text(24, y + 10, "So geht's:", F_BODYB, col::TEXT);
        g.text(24, y + 32, "1. Mit dem Handy/PC ins WLAN", F_BODY, col::MUTE);
        g.text(44, y + 50, "„CYD-Setup“ wechseln", F_BODYB, col::ACCENT);
        g.text(24, y + 70, "2. Im Browser öffnen:", F_BODY, col::MUTE);
        g.text(44, y + 88, "http://192.168.4.1", F_MED, col::ACCENT);
        g.text(24, y + 106, "3. WLAN wählen, Passwort eingeben", F_BODY, col::MUTE);
        int sy = 188;
        plat::WifiState st = plat::wifiState();
        if (st == plat::NET_CONNECTING) {
            ui::spinner(g, 26, sy + 14, 8, col::ACCENT);
            g.text(44, sy + 6, "Verbinde ...", F_BODYB, col::TEXT);
        } else if (st == plat::NET_CONNECTED) {
            g.fillCircle(26, (float)sy + 14, 8, col::GOOD);
            ui::icon(g, ui::IC_CHECK, 26, (float)sy + 14, 12, col::WHITE);
            std::string s = "Verbunden: " + plat::wifiSsid();
            g.textFit(44, sy, s.c_str(), SCR_W - 54, F_BODYB, col::TEXT);
            std::string ip = "IP " + plat::wifiIp() + "  ·  Browser: http://cyd.local";
            g.textFit(44, sy + 18, ip.c_str(), SCR_W - 54, F_SMALL, col::MUTE);
        } else {
            ui::spinner(g, 26, sy + 14, 8, col::WARN);
            g.text(44, sy + 6, "Warte auf Eingabe im Browser ...", F_BODY, col::MUTE);
        }
    }

    void draw(Gfx& g) override {
        if (view == 1) { drawWifi(g); return; }
        ui::header(g, "Einstellungen");
        g.setClip(0, ui::HEADER_H, SCR_W, SCR_H - ui::HEADER_H);
        int y = 46 - (int)sc.offset;
        std::string w = plat::wifiState() == plat::NET_CONNECTED ? plat::wifiSsid() + " · " + plat::wifiIp() : std::string("Nicht verbunden");
        row(g, y, "WLAN", w.c_str());
        y += 52;
        // Helligkeit mit Schieberegler
        if (g.visible(0, y, SCR_W, 46)) {
            ui::card(g, 10, y, SCR_W - 20, 44, col::CARD, 10);
            g.text(22, y + 13, "Helligkeit", F_BODYB, col::TEXT);
            int sx = 120, sw = SCR_W - 150;
            g.fillRoundRect(sx, y + 19, sw, 6, 3, col::CARD2);
            int fx = sx + (bright - 20) * sw / 235;
            g.fillRoundRect(sx, y + 19, fx - sx, 6, 3, col::ACCENT);
            g.fillCircle((float)fx, (float)y + 22, 9, col::WHITE);
        }
        y += 52;
        row(g, y, "Töne", "Tastentöne und Spielgeräusche", sound ? "An" : "Aus");
        y += 52;
        static const char* ROT[3] = {"Quer", "Hoch", "Hoch 180°"};
        row(g, y, "Ausrichtung", "Querformat oder Hochformat", ROT[core::rotationPref() % 3]);
        y += 52;
        row(g, y, "Hintergrundbild", "Eigenes Foto über die Begleit-App",
            !ui::wallOn ? "Aus" : (ui::wallCustom && plat::customWallpaper(false)) ? "Eigenes" : "Katze");
        y += 52;
        char sv[16];
        int m = core::saverMinutes();
        if (m) snprintf(sv, sizeof sv, "%d Min.", m); else snprintf(sv, sizeof sv, "Aus");
        row(g, y, "Nachtuhr", "Große Uhr, wenn nichts berührt wird", sv);
        y += 52;
        row(g, y, "Touch neu kalibrieren", "Falls Tipps daneben landen");
        y += 52;
        std::string b = plat::wifiState() == plat::NET_CONNECTED ? "http://" + plat::wifiIp() + "  (oder cyd.local)" : std::string("erst WLAN verbinden");
        row(g, y, "Im Browser einstellen", b.c_str(), " ");
        y += 52;
        char info[64];
        snprintf(info, sizeof info, "Version 7.1 · freier Speicher %u KB", (unsigned)(plat::freeHeap() / 1024));
        row(g, y, "Über dieses Gerät", info, " ");
        y += 52;
        sc.contentH = y + (int)sc.offset - 46;
        sc.viewH = SCR_H - 46;
        g.resetClip();
    }

    void onTouch(const TouchEv& e) override {
        if (view == 1) {
            if (ui::backHit(e)) { view = 0; core::invalidate(); }
            return;
        }
        if (ui::backHit(e)) { core::home(); return; }
        int y0 = 46 - (int)sc.offset;
        // Helligkeitsregler direkt ziehen
        if ((e.type == TouchEv::DOWN || e.type == TouchEv::MOVE) && e.y >= y0 + 52 && e.y < y0 + 96 && e.x >= 110 && e.x0 >= 110) {
            int v = 20 + (e.x - 120) * 235 / (SCR_W - 150);
            if (v < 20) v = 20;
            if (v > 255) v = 255;
            bright = v;
            plat::setBacklight((uint8_t)bright);
            core::invalidate();
            if (e.type == TouchEv::MOVE) return;
        }
        if (e.type == TouchEv::UP && e.y0 >= y0 + 52 && e.y0 < y0 + 96) plat::putInt("bright", bright);
        if (sc.handle(e)) return;
        if (e.type != TouchEv::TAP) return;
        int idx = (e.y - y0) / 52;
        switch (idx) {
            case 0:
                plat::wifiStartPortal();
                view = 1;
                break;
            case 2:
                sound = !sound;
                plat::putInt("sound", sound ? 1 : 0);
                break;
            case 3: core::setRotationPref((core::rotationPref() + 1) % 3); return;
            case 4:
            {
                // Katze -> eigenes Bild (falls vorhanden) -> aus -> Katze
                int w = !ui::wallOn ? 0 : (ui::wallCustom ? 2 : 1);
                w = w == 1 ? (plat::customWallpaper(false) ? 2 : 0) : (w == 2 ? 0 : 1);
                ui::wallOn = w != 0;
                ui::wallCustom = w == 2;
                plat::putInt("wall", w);
            }
                break;
            case 5: {
                static const int OPT[5] = {0, 1, 5, 10, 30};
                int m = core::saverMinutes(), k = 0;
                while (k < 5 && OPT[k] != m) k++;
                core::setSaverMinutes(OPT[(k + 1) % 5]);
                break;
            }
            case 6: core::go(&calib); return;
        }
        core::invalidate();
    }
};
Settings inst;
}  // namespace

App* apps::settings() { return &inst; }
App* apps::calibration() { return &calib; }
