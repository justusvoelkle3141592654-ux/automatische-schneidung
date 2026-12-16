#include "perso.h"
#include "plat.h"
#include "ui.h"
#include "core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

namespace col {
uint16_t ACCENT = rgb(82, 140, 255);
uint16_t ACCENT2 = rgb(130, 96, 255);
}  // namespace col

namespace perso {
int wall = W_CAT;
int wallDim = 0;
int wallSrc = -1;
int tileStyle = 0;
bool greet = false;
std::string name;
int newsTab = 0;
bool nightOn = false;
int nightFrom = 22 * 60, nightTo = 6 * 60 + 30, nightBright = 30;

const uint32_t ACCENTS[NACCENT] = {0x528CFF, 0x8A63FF, 0x1EC3C8, 0x34C878, 0xFF9A2E, 0xFF5468, 0xFF5FB4, 0xE6BE3C};
const char* const ACCENT_NAMES[NACCENT] = {"Blau", "Violett", "Türkis", "Grün", "Orange", "Rot", "Pink", "Gold"};

static uint32_t acc = 0x528CFF;
static bool lastNight = false;

static void applyAccent() {
    int r = (acc >> 16) & 255, g = (acc >> 8) & 255, b = acc & 255;
    col::ACCENT = rgb(r, g, b);
    // zweite Farbe fuer Verlaeufe: etwas dunkler und Richtung Violett verschoben
    col::ACCENT2 = rgb((r * 3 + 130) / 5, (g * 3 + 60) / 5, (b * 3 + 255) / 5);
}

void load() {
    wall = plat::getInt("wall", 1);
    if (wall < 0 || wall > 3) wall = 1;
    wallDim = plat::getInt("wallDim", 0) & 3;
    wallSrc = plat::getInt("wallSrc", -1);
    tileStyle = plat::getInt("tiles", 0);
    if (tileStyle < 0 || tileStyle > 2) tileStyle = 0;
    greet = plat::getInt("greet", 0) != 0;
    name = plat::getStr("name", "");
    newsTab = plat::getInt("newsTab", 0);
    nightOn = plat::getInt("nightOn", 0) != 0;
    nightFrom = plat::getInt("nightFrom", 22 * 60);
    nightTo = plat::getInt("nightTo", 6 * 60 + 30);
    nightBright = plat::getInt("nightBr", 30);
    uint32_t a;
    if (parseHex(plat::getStr("accent", "").c_str(), a)) acc = a;
    applyAccent();
}

void setWall(int w) {
    if (w < 0 || w > 3) return;
    wall = w;
    plat::putInt("wall", w);
    core::invalidate();
}
void setWallDim(int d) { wallDim = d < 0 ? 0 : (d > 3 ? 3 : d); plat::putInt("wallDim", wallDim); core::invalidate(); }
void setWallSrc(int s) { wallSrc = s; plat::putInt("wallSrc", s); }
void setTileStyle(int s) { if (s >= 0 && s <= 2) { tileStyle = s; plat::putInt("tiles", s); core::invalidate(); } }
void setGreet(bool on) { greet = on; plat::putInt("greet", on ? 1 : 0); core::invalidate(); }
void setName(const std::string& n) {
    name = n.substr(0, 24);
    plat::putStr("name", name);
    core::invalidate();
}
void setNewsTab(int t) { newsTab = t < 0 ? 0 : (t > 5 ? 5 : t); plat::putInt("newsTab", newsTab); }
void setNight(bool on, int from, int to, int bright) {
    nightOn = on;
    nightFrom = ((from % 1440) + 1440) % 1440;
    nightTo = ((to % 1440) + 1440) % 1440;
    nightBright = bright < 5 ? 5 : (bright > 255 ? 255 : bright);
    plat::putInt("nightOn", on ? 1 : 0);
    plat::putInt("nightFrom", nightFrom);
    plat::putInt("nightTo", nightTo);
    plat::putInt("nightBr", nightBright);
    lastNight = !nightActive();  // beim naechsten tick() neu anwenden
}
void setAccent(uint32_t c) {
    acc = c & 0xFFFFFF;
    plat::putStr("accent", accentHex());
    applyAccent();
    core::invalidate();
}
uint32_t accent() { return acc; }
std::string accentHex() {
    char b[8];
    snprintf(b, sizeof b, "#%06x", (unsigned)acc);
    return b;
}
bool parseHex(const char* s, uint32_t& out) {
    if (!s) return false;
    if (*s == '#') s++;
    if (strlen(s) != 6) return false;
    for (int i = 0; i < 6; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    out = (uint32_t)strtoul(s, nullptr, 16);
    return true;
}
int accentIndex() {
    for (int i = 0; i < NACCENT; i++) if (ACCENTS[i] == acc) return i;
    return -1;
}

bool nightActive() {
    if (!nightOn || !plat::timeValid() || nightFrom == nightTo) return false;
    struct tm t;
    plat::localTime(t);
    int m = t.tm_hour * 60 + t.tm_min;
    if (nightFrom < nightTo) return m >= nightFrom && m < nightTo;
    return m >= nightFrom || m < nightTo;  // ueber Mitternacht
}
int brightness() {
    int b = plat::getInt("bright", 255);
    if (nightActive() && nightBright < b) b = nightBright;
    return b;
}
void tick() {
    static uint32_t last = 0;
    if (core::now - last < 5000) return;
    last = core::now;
    bool n = nightActive();
    if (n == lastNight) return;
    lastNight = n;
    App* a = core::current();
    if (a && !strcmp(a->name(), "Nachtuhr")) return;  // die Nachtuhr regelt selbst
    plat::setBacklight((uint8_t)brightness());
}

std::string greeting() {
    if (!greet) return "";
    const char* g = "Hallo";
    if (plat::timeValid()) {
        struct tm t;
        plat::localTime(t);
        int h = t.tm_hour;
        g = h < 5 ? "Gute Nacht" : h < 11 ? "Guten Morgen" : h < 14 ? "Mahlzeit" : h < 18 ? "Guten Tag" : h < 22 ? "Guten Abend" : "Gute Nacht";
    }
    std::string s = g;
    if (!name.empty()) s += ", " + name;
    return s;
}
}  // namespace perso
