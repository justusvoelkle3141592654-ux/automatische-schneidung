// Wetter mit Thermometer: Daten von Open-Meteo (Open Source, frei, ohne Schluessel).
// Ort standardmaessig Juelich, aenderbar im Browser (http://cyd.local).
#include "apps.h"
#include "plat.h"
#include "textutil.h"
#include <ArduinoJson.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

struct WData {
    bool ok = false;
    float temp = 0, feels = 0, wind = 0, precip = 0, pressure = 0;
    int hum = 0, code = 0, windDir = 0;
    bool day = true;
    float hT[24];
    int hP[24], hC[24], hHour[24];
    int nH = 0;
    int dCode[7], dRain[7];
    float dMax[7], dMin[7];
    int dWday[7];
    int nD = 0;
    std::string sunrise, sunset;
    uint32_t at = 0;
};

WData data, incoming;
volatile bool incomingReady = false;
volatile int state = 0;  // 0 nie, 1 laedt, 2 ok, 3 Fehler

std::string city() { return plat::getStr("city", "Jülich"); }

int weekday(const char* iso) {  // "2026-12-15" -> 0=So
    int y = atoi(iso), m = atoi(iso + 5), d = atoi(iso + 8);
    static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    if (m < 3) y -= 1;
    return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

void fetch() {
    std::string lat = plat::getStr("lat", "50.9224"), lon = plat::getStr("lon", "6.3583");
    std::string url = "https://api.open-meteo.com/v1/forecast?latitude=" + lat + "&longitude=" + lon +
                      "&current=temperature_2m,relative_humidity_2m,apparent_temperature,is_day,precipitation,"
                      "weather_code,wind_speed_10m,wind_direction_10m,pressure_msl"
                      "&hourly=temperature_2m,precipitation_probability,weather_code"
                      "&daily=weather_code,temperature_2m_max,temperature_2m_min,sunrise,sunset,"
                      "precipitation_probability_max&timezone=Europe%2FBerlin&forecast_days=7&forecast_hours=24";
    WData w;
    int code = plat::httpGet(url, [&](plat::Reader& r, int) {
        DynamicJsonDocument doc(12288);
        if (deserializeJson(doc, r)) return;
        JsonObject c = doc["current"];
        w.temp = c["temperature_2m"] | 0.f;
        w.feels = c["apparent_temperature"] | 0.f;
        w.hum = c["relative_humidity_2m"] | 0;
        w.code = c["weather_code"] | 0;
        w.wind = c["wind_speed_10m"] | 0.f;
        w.windDir = c["wind_direction_10m"] | 0;
        w.precip = c["precipitation"] | 0.f;
        w.pressure = c["pressure_msl"] | 0.f;
        w.day = (c["is_day"] | 1) != 0;
        JsonObject h = doc["hourly"];
        JsonArray ht = h["time"];
        w.nH = 0;
        for (size_t i = 0; i < ht.size() && w.nH < 24; i++) {
            const char* t = ht[i] | "";
            w.hHour[w.nH] = strlen(t) >= 13 ? atoi(t + 11) : 0;
            w.hT[w.nH] = h["temperature_2m"][i] | 0.f;
            w.hP[w.nH] = h["precipitation_probability"][i] | 0;
            w.hC[w.nH] = h["weather_code"][i] | 0;
            w.nH++;
        }
        JsonObject d = doc["daily"];
        JsonArray dt = d["time"];
        w.nD = 0;
        for (size_t i = 0; i < dt.size() && w.nD < 7; i++) {
            w.dWday[w.nD] = weekday(dt[i] | "2026-01-01");
            w.dCode[w.nD] = d["weather_code"][i] | 0;
            w.dMax[w.nD] = d["temperature_2m_max"][i] | 0.f;
            w.dMin[w.nD] = d["temperature_2m_min"][i] | 0.f;
            w.dRain[w.nD] = d["precipitation_probability_max"][i] | 0;
            w.nD++;
        }
        w.sunrise = isoTime(std::string(d["sunrise"][0] | ""));
        w.sunset = isoTime(std::string(d["sunset"][0] | ""));
        w.ok = w.nH > 0;
    });
    plat::lock();
    incoming = w;
    incomingReady = true;
    state = (code == 200 && w.ok) ? 2 : 3;
    plat::unlock();
    core::invalidate();
}

bool wantFetch = false;
void startFetch() {
    if (plat::wifiState() != plat::NET_CONNECTED) return;
    if (plat::backgroundBusy()) { wantFetch = true; return; }  // spaeter nochmal
    wantFetch = false;
    state = 1;
    plat::runInBackground(fetch);
}

void takeIncoming() {
    if (!incomingReady) return;
    plat::lock();
    if (incoming.ok) { data = incoming; data.at = core::now; }
    incomingReady = false;
    plat::unlock();
}

const char* WDN[7] = {"So", "Mo", "Di", "Mi", "Do", "Fr", "Sa"};

uint16_t tempColor(float t) {
    if (t < -5) return rgb(120, 170, 255);
    if (t < 5) return rgb(90, 200, 255);
    if (t < 15) return rgb(80, 220, 160);
    if (t < 25) return rgb(255, 200, 70);
    return rgb(255, 100, 80);
}

// Thermometer: Roehre mit Skala, Fuellstand nach Temperatur (-20 .. +40 Grad)
void thermometer(Gfx& g, int x, int y, int h, float t) {
    int tubeW = 14, bulbR = 13;
    int top = y, bottom = y + h - bulbR * 2 + 4;
    uint16_t c = tempColor(t);
    g.fillRoundRect(x - tubeW / 2 - 3, top - 3, tubeW + 6, bottom - top + 10, (tubeW + 6) / 2, col::CARD2);
    g.fillCircle((float)x, (float)(y + h - bulbR), bulbR + 3.f, col::CARD2);
    float f = (t + 20) / 60.f;
    if (f < 0.03f) f = 0.03f;
    if (f > 1) f = 1;
    int fy = bottom - (int)((bottom - top) * f);
    g.fillRoundRect(x - tubeW / 2 + 2, fy, tubeW - 4, bottom - fy + 10, (tubeW - 4) / 2, c);
    g.fillCircle((float)x, (float)(y + h - bulbR), (float)bulbR - 1, c);
    // Skala
    for (int v = -20; v <= 40; v += 10) {
        int sy = bottom - (bottom - top) * (v + 20) / 60;
        g.hline(x + tubeW / 2 + 5, sy, v % 20 == 0 ? 8 : 5, col::MUTE);
        if (v % 20 == 0) {
            char b[8];
            snprintf(b, sizeof b, "%d", v);
            g.text(x + tubeW / 2 + 16, sy - 7, b, F_SMALL, col::MUTE);
        }
    }
}

class Weather : public App {
    int tab = 0;

public:
    const char* name() override { return "Wetter"; }
    bool portraitOK() override { return true; }
    void enter() override {
        takeIncoming();
        if (!data.ok || core::now - data.at > 15 * 60000) startFetch();
    }
    bool animated() override { return true; }  // Wettersymbole sind animiert
    void tick() override {
        if (wantFetch && !plat::backgroundBusy()) startFetch();
        if (incomingReady) { takeIncoming(); core::invalidate(); }
    }

    void detail(Gfx& g, int x, int y, const char* label, const char* val) {
        g.text(x, y, label, F_SMALL, col::MUTE);
        g.text(x, y + 14, val, F_BODYB, col::TEXT);
    }

    void drawNowPortrait(Gfx& g) {
        const WData& w = data;
        ui::weatherIcon(g, w.code, w.day, 62, 120, 76, core::now);
        char b[32];
        snprintf(b, sizeof b, "%.0f°", w.temp);
        if (!strcmp(b, "-0°")) strcpy(b, "0°");
        ui::shadowText(g, 114, 86, b, F_HUGE, col::TEXT);
        g.textFit(16, 170, ui::weatherText(w.code), SCR_W - 80, F_MED, col::TEXT);
        snprintf(b, sizeof b, "Gefühlt %.0f°", w.feels);
        g.text(16, 192, b, F_BODY, col::MUTE);
        std::string sun = "Sonne " + w.sunrise + " – " + w.sunset;
        g.text(16, 212, sun, F_SMALL, col::DIM);
        thermometer(g, 200, 150, 84, w.temp);
        ui::card(g, 10, 244, SCR_W - 20, 70, col::CARD, 10);
        snprintf(b, sizeof b, "%d %%", w.hum);
        detail(g, 24, 250, "Feuchte", b);
        const char* dirs[8] = {"N", "NO", "O", "SO", "S", "SW", "W", "NW"};
        snprintf(b, sizeof b, "%.0f km/h %s", w.wind, dirs[((w.windDir + 22) / 45) % 8]);
        detail(g, 120, 250, "Wind", b);
        snprintf(b, sizeof b, "%.1f mm", w.precip);
        detail(g, 24, 282, "Regen", b);
        snprintf(b, sizeof b, "%.0f hPa", w.pressure);
        detail(g, 120, 282, "Luftdruck", b);
    }

    void drawNow(Gfx& g) {
        if (isPortrait()) { drawNowPortrait(g); return; }
        const WData& w = data;
        ui::weatherIcon(g, w.code, w.day, 62, 112, 84, core::now);
        char b[32];
        snprintf(b, sizeof b, "%.0f°", w.temp);
        if (!strcmp(b, "-0°")) strcpy(b, "0°");
        g.text(122, 74, b, F_HUGE, col::TEXT);
        g.textFit(124, 132, ui::weatherText(w.code), 140, F_MED, col::TEXT);
        snprintf(b, sizeof b, "Gefühlt %.0f°", w.feels);
        g.text(124, 152, b, F_BODY, col::MUTE);
        thermometer(g, 276, 78, 92, w.temp);
        // Details
        ui::card(g, 10, 176, SCR_W - 20, 58, col::CARD, 10);
        snprintf(b, sizeof b, "%d %%", w.hum);
        detail(g, 22, 184, "Feuchte", b);
        const char* dirs[8] = {"N", "NO", "O", "SO", "S", "SW", "W", "NW"};
        snprintf(b, sizeof b, "%.0f km/h %s", w.wind, dirs[((w.windDir + 22) / 45) % 8]);
        detail(g, 86, 184, "Wind", b);
        snprintf(b, sizeof b, "%.1f mm", w.precip);
        detail(g, 186, 184, "Regen", b);
        snprintf(b, sizeof b, "%.0f", w.pressure);
        detail(g, 252, 184, "hPa", b);
        std::string sun = "Sonne " + w.sunrise + " – " + w.sunset;
        g.text(22, 216, sun, F_SMALL, col::DIM);
    }

    void drawHours(Gfx& g) {
        const WData& w = data;
        if (w.nH < 2) return;
        bool P = isPortrait();
        int x0 = 30, x1 = SCR_W - 14, y0 = P ? 140 : 118, y1 = P ? 232 : 182;
        int rainBase = P ? 284 : 218, iconY = P ? 100 : 84, hourY = P ? 290 : 222;
        float mn = 1e9, mx = -1e9;
        for (int i = 0; i < w.nH; i++) { mn = fminf(mn, w.hT[i]); mx = fmaxf(mx, w.hT[i]); }
        if (mx - mn < 4) { float m = (mx + mn) / 2; mn = m - 2; mx = m + 2; }
        auto X = [&](int i) { return x0 + (x1 - x0) * i / (float)(w.nH - 1); };
        auto Y = [&](float t) { return y1 - (y1 - y0) * (t - mn) / (mx - mn); };
        // Regenbalken
        for (int i = 0; i < w.nH; i++) {
            int bh = w.hP[i] * 40 / 100;
            if (bh > 0) g.fillRect((int)X(i) - 2, rainBase - bh, 4, bh, rgb(40, 90, 170));
        }
        g.text(4, rainBase - 14, "Regen", F_SMALL, rgb(90, 150, 230));
        // Gitter
        for (int k = 0; k <= 2; k++) {
            float t = mn + (mx - mn) * k / 2;
            int y = (int)Y(t);
            g.hline(x0, y, x1 - x0, col::CARD);
            char b[8];
            snprintf(b, sizeof b, "%.0f°", t);
            g.text(x0 - 4, y - 7, b, F_SMALL, col::MUTE, AL_RIGHT);
        }
        // Flaeche + Linie
        for (int i = 0; i + 1 < w.nH; i++) {
            float pts[8] = {X(i), Y(w.hT[i]), X(i + 1), Y(w.hT[i + 1]), X(i + 1), (float)y1, X(i), (float)y1};
            g.fillPoly(pts, 4, rgb(30, 50, 92));
        }
        for (int i = 0; i + 1 < w.nH; i++) g.line(X(i), Y(w.hT[i]), X(i + 1), Y(w.hT[i + 1]), 2.5f, col::ACCENT);
        // Symbole und Uhrzeiten alle 4 Stunden
        for (int i = 0; i < w.nH; i += 4) {
            ui::weatherIcon(g, w.hC[i], w.hHour[i] >= 7 && w.hHour[i] <= 17, X(i), (float)iconY, 22, core::now);
            char b[8];
            snprintf(b, sizeof b, "%d°", (int)lroundf(w.hT[i]));
            g.text((int)X(i), (int)Y(w.hT[i]) - 18, b, F_SMALL, col::TEXT, AL_CENTER);
            snprintf(b, sizeof b, "%02d", w.hHour[i]);
            g.text((int)X(i), hourY, b, F_SMALL, col::MUTE, AL_CENTER);
        }
    }

    void drawDays(Gfx& g) {
        const WData& w = data;
        float mn = 1e9, mx = -1e9;
        for (int i = 0; i < w.nD; i++) { mn = fminf(mn, w.dMin[i]); mx = fmaxf(mx, w.dMax[i]); }
        if (mx - mn < 1) mx = mn + 1;
        for (int i = 0; i < w.nD; i++) {
            bool P = isPortrait();
            int y = P ? 80 + i * 33 : 74 + i * 23;
            if (!g.visible(0, y, SCR_W, 23)) continue;
            g.text(14, y + 3, i == 0 ? "Heute" : WDN[w.dWday[i]], F_BODYB, col::TEXT);
            ui::weatherIcon(g, w.dCode[i], true, 76, y + 11, 22, core::now);
            char b[12];
            if (w.dRain[i] >= 20 && !P) {
                snprintf(b, sizeof b, "%d%%", w.dRain[i]);
                g.text(100, y + 4, b, F_SMALL, rgb(100, 170, 255));
            }
            snprintf(b, sizeof b, "%.0f°", w.dMin[i]);
            g.text(P ? 114 : 160, y + 3, b, F_BODY, col::MUTE, AL_RIGHT);
            snprintf(b, sizeof b, "%.0f°", w.dMax[i]);
            g.text(SCR_W - 14, y + 3, b, F_BODYB, col::TEXT, AL_RIGHT);
            int bx = P ? 120 : 168, bw = SCR_W - 52 - bx;
            int a = bx + (int)(bw * (w.dMin[i] - mn) / (mx - mn));
            int e = bx + (int)(bw * (w.dMax[i] - mn) / (mx - mn));
            g.fillRoundRect(bx, y + 9, bw, 5, 2, col::CARD2);
            int ww = e - a < 6 ? 6 : e - a;
            g.setClip(a, y + 9, ww, 5);
            g.gradientH(a, y + 9, ww, 5, tempColor(w.dMin[i]), tempColor(w.dMax[i]));
            g.resetClip();
        }
    }

    void draw(Gfx& g) override {
        std::string t = "Wetter · " + city();
        ui::header(g, t.c_str());
        const char* tabs[3] = {"Jetzt", "24 Stunden", "7 Tage"};
        int tw = (SCR_W - 44) / 3;
        for (int i = 0; i < 3; i++) ui::pill(g, 14 + i * (tw + 8), 42, tw, 22, tabs[i], tab == i);
        if (!data.ok) {
            if (state == 1) {
                ui::spinner(g, SCR_W / 2, 140, 14, col::ACCENT);
                g.text(SCR_W / 2, 166, "Lade Wetter ...", F_BODY, col::MUTE, AL_CENTER);
            } else if (plat::wifiState() != plat::NET_CONNECTED) {
                ui::emptyState(g, "Kein WLAN", "Verbinde den CYD unter Einstellungen → WLAN mit dem Internet.", 110);
            } else {
                ui::emptyState(g, "Keine Wetterdaten", "Tippe hier, um es erneut zu versuchen.", 110);
            }
            return;
        }
        if (tab == 0) drawNow(g);
        else if (tab == 1) drawHours(g);
        else drawDays(g);
    }

    void onTouch(const TouchEv& e) override {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type != TouchEv::TAP) return;
        if (e.y >= 38 && e.y < 68) {
            int t = (e.x - 14) / ((SCR_W - 44) / 3 + 8);
            if (t >= 0 && t < 3) tab = t;
        } else if (!data.ok && state != 1) {
            startFetch();
        }
        core::invalidate();
    }
};
Weather inst;
}  // namespace

App* apps::weather() { return &inst; }

bool apps::weatherSummary(int& t, int& c, bool& d) {
    takeIncoming();
    static uint32_t lastTry = 0;
    // im Hintergrund alle 15 min aktualisieren (auch fuer den Startbildschirm)
    if (wantFetch && !plat::backgroundBusy()) startFetch();
    if ((!data.ok || core::now - data.at > 15 * 60000) && (lastTry == 0 || core::now - lastTry > 60000) &&
        plat::wifiState() == plat::NET_CONNECTED && !plat::backgroundBusy()) {
        lastTry = core::now;
        startFetch();
    }
    if (!data.ok) return false;
    t = (int)lroundf(data.temp);
    c = data.code;
    d = data.day;
    return true;
}
