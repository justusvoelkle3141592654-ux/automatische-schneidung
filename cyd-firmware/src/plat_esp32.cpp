// ESP32-2432S028R ("CYD"): Display per DMA, Touch, NVS, WLAN, Webserver, HTTP.
#ifdef ARDUINO
#include "plat.h"
#include "gfx.h"
#include "notes_store.h"
#include "core.h"
#include "textutil.h"
#include "ui.h"
#include "apps.h"
#include "perso.h"
#include "store.h"
#include "webapp.h"
#include <Arduino.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <WebServer.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <XPT2046_Touchscreen.h>
#include <ArduinoJson.h>
#include <esp_heap_caps.h>
#include <esp_partition.h>
#include <esp_spi_flash.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

#define TOUCH_CS 33
#define TOUCH_IRQ 36
#define TOUCH_CLK 25
#define TOUCH_MOSI 32
#define TOUCH_MISO 39
#define BL_PIN 21
#define SPK_PIN 26
#define LED_R 4
#define LED_G 16
#define LED_B 17

static TFT_eSPI tft;
static SPIClass touchSPI(VSPI);
static XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);
static Preferences prefs;
static WebServer server(80);
static DNSServer dns;
static uint16_t* bands[2];
static int bandIdx = 0;
static bool dmaOk = false;
static int curRot = 0;
static int cSwap = 0, cXa = 200, cXb = 3700, cYa = 240, cYb = 3800;

static SemaphoreHandle_t mtx;
static QueueHandle_t jobQ;
static volatile bool busy = false;

static plat::WifiState wstate = plat::NET_OFF;
static uint32_t wConnStart = 0;
static bool portal = false;
static bool serverStarted = false;
static bool ntpStarted = false;

static void setupWeb();

// ── Bilder im Flash (siehe store.h): liegen roh in der (sonst ungenutzten)
// "spiffs"-Partition und werden per mmap direkt gelesen (kein RAM noetig).
static const esp_partition_t* flashPart = nullptr;
static const uint8_t* flashPtr = nullptr;
static spi_flash_mmap_handle_t flashHandle;

namespace plat {
const uint8_t* flashRemap() {
    if (flashPtr) { spi_flash_munmap(flashHandle); flashPtr = nullptr; }
    if (!flashPart) flashPart = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, nullptr);
    if (!flashPart || flashPart->size < store::TOTAL) return nullptr;
    const void* p = nullptr;
    if (esp_partition_mmap(flashPart, 0, store::TOTAL, SPI_FLASH_MMAP_DATA, &p, &flashHandle) == ESP_OK) flashPtr = (const uint8_t*)p;
    return flashPtr;
}
void flashErase(size_t off, size_t len) { if (flashPart) esp_partition_erase_range(flashPart, off, len); }
void flashWrite(size_t off, const void* d, size_t n) { if (flashPart) esp_partition_write(flashPart, off, d, n); }
}  // namespace plat

// Upload: POST /api/wall?o=0 (quer) bzw. o=1 (hoch), genau 153600 Bytes RGB565
static bool upOk = false;
static void wallUpload() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) { upOk = false; store::beginWall(server.arg("o").toInt() == 1); }
    else if (up.status == UPLOAD_FILE_WRITE) store::write(up.buf, up.currentSize);
    else if (up.status == UPLOAD_FILE_END) upOk = store::end();
    else if (up.status == UPLOAD_FILE_ABORTED) store::abort();
}
// Upload: POST /api/photo?i=0..9 (i fehlt = erster freier Platz), JPEG bis 56 KB
static int photoSlot = -1;
static void photoUpload() {
    HTTPUpload& up = server.upload();
    if (up.status == UPLOAD_FILE_START) {
        upOk = false;
        photoSlot = server.hasArg("i") ? server.arg("i").toInt() : store::firstFree();
        if (photoSlot < 0 || photoSlot >= store::NPHOTO || !store::beginPhoto(photoSlot)) photoSlot = -1;
    } else if (photoSlot >= 0 && up.status == UPLOAD_FILE_WRITE) store::write(up.buf, up.currentSize);
    else if (photoSlot >= 0 && up.status == UPLOAD_FILE_END) upOk = store::end();
    else if (photoSlot >= 0 && up.status == UPLOAD_FILE_ABORTED) store::abort();
}

namespace plat {

static void worker(void*) {
    std::function<void()>* job;
    for (;;) {
        if (xQueueReceive(jobQ, &job, portMAX_DELAY) == pdTRUE) {
            (*job)();
            delete job;
            busy = uxQueueMessagesWaiting(jobQ) > 0;
        }
    }
}

void begin() {
    Serial.begin(115200);
    prefs.begin("cyd", false);
    pinMode(LED_R, OUTPUT); pinMode(LED_G, OUTPUT); pinMode(LED_B, OUTPUT);
    led(false, false, false);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(BL_PIN, 5000, 8);
    ledcAttach(SPK_PIN, 2000, 8);
#else
    ledcSetup(1, 5000, 8);
    ledcAttachPin(BL_PIN, 1);
    ledcSetup(2, 2000, 8);
    ledcAttachPin(SPK_PIN, 2);
#endif
    setBacklight(255);
    tft.init();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    bands[0] = (uint16_t*)heap_caps_malloc(BAND_PIXELS * 2, MALLOC_CAP_DMA);
    bands[1] = (uint16_t*)heap_caps_malloc(BAND_PIXELS * 2, MALLOC_CAP_DMA);
    dmaOk = tft.initDMA();
    touchSPI.begin(TOUCH_CLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
    touch.begin(touchSPI);
    touch.setRotation(0);
    mtx = xSemaphoreCreateMutex();
    jobQ = xQueueCreate(8, sizeof(void*));
    xTaskCreatePinnedToCore(worker, "net", 16384, nullptr, 1, nullptr, 0);
    WiFi.persistent(false);
    WiFi.setHostname("cyd");
    std::string ss = getStr("wssid", ""), pw = getStr("wpass", "");
    if (!ss.empty()) {
        WiFi.mode(WIFI_STA);
        WiFi.begin(ss.c_str(), pw.c_str());
        wstate = NET_CONNECTING;
        wConnStart = ::millis();
    }
}

uint32_t millis() { return ::millis(); }
void sleepMs(uint32_t ms) { delay(ms); }
uint32_t randomU32() { return esp_random(); }
uint32_t freeHeap() { return ESP.getFreeHeap(); }
uint32_t largestBlock() { return heap_caps_get_largest_free_block(MALLOC_CAP_8BIT); }

void frameBegin() { tft.startWrite(); }
uint16_t* bandBuffer() {
    bandIdx ^= 1;
    return bands[bandIdx];
}
void pushBand(int y, uint16_t* b) {
    if (dmaOk) tft.pushImageDMA(0, y, SCR_W, BAND_H, b);
    else tft.pushImage(0, y, SCR_W, BAND_H, b);
}
void frameEnd() {
    if (dmaOk) tft.dmaWait();
    tft.endWrite();
}
void pushRect(int x, int y, int w, int h, const uint16_t* px) {
    tft.startWrite();
    tft.setSwapBytes(true);
    tft.pushImage(x, y, w, h, (uint16_t*)px);
    tft.setSwapBytes(false);
    tft.endWrite();
}
void setBacklight(uint8_t level) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(BL_PIN, level);
#else
    ledcWrite(1, level);
#endif
}

bool touchRaw(int& rx, int& ry) {
    if (!touch.touched()) return false;
    TS_Point p = touch.getPoint();
    if (p.z < 300) return false;
    rx = p.x; ry = p.y;
    return true;
}
bool touchRead(int& x, int& y) {
    int rx, ry;
    if (!touchRaw(rx, ry)) return false;
    int xs = cSwap ? ry : rx, ys = cSwap ? rx : ry;
    int lx = map(xs, cXa, cXb, 40, 280);  // Kalibrierung gilt fuer Querformat
    int ly = map(ys, cYa, cYb, 40, 200);
    lx = constrain(lx, 0, 319);
    ly = constrain(ly, 0, 239);
    if (curRot == 1) { x = 239 - ly; y = lx; }        // Hochformat
    else if (curRot == 2) { x = ly; y = 319 - lx; }   // Hochformat gedreht
    else { x = lx; y = ly; }
    return true;
}
void setRotation(int r) {
    curRot = r;
    tft.setRotation(r == 1 ? 0 : (r == 2 ? 2 : 1));
    setScreenPortrait(r != 0);
}
int rotation() { return curRot; }
void setTouchCalibration(int s, int xa, int xb, int ya, int yb) { cSwap = s; cXa = xa; cXb = xb; cYa = ya; cYb = yb; }

int32_t getInt(const char* key, int32_t def) {
    if (!prefs.isKey(key)) return def;
    PreferenceType t = prefs.getType(key);
    if (t == PT_I32) return prefs.getInt(key, def);
    if (t == PT_U8) return prefs.getUChar(key, def);  // alte Bool-Werte
    return def;
}
void putInt(const char* key, int32_t v) {
    if (prefs.isKey(key) && prefs.getType(key) != PT_I32) prefs.remove(key);
    prefs.putInt(key, v);
}
std::string getStr(const char* key, const char* def) {
    if (!prefs.isKey(key)) return def;
    return std::string(prefs.getString(key, def).c_str());
}
void putStr(const char* key, const std::string& v) {
    if (prefs.isKey(key) && prefs.getType(key) != PT_STR) prefs.remove(key);
    prefs.putString(key, v.c_str());
}
void removeKey(const char* key) { prefs.remove(key); }

void tone(uint32_t f) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    if (f) ledcWriteTone(SPK_PIN, f); else ledcWrite(SPK_PIN, 0);
#else
    if (f) ledcWriteTone(2, f); else ledcWrite(2, 0);
#endif
}
void led(bool r, bool g, bool b) {  // LEDs sind low-aktiv
    digitalWrite(LED_R, r ? LOW : HIGH);
    digitalWrite(LED_G, g ? LOW : HIGH);
    digitalWrite(LED_B, b ? LOW : HIGH);
}

bool timeValid() { return time(nullptr) > 1700000000; }
void localTime(struct tm& out) {
    time_t t = time(nullptr);
    localtime_r(&t, &out);
}

WifiState wifiState() { return wstate; }
std::string wifiSsid() { return std::string(WiFi.SSID().c_str()); }
std::string wifiIp() { return std::string(WiFi.localIP().toString().c_str()); }
int wifiRssi() { return WiFi.RSSI(); }

void wifiConnect(const std::string& ssid, const std::string& pass) {
    putStr("wssid", ssid);
    putStr("wpass", pass);
    WiFi.mode(portal ? WIFI_AP_STA : WIFI_STA);
    WiFi.disconnect();
    WiFi.begin(ssid.c_str(), pass.c_str());
    wstate = NET_CONNECTING;
    wConnStart = ::millis();
}

void wifiStartPortal() {
    if (portal) return;
    portal = true;
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP("CYD-Setup");
    dns.start(53, "*", WiFi.softAPIP());  // jede Adresse -> Einrichtungsseite
    setupWeb();
}
void wifiStopPortal() {
    if (!portal) return;
    portal = false;
    dns.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
}
bool wifiPortalActive() { return portal; }

void serviceNetwork() {
    if (wstate == NET_CONNECTING) {
        if (WiFi.status() == WL_CONNECTED) {
            wstate = NET_CONNECTED;
            core::invalidate();
            if (!ntpStarted) {
                ntpStarted = true;
                configTzTime("CET-1CEST,M3.5.0,M10.5.0/3", "pool.ntp.org", "time.nist.gov");
            }
            MDNS.begin("cyd");
            MDNS.addService("http", "tcp", 80);
            setupWeb();
        } else if (::millis() - wConnStart > 20000) {
            wstate = NET_FAILED;
            core::invalidate();
        }
    } else if (wstate == NET_CONNECTED && WiFi.status() != WL_CONNECTED) {
        wstate = NET_CONNECTING;  // WLAN-Treiber verbindet selbst neu
        wConnStart = ::millis();
    } else if (wstate == NET_FAILED && ::millis() - wConnStart > 60000 && !getStr("wssid", "").empty()) {
        WiFi.reconnect();
        wstate = NET_CONNECTING;
        wConnStart = ::millis();
    }
    if (portal) dns.processNextRequest();
    if (serverStarted) server.handleClient();
}

// ── HTTP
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

class StreamReader : public Reader {
public:
    Stream* s;
    explicit StreamReader(Stream* s) : s(s) {}
    int read() override {
        uint32_t t0 = ::millis();
        while (!s->available()) {
            if (::millis() - t0 > 8000) return -1;
            WiFiClient* c = static_cast<WiFiClient*>(s);
            if (!c->connected() && !s->available()) return -1;
            delay(1);
        }
        return s->read();
    }
    size_t readBytes(char* b, size_t n) override {
        size_t got = 0;
        while (got < n) {
            int c = read();
            if (c < 0) break;
            b[got++] = (char)c;
            size_t av = s->available();
            if (av > 0) {
                size_t k = s->readBytes(b + got, std::min(av, n - got));
                got += k;
            }
        }
        return got;
    }
};

static std::string gUA;
static bool gFollow = true;
static std::string gLocation;
void httpUserAgent(const char* ua) { gUA = ua ? ua : ""; }
void httpFollow(bool f) { gFollow = f; }
std::string httpLocation() { return gLocation; }

int httpGet(const std::string& url, const std::function<void(Reader&, int)>& cb) {
    if (WiFi.status() != WL_CONNECTED) return -1;
    WiFiClientSecure* sec = nullptr;
    WiFiClient* plain = nullptr;
    HTTPClient http;
    http.setTimeout(10000);
    http.useHTTP10(true);  // kein "chunked" -> Datenstrom direkt lesbar
    http.setFollowRedirects(gFollow ? HTTPC_STRICT_FOLLOW_REDIRECTS : HTTPC_DISABLE_FOLLOW_REDIRECTS);
    gLocation.clear();
    http.setUserAgent(gUA.empty() ? "CYD-MiniApps/7.0" : gUA.c_str());
    bool ok;
    if (url.rfind("https", 0) == 0) {
        sec = new WiFiClientSecure();
        sec->setInsecure();
        ok = http.begin(*sec, url.c_str());
    } else {
        plain = new WiFiClient();
        ok = http.begin(*plain, url.c_str());
    }
    int code = -1;
    if (ok) {
        const char* hk[] = {"Location"};
        http.collectHeaders(hk, 1);
        code = http.GET();
        if (code >= 300 && code < 400) gLocation = http.header("Location").c_str();
        if (code == 200) {
            StreamReader r(http.getStreamPtr());
            cb(r, http.getSize());
        }
        http.end();
    }
    delete sec;
    delete plain;
    return code;
}

std::string findService(const char* service) {
    if (WiFi.status() != WL_CONNECTED) return "";
    int n = MDNS.queryService(service, "tcp");
    if (n <= 0) return "";
    char b[40];
    snprintf(b, sizeof b, "%s:%u", MDNS.IP(0).toString().c_str(), (unsigned)MDNS.port(0));
    return b;
}

int httpGetBuffer(const std::string& url, uint8_t** out, size_t* len, size_t maxLen) {
    *out = nullptr;
    *len = 0;
    return httpGet(url, [&](Reader& r, int cl) {
        size_t cap = cl > 0 ? (size_t)cl : maxLen;
        if (cap > maxLen) cap = maxLen;
        uint8_t* b = (uint8_t*)malloc(cap);
        if (!b) return;
        *len = r.readBytes((char*)b, cap);
        *out = b;
    });
}

void runInBackground(std::function<void()> job) {
    busy = true;
    auto* p = new std::function<void()>(std::move(job));
    if (xQueueSend(jobQ, &p, 0) != pdTRUE) delete p;
}
bool backgroundBusy() { return busy; }
void lock() { xSemaphoreTake(mtx, portMAX_DELAY); }
void unlock() { xSemaphoreGive(mtx); }

}  // namespace plat

// ───────────────────────────────── Webseiten (Einrichtung, Notizen, Ort, Schluessel)
static String esc(const String& s) {
    String o;
    for (size_t i = 0; i < s.length(); i++) {
        char c = s[i];
        if (c == '<') o += "&lt;";
        else if (c == '>') o += "&gt;";
        else if (c == '&') o += "&amp;";
        else if (c == '"') o += "&quot;";
        else o += c;
    }
    return o;
}

static const char* CSS =
    "<meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<style>body{font-family:system-ui,sans-serif;background:#0a0e1a;color:#ecf0f8;margin:0;padding:18px;max-width:560px}"
    "h1{font-size:1.4rem;color:#528cff}h2{font-size:1.05rem;margin-top:26px}"
    ".c{background:#181f34;border-radius:12px;padding:14px;margin:10px 0}"
    "input,textarea,select{width:100%;box-sizing:border-box;padding:10px;margin:6px 0;border-radius:8px;border:1px solid #2e395a;"
    "background:#0a0e1a;color:#ecf0f8;font-size:1rem}textarea{min-height:90px}"
    "button{background:#528cff;color:#fff;border:0;border-radius:8px;padding:10px 16px;font-size:1rem;margin-top:6px}"
    ".del{background:#ff5460}small{color:#8c96af}a{color:#528cff}</style>";

static void pageWifiForm() {
    String h = String("<!doctype html><html><head>") + CSS + "<title>CYD einrichten</title></head><body>";
    h += "<h1>CYD – WLAN einrichten</h1><div class='c'><form method='POST' action='/wifi'>";
    h += "<label>WLAN</label><select name='ssid'>";
    int n = WiFi.scanNetworks();
    for (int i = 0; i < n && i < 20; i++) h += "<option>" + esc(WiFi.SSID(i)) + "</option>";
    h += "</select><small>Nicht dabei? Name hier eintippen:</small><input name='ssid2' placeholder='WLAN-Name (optional)'>";
    h += "<label>Passwort</label><input name='pass' type='password'>";
    h += "<button>Verbinden</button></form></div>";
    h += "<p><small>Nach dem Verbinden ist diese Seite im Heimnetz unter <b>http://cyd.local</b> erreichbar "
         "(Notizen, Wetter-Ort, Sprit-Schlüssel).</small></p></body></html>";
    server.send(200, "text/html", h);
}

static void pageApp() {
    if (plat::wifiPortalActive() && WiFi.status() != WL_CONNECTED) { pageWifiForm(); return; }
    server.sendHeader("Content-Encoding", "gzip");
    server.sendHeader("Cache-Control", "no-cache");
    server.send_P(200, "text/html", (const char*)WEBAPP_GZ, WEBAPP_GZ_LEN);
}

// ── JSON-Schnittstelle fuer die Begleit-App (Browser, HTML-Datei, Android-App)
static void cors() {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Private-Network", "true");
}
static void sendJson(const JsonDocument& doc) {
    String out;
    serializeJson(doc, out);
    cors();
    server.send(200, "application/json", out);
}
static void apiState() {
    std::string cal = apps::calendarExport();
    size_t total = cal.size() + 2048;
    for (int i = 0; i < notes::count(); i++) total += notes::text(i).size() + 48;
    DynamicJsonDocument doc(total + 4096);
    doc["version"] = "7.3";
    doc["ssid"] = WiFi.SSID().c_str();
    doc["ip"] = WiFi.localIP().toString().c_str();
    doc["rssi"] = WiFi.RSSI();
    doc["heap"] = plat::freeHeap();
    doc["city"] = plat::getStr("city", "Jülich");
    doc["bright"] = plat::getInt("bright", 255);
    doc["sound"] = plat::getInt("sound", 1);
    doc["rot"] = core::rotationPref();
    doc["wall"] = perso::wall;
    doc["wallCustom"] = store::wallpaper(false) != nullptr;
    doc["wallDim"] = perso::wallDim;
    doc["wallSrc"] = perso::wallSrc;
    doc["accent"] = perso::accentHex();
    doc["tileStyle"] = perso::tileStyle;
    doc["name"] = perso::name;
    doc["greet"] = perso::greet ? 1 : 0;
    doc["newsTab"] = perso::newsTab;
    doc["nightOn"] = perso::nightOn ? 1 : 0;
    doc["nightFrom"] = perso::nightFrom;
    doc["nightTo"] = perso::nightTo;
    doc["nightBright"] = perso::nightBright;
    doc["shortcuts"] = plat::getStr("shortcuts", "");
    doc["store"] = store::available();
    JsonArray ph = doc.createNestedArray("photos");
    for (int i = 0; i < store::NPHOTO; i++) {
        size_t l;
        ph.add(store::photo(i, l) ? (int)l : 0);
    }
    doc["apps"] = plat::getStr("apps", "");
    JsonArray tl = doc.createNestedArray("tiles");
    for (int i = 0; i < apps::tileCount(); i++) {
        JsonObject o = tl.createNestedObject();
        o["k"] = apps::tileKey(i);
        o["l"] = apps::tileLabel(i);
    }
    doc["saver"] = core::saverMinutes();
    doc["tkkey"] = !plat::getStr("tkkey", "").empty();
    doc["bstn"] = plat::getStr("bstn", "Jülich;Düren;Jülich Nord");
    doc["bcon"] = plat::getStr("bcon", "Jülich Nord>Düren;Düren>Jülich Nord");
    doc["rbhost"] = plat::getStr("rbhost", "");
    doc["blteam"] = plat::getInt("blteam", 0);
    doc["pollreg"] = plat::getInt("pollreg", 41);
    doc["cal"] = cal;
    JsonArray n = doc.createNestedArray("notes");
    for (int i = 0; i < notes::count(); i++) {
        JsonObject o = n.createNestedObject();
        o["t"] = notes::text(i);
        o["c"] = notes::color(i);
    }
    sendJson(doc);
}
static void apiSet() {
    if (server.hasArg("bright")) {
        int b = constrain(server.arg("bright").toInt(), 10, 255);
        plat::putInt("bright", b);
        plat::setBacklight((uint8_t)b);
    }
    if (server.hasArg("sound")) plat::putInt("sound", server.arg("sound").toInt() ? 1 : 0);
    if (server.hasArg("wallPhoto")) {  // Foto aus der Galerie als Hintergrund
        int i = server.arg("wallPhoto").toInt();
        if (store::wallFromPhoto(i)) { perso::setWallSrc(i); perso::setWall(perso::W_CUSTOM); }
        else {
            cors();
            server.send(400, "application/json", String("{\"ok\":false,\"err\":\"") + store::lastError() + "\"}");
            return;
        }
    }
    if (server.hasArg("wallSrc")) {  // Hintergrund wurde von der Begleit-App aus einem Foto hochgeladen
        perso::setWallSrc(server.arg("wallSrc").toInt());
        if (store::wallpaper(false)) perso::setWall(perso::W_CUSTOM);
    }
    if (server.hasArg("wall")) {
        int w = constrain(server.arg("wall").toInt(), 0, 3);
        if (w != perso::W_CUSTOM || store::wallpaper(false)) perso::setWall(w);
    }
    if (server.hasArg("wallDim")) perso::setWallDim(server.arg("wallDim").toInt());
    if (server.hasArg("accent")) {
        uint32_t c;
        if (perso::parseHex(server.arg("accent").c_str(), c)) perso::setAccent(c);
    }
    if (server.hasArg("tileStyle")) perso::setTileStyle(server.arg("tileStyle").toInt());
    if (server.hasArg("name")) perso::setName(server.arg("name").c_str());
    if (server.hasArg("greet")) perso::setGreet(server.arg("greet").toInt() != 0);
    if (server.hasArg("newsTab")) perso::setNewsTab(server.arg("newsTab").toInt());
    if (server.hasArg("nightOn") || server.hasArg("nightFrom") || server.hasArg("nightTo") || server.hasArg("nightBright")) {
        perso::setNight(server.hasArg("nightOn") ? server.arg("nightOn").toInt() != 0 : perso::nightOn,
                        server.hasArg("nightFrom") ? server.arg("nightFrom").toInt() : perso::nightFrom,
                        server.hasArg("nightTo") ? server.arg("nightTo").toInt() : perso::nightTo,
                        server.hasArg("nightBright") ? server.arg("nightBright").toInt() : perso::nightBright);
    }
    if (server.hasArg("apps")) { plat::putStr("apps", server.arg("apps").c_str()); apps::homeReload(); }
    if (server.hasArg("saver")) core::setSaverMinutes(constrain(server.arg("saver").toInt(), 0, 120));
    const char* strs[4] = {"bstn", "bcon", "rbhost", "shortcuts"};
    for (auto k : strs) if (server.hasArg(k)) plat::putStr(k, server.arg(k).c_str());
    if (server.hasArg("blteam")) plat::putInt("blteam", server.arg("blteam").toInt());
    if (server.hasArg("pollreg")) plat::putInt("pollreg", server.arg("pollreg").toInt());
    if (server.hasArg("key")) {
        String k = server.arg("key");
        k.trim();
        if (k.length() > 20) plat::putStr("tkkey", k.c_str());
    }
    if (server.hasArg("cal")) { plat::putStr("cal", server.arg("cal").c_str()); apps::calendarReload(); }
    if (server.hasArg("rot")) core::setRotationPref(constrain(server.arg("rot").toInt(), 0, 2));
    core::invalidate();
    StaticJsonDocument<32> d;
    d["ok"] = true;
    sendJson(d);
}

static void pageHome() {
    if (plat::wifiPortalActive() && WiFi.status() != WL_CONNECTED) { pageWifiForm(); return; }
    String h = String("<!doctype html><html><head>") + CSS + "<title>CYD</title></head><body><h1>CYD Mini-Apps</h1>";
    // Notizen
    h += "<h2>Notizen</h2><div class='c'><form method='POST' action='/note'><input type='hidden' name='i' value='-1'>"
         "<textarea name='t' placeholder='Neue Notiz ...'></textarea><button>Hinzufügen</button></form></div>";
    for (int i = 0; i < notes::count(); i++) {
        h += "<div class='c'><form method='POST' action='/note'><input type='hidden' name='i' value='" + String(i) + "'>";
        h += "<textarea name='t'>" + esc(String(notes::text(i).c_str())) + "</textarea>";
        h += "<button>Speichern</button> <button class='del' name='del' value='1'>Löschen</button></form></div>";
    }
    // Ort
    h += "<h2>Wetter-Ort</h2><div class='c'><form method='POST' action='/city'>"
         "<input name='city' value='" + esc(String(plat::getStr("city", "Jülich").c_str())) + "'>"
         "<button>Ort suchen &amp; speichern</button></form><small>Wird auch für die Spritpreise genutzt.</small></div>";
    // Schluessel
    h += "<h2>Spritpreise</h2><div class='c'><form method='POST' action='/key'>"
         "<input name='key' placeholder='Tankerkönig-API-Key' value='" + String(plat::getStr("tkkey", "").empty() ? "" : "••• gespeichert •••") + "'>"
         "<button>Speichern</button></form><small>Kostenlos unter <a href='https://creativecommons.tankerkoenig.de'>"
         "creativecommons.tankerkoenig.de</a>. Wird nur auf dem Gerät gespeichert.</small></div>";
    h += "<h2>WLAN</h2><div class='c'>Verbunden mit <b>" + esc(WiFi.SSID()) + "</b> (" + WiFi.localIP().toString() + ")"
         "<form method='GET' action='/wifiform'><button>Anderes WLAN wählen</button></form></div></body></html>";
    server.send(200, "text/html", h);
}

static void redirectHome(const char* msg) {
    String h = String("<!doctype html><html><head>") + CSS + "<meta http-equiv='refresh' content='2;url=/einfach'></head><body><h1>" +
               msg + "</h1></body></html>";
    server.send(200, "text/html", h);
}

static bool geocode(const std::string& city, std::string& name, std::string& lat, std::string& lon) {
    bool ok = false;
    plat::httpGet("https://geocoding-api.open-meteo.com/v1/search?count=1&language=de&name=" + urlEncode(city),
                  [&](plat::Reader& r, int) {
                      DynamicJsonDocument doc(4096);
                      if (deserializeJson(doc, r)) return;
                      JsonObject o = doc["results"][0];
                      if (o.isNull()) return;
                      name = o["name"] | "";
                      char b[16];
                      snprintf(b, sizeof b, "%.4f", (double)(o["latitude"] | 0.0));
                      lat = b;
                      snprintf(b, sizeof b, "%.4f", (double)(o["longitude"] | 0.0));
                      lon = b;
                      ok = !name.empty();
                  });
    return ok;
}

static void setupWeb() {
    if (serverStarted) return;
    serverStarted = true;
    server.on("/", HTTP_GET, pageApp);
    server.on("/app", HTTP_GET, pageApp);
    server.on("/einfach", HTTP_GET, pageHome);
    server.on("/api/state", HTTP_GET, apiState);
    server.on("/api/set", HTTP_POST, apiSet);
    server.on("/api/wall", HTTP_POST, []() {
        cors();
        if (upOk && server.arg("o").toInt() == 0) {  // nach dem Querformat-Bild gleich einschalten
            perso::setWallSrc(-1);
            perso::setWall(perso::W_CUSTOM);
        }
        core::invalidate();
        server.send(upOk ? 200 : 400, "application/json", upOk ? "{\"ok\":true}" : "{\"ok\":false}");
    }, wallUpload);
    server.on("/api/photo", HTTP_POST, []() {
        cors();
        if (server.hasArg("del")) {
            int i = server.arg("i").toInt();
            bool ok = store::deletePhoto(i);
            if (ok && perso::wallSrc == i) perso::setWallSrc(-1);
            server.send(ok ? 200 : 400, "application/json", ok ? "{\"ok\":true}" : "{\"ok\":false}");
            return;
        }
        if (server.hasArg("asWall") && upOk && store::wallFromPhoto(photoSlot)) {
            perso::setWallSrc(photoSlot);
            perso::setWall(perso::W_CUSTOM);
        }
        core::invalidate();
        char b[40];
        snprintf(b, sizeof b, "{\"ok\":%s,\"i\":%d}", upOk ? "true" : "false", photoSlot);
        server.send(upOk ? 200 : 400, "application/json", b);
    }, photoUpload);
    server.on("/api/photo", HTTP_GET, []() {
        cors();
        size_t len;
        const uint8_t* d = store::photo(server.arg("i").toInt(), len);
        if (!d) { server.send(404, "text/plain", "leer"); return; }
        server.sendHeader("Cache-Control", "no-cache");
        server.send_P(200, "image/jpeg", (const char*)d, len);
    });
    server.on("/api/wall", HTTP_GET, []() {  // aktuelles eigenes Hintergrundbild (roh, RGB565) fuer die Vorschau
        cors();
        const uint16_t* w = store::wallpaper(server.arg("o").toInt() == 1);
        if (!w) { server.send(404, "text/plain", "leer"); return; }
        server.sendHeader("Cache-Control", "no-cache");
        server.send_P(200, "application/octet-stream", (const char*)w, store::WALL_BYTES);
    });
    server.on("/api/restart", HTTP_POST, []() {
        cors();
        server.send(200, "application/json", "{\"ok\":true}");
        delay(300);
        ESP.restart();
    });
    server.on("/api/note", HTTP_POST, []() {
        int i = server.arg("i").toInt();
        std::string t = server.arg("t").c_str();
        if (server.hasArg("del") && i >= 0) notes::remove(i);
        else if (i < 0) { if (!t.empty()) notes::add(t); }
        else notes::set(i, t);
        core::invalidate();
        StaticJsonDocument<32> d;
        d["ok"] = true;
        sendJson(d);
    });
    server.on("/api/city", HTTP_POST, []() {
        std::string name, lat, lon;
        bool ok = geocode(server.arg("city").c_str(), name, lat, lon);
        if (ok) { plat::putStr("city", name); plat::putStr("lat", lat); plat::putStr("lon", lon); }
        StaticJsonDocument<192> d;
        d["ok"] = ok;
        d["name"] = name;
        sendJson(d);
    });
    server.on("/wifiform", HTTP_GET, pageWifiForm);
    server.on("/wifi", HTTP_POST, []() {
        String s = server.arg("ssid2").length() ? server.arg("ssid2") : server.arg("ssid");
        String p = server.arg("pass");
        String h = String("<!doctype html><html><head>") + CSS + "</head><body><h1>Verbinde mit " + esc(s) +
                   " ...</h1><p>Schau auf den CYD-Bildschirm. Wenn es klappt, ist der CYD im Heimnetz unter "
                   "<b>http://cyd.local</b> erreichbar; der Hotspot „CYD-Setup“ schaltet sich dann ab.</p></body></html>";
        server.send(200, "text/html", h);
        plat::wifiConnect(s.c_str(), p.c_str());
    });
    server.on("/note", HTTP_POST, []() {
        int i = server.arg("i").toInt();
        std::string t = server.arg("t").c_str();
        if (server.hasArg("del") && i >= 0) notes::remove(i);
        else if (i < 0) { if (!t.empty()) notes::add(t); }
        else notes::set(i, t);
        core::invalidate();
        redirectHome("Gespeichert");
    });
    server.on("/key", HTTP_POST, []() {
        String k = server.arg("key");
        k.trim();
        if (k.length() > 20 && k.indexOf("•") < 0) plat::putStr("tkkey", k.c_str());
        redirectHome("Schlüssel gespeichert");
    });
    server.on("/city", HTTP_POST, []() {
        std::string name, lat, lon;
        if (geocode(server.arg("city").c_str(), name, lat, lon)) {
            plat::putStr("city", name);
            plat::putStr("lat", lat);
            plat::putStr("lon", lon);
            redirectHome(("Ort gespeichert: " + name).c_str());
        } else {
            redirectHome("Ort nicht gefunden");
        }
    });
    server.onNotFound([]() {  // Captive Portal: alles auf die Startseite
        if (server.method() == HTTP_OPTIONS) {  // CORS-Vorabanfrage der Begleit-App
            cors();
            server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
            server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
            server.send(204);
            return;
        }
        server.sendHeader("Location", String("http://") + (plat::wifiPortalActive() ? "192.168.4.1" : WiFi.localIP().toString()) + "/");
        server.send(302, "text/plain", "");
    });
    server.begin();
}

// ───────────────────────────────── Arduino-Einstieg
// Mehr Stack fuer die Loop-Task (Standard 8 KB): JSON-Parser, JPEG-Decoder, Spiele-Loeser
SET_LOOP_TASK_STACK_SIZE(16 * 1024);
void setup() {
    plat::begin();
    core::setup();
}
void loop() { core::frame(); }
#endif
