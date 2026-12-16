// PC-Simulation der Plattform: rendert in einen Framebuffer, Zeit ist virtuell,
// Netzwerkantworten kommen aus host/fixtures/.
#include "../src/plat.h"
#include "../src/gfx.h"
#include <map>
#include <string>
#include <vector>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

uint16_t g_fb[320 * 240];
bool g_touchDown = false;
int g_touchX = 0, g_touchY = 0;
static uint32_t g_ms = 1000;
static uint16_t bands[2][BAND_PIXELS];
static int bandIdx = 0;
static std::map<std::string, std::string> kv = {{"tcal", "1"}};
std::string g_fixtureDir = "host/fixtures";
bool g_wifi = true;

namespace plat {
void begin() {}
uint32_t millis() { return g_ms; }
void sleepMs(uint32_t ms) { g_ms += ms; }
uint32_t randomU32() { return (uint32_t)rand() * 2654435761u ^ (uint32_t)rand(); }
uint32_t freeHeap() { return 180000; }
uint32_t largestBlock() { return 110000; }
void frameBegin() {}
uint16_t* bandBuffer() { bandIdx ^= 1; return bands[bandIdx]; }
void pushBand(int y, uint16_t* b) {
    for (int i = 0; i < BAND_PIXELS; i++) {
        uint16_t v = b[i];
        g_fb[y * SCR_W + i] = (uint16_t)((v >> 8) | (v << 8));
    }
}
void frameEnd() {}
static int curRot = 0;
void setRotation(int r) { curRot = r; setScreenPortrait(r != 0); }
int rotation() { return curRot; }
void pushRect(int x, int y, int w, int h, const uint16_t* px) {
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            if (x + i >= 0 && x + i < SCR_W && y + j >= 0 && y + j < SCR_H) g_fb[(y + j) * SCR_W + x + i] = px[j * w + i];
}
void setBacklight(uint8_t) {}
bool touchRead(int& x, int& y) { x = g_touchX; y = g_touchY; return g_touchDown; }
bool touchRaw(int& rx, int& ry) { rx = g_touchX * 12; ry = g_touchY * 15; return g_touchDown; }
void setTouchCalibration(int, int, int, int, int) {}
int32_t getInt(const char* key, int32_t def) {
    auto it = kv.find(key);
    return it == kv.end() ? def : atoi(it->second.c_str());
}
void putInt(const char* key, int32_t v) { kv[key] = std::to_string(v); }
std::string getStr(const char* key, const char* def) {
    auto it = kv.find(key);
    return it == kv.end() ? def : it->second;
}
void putStr(const char* key, const std::string& v) { kv[key] = v; }
void removeKey(const char* key) { kv.erase(key); }
void tone(uint32_t) {}
void led(bool, bool, bool) {}
bool timeValid() { return true; }
void localTime(struct tm& t) {
    memset(&t, 0, sizeof t);
    uint32_t s = g_ms / 1000 + 14 * 3600 + 5 * 60;
    t.tm_year = 126; t.tm_mon = 11; t.tm_mday = 15; t.tm_wday = 2;
    t.tm_hour = (s / 3600) % 24; t.tm_min = (s / 60) % 60; t.tm_sec = s % 60;
}
WifiState wifiState() { return g_wifi ? NET_CONNECTED : NET_OFF; }
std::string wifiSsid() { return g_wifi ? "FRITZ!Box 7590" : ""; }
std::string wifiIp() { return g_wifi ? "192.168.178.42" : ""; }
int wifiRssi() { return -58; }
void wifiConnect(const std::string&, const std::string&) {}
static bool portal = false;
void wifiStartPortal() { portal = true; }
void wifiStopPortal() { portal = false; }
bool wifiPortalActive() { return portal; }
void serviceNetwork() {}

bool Reader::find(const char* s) {
    size_t n = strlen(s), m = 0;
    while (true) {
        int c = read();
        if (c < 0) return false;
        if (c == s[m]) { if (++m == n) return true; }
        else m = (c == s[0]) ? 1 : 0;
    }
}
int Reader::skipUntil(const char* stops) {
    while (true) {
        int c = read();
        if (c < 0) return -1;
        if (strchr(stops, c)) return c;
    }
}

class FileReader : public Reader {
public:
    FILE* f;
    explicit FileReader(FILE* f) : f(f) {}
    int read() override { return fgetc(f); }
    size_t readBytes(char* b, size_t n) override { return fread(b, 1, n, f); }
};

static std::string fixtureFor(const std::string& url) {
    // einfache Zuordnung URL-Teil -> Datei
    static const char* map[][2] = {
        {"api2u/inland/meldung", "article.json"},
        {"tagesschau.de/api2u", "news.json"},
        {"open-meteo.com/v1/forecast", "weather.json"},
        {"geocoding-api", "geo.json"},
        {"russianwarship", "rwr.json"},
        {"kriege.json", "kriege.json"},
        {"tankerkoenig", "fuel.json"},
        {"XML_STOPFINDER_REQUEST", "efasf.json"},
        {"XML_DM_REQUEST", "efadm.json"},
        {"XML_TRIP_REQUEST2", "efatrip.json"},
        {"getbltable", "bltable.json"},
        {"getmatchdata", "blmatches.json"},
        {"brightsky.dev/alerts", "alerts.json"},
        {"s31fg.json", "pollen.json"},
        {"videos/list.json", "videos.json"},
        {"/frame?", "browser.jpg"},
        {"duckduckgo.com/lite", "ddg.html"},
        {"wikipedia.org", "wiki.html"},
        {":8090/info", "rbinfo.json"},
        {".mjpeg", "video.mjpeg"},
        {"thumb", "thumb.jpg"},
        {".jpg", "image.jpg"},
        {"wsrv.nl", "image.jpg"},
    };
    for (auto& m : map)
        if (url.find(m[0]) != std::string::npos) return g_fixtureDir + "/" + m[1];
    return "";
}

int httpGet(const std::string& url, const std::function<void(Reader&, int)>& cb) {
    std::string fn = fixtureFor(url);
    FILE* f = fn.empty() ? nullptr : fopen(fn.c_str(), "rb");
    fprintf(stderr, "[http] %s -> %s\n", url.c_str(), f ? fn.c_str() : "404");
    if (!f) return 404;
    fseek(f, 0, SEEK_END);
    long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    FileReader r(f);
    cb(r, (int)len);
    fclose(f);
    return 200;
}

int httpGetBuffer(const std::string& url, uint8_t** out, size_t* len, size_t maxLen) {
    int code = httpGet(url, [&](Reader& r, int cl) {
        size_t n = cl > 0 ? (size_t)cl : maxLen;
        if (n > maxLen) n = maxLen;
        *out = (uint8_t*)malloc(n);
        *len = r.readBytes((char*)*out, n);
    });
    return code;
}

std::string findService(const char*) { return ""; }
static std::vector<uint8_t> gFlash;
const uint8_t* flashRemap() {
    if (gFlash.empty()) gFlash.assign(917504, 0xFF);
    return gFlash.data();
}
void flashErase(size_t off, size_t len) {
    flashRemap();
    if (off + len <= gFlash.size()) memset(gFlash.data() + off, 0xFF, len);
}
void flashWrite(size_t off, const void* d, size_t n) {
    flashRemap();
    if (off + n <= gFlash.size()) memcpy(gFlash.data() + off, d, n);
}
void httpUserAgent(const char*) {}
void httpFollow(bool) {}
std::string httpLocation() { return ""; }

void runInBackground(std::function<void()> job) { job(); }
bool backgroundBusy() { return false; }
void lock() {}
void unlock() {}
}  // namespace plat
