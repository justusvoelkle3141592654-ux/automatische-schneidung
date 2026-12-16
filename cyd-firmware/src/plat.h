// Plattform-Schnittstelle: alles Hardware-/Netzabhaengige steckt hinter diesen
// Funktionen. Auf dem ESP32 implementiert in plat_esp32.cpp, fuer Tests am PC
// in host/plat_host.cpp (rendert Screenshots als Bilddatei).
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
#include <functional>
#include <time.h>

namespace plat {

void begin();
uint32_t millis();
void sleepMs(uint32_t ms);
uint32_t randomU32();
uint32_t freeHeap();
uint32_t largestBlock();

// ── Display: ein Bild = BAND_COUNT Streifen
void frameBegin();
uint16_t* bandBuffer();            // freier Puffer fuer den naechsten Streifen
void pushBand(int y, uint16_t* b);  // Streifen senden (asynchron per DMA)
void frameEnd();
void setBacklight(uint8_t level);  // 0..255
// Rechteck direkt aufs Display (native RGB565), nur ausserhalb von frameBegin/End
void pushRect(int x, int y, int w, int h, const uint16_t* px);

// ── Touch (bereits kalibriert, Bildschirmkoordinaten)
bool touchRead(int& x, int& y);
bool touchRaw(int& rx, int& ry);  // fuer die Kalibrierung
void setTouchCalibration(int axSwap, int xa, int xb, int ya, int yb);
// Ausrichtung: 0 quer, 1 hochkant, 2 hochkant gedreht
void setRotation(int r);
int rotation();

// ── Persistenter Speicher (NVS)
int32_t getInt(const char* key, int32_t def);
void putInt(const char* key, int32_t v);
std::string getStr(const char* key, const char* def = "");
void putStr(const char* key, const std::string& v);
void removeKey(const char* key);

// ── Ton & LED
void tone(uint32_t freq);  // 0 = aus
void led(bool r, bool g, bool b);

// ── Zeit (per NTP, sobald WLAN da ist)
bool timeValid();
void localTime(struct tm& out);

// ── WLAN
enum WifiState { NET_OFF, NET_CONNECTING, NET_CONNECTED, NET_FAILED };
WifiState wifiState();
std::string wifiSsid();
std::string wifiIp();
int wifiRssi();
void wifiConnect(const std::string& ssid, const std::string& pass);  // speichert + verbindet
void wifiStartPortal();  // eigener Hotspot "CYD-Setup" + Webseite
void wifiStopPortal();
bool wifiPortalActive();
void serviceNetwork();  // im Hauptloop aufrufen (Webserver)
// mDNS-Dienst im Heimnetz suchen (z.B. "cydbrowser") -> "ip:port" oder "" (Hintergrund!)
std::string findService(const char* service);

// ── Roher Flash-Bereich fuer Bilder (siehe store.h). Nur aus dem Haupt-Task.
const uint8_t* flashRemap();  // neu einblenden, liefert Zeiger (nullptr = nicht vorhanden)
void flashErase(size_t off, size_t len);  // 4096er-Grenzen
void flashWrite(size_t off, const void* d, size_t n);

// ── HTTP (nur aus dem Hintergrund-Task aufrufen!)
// Leser fuer ArduinoJson & Co. (blockierend mit Timeout)
class Reader {
public:
    virtual ~Reader() {}
    virtual int read() = 0;
    virtual size_t readBytes(char* buf, size_t len) = 0;
    // sucht die Zeichenkette und positioniert dahinter
    bool find(const char* s);
    // liest bis zum naechsten der Zeichen in 'stops', liefert das Stoppzeichen
    int skipUntil(const char* stops);
};
// Ruft cb mit einem Leser auf den Antwortkoerper auf. Rueckgabe: HTTP-Code (<0 Fehler)
int httpGet(const std::string& url, const std::function<void(Reader&, int contentLength)>& cb);
// Laedt Antwort komplett in einen Puffer (malloc, Aufrufer gibt frei)
int httpGetBuffer(const std::string& url, uint8_t** out, size_t* len, size_t maxLen);
// eigener User-Agent fuer die naechsten Abrufe (nullptr = Standard)
void httpUserAgent(const char* ua);
// Weiterleitungen nicht selbst folgen (Browser); Ziel danach per httpLocation()
void httpFollow(bool follow);
std::string httpLocation();

// ── Hintergrundarbeit (Netzwerk) – laeuft auf dem zweiten CPU-Kern
void runInBackground(std::function<void()> job);
bool backgroundBusy();
void lock();
void unlock();

}  // namespace plat
