#include "store.h"
#include "jpeg.h"
#include "plat.h"
#include <stdlib.h>
#include <string.h>

namespace store {
namespace {
const uint8_t* map = nullptr;
volatile bool isBusy = false;
// laufender Upload
int upKind = 0;  // 0 keiner, 1 Hintergrund, 2 Foto
int upSlot = 0;
size_t upPos = 0, upMax = 0, upBase = 0;
bool upBad = false;

bool headOk() { return map && memcmp(map, "CYDW", 4) == 0; }

uint32_t lenOf(int i) {
    if (!headOk()) return 0;
    uint32_t v;
    memcpy(&v, map + 16 + 4 * i, 4);
    return (v == 0xFFFFFFFFu || v > PHOTO_MAX) ? 0 : v;
}

// Kopf lesen, aendern, neu schreiben
void writeHead(int wallSlot, int wallVal, int photo, uint32_t len) {
    uint8_t h[64];
    memset(h, 0xFF, sizeof h);
    if (headOk()) memcpy(h, map, sizeof h);
    else { memcpy(h, "CYDW", 4); h[4] = h[5] = 0; }
    if (h[4] != 1) h[4] = 0;
    if (h[5] != 1) h[5] = 0;
    if (wallSlot >= 0) h[4 + wallSlot] = (uint8_t)wallVal;
    if (photo >= 0) memcpy(h + 16 + 4 * photo, &len, 4);
    plat::flashErase(0, 4096);
    plat::flashWrite(0, h, sizeof h);
    map = plat::flashRemap();
}
}  // namespace

void init() { map = plat::flashRemap(); }
bool available() { return map != nullptr; }
bool busy() { return isBusy; }

const uint16_t* wallpaper(bool portrait) {
    if (isBusy || !headOk() || map[4 + (portrait ? 1 : 0)] != 1) return nullptr;
    return (const uint16_t*)(map + OFF_WALL + (portrait ? WALL_SLOT : 0));
}

const uint8_t* photo(int i, size_t& len) {
    len = 0;
    if (isBusy || i < 0 || i >= NPHOTO) return nullptr;
    uint32_t l = lenOf(i);
    if (!l) return nullptr;
    const uint8_t* p = map + OFF_PHOTO + i * PHOTO_MAX;
    if (p[0] != 0xFF || p[1] != 0xD8) return nullptr;
    len = l;
    return p;
}

int photoCount() {
    int n = 0;
    for (int i = 0; i < NPHOTO; i++) if (lenOf(i)) n++;
    return n;
}
int firstFree() {
    for (int i = 0; i < NPHOTO; i++) if (!lenOf(i)) return i;
    return -1;
}

bool beginWall(bool portrait) {
    if (!map || isBusy) return false;
    isBusy = true;
    upKind = 1;
    upSlot = portrait ? 1 : 0;
    upBase = OFF_WALL + upSlot * WALL_SLOT;
    upMax = WALL_BYTES;
    upPos = 0;
    upBad = false;
    plat::flashErase(upBase, WALL_SLOT);
    return true;
}

bool beginPhoto(int i) {
    if (!map || isBusy || i < 0 || i >= NPHOTO) return false;
    isBusy = true;
    upKind = 2;
    upSlot = i;
    upBase = OFF_PHOTO + i * PHOTO_MAX;
    upMax = PHOTO_MAX;
    upPos = 0;
    upBad = false;
    plat::flashErase(upBase, PHOTO_MAX);
    return true;
}

void write(const uint8_t* d, size_t n) {
    if (!upKind) return;
    if (upPos == 0 && upKind == 2 && n >= 2 && (d[0] != 0xFF || d[1] != 0xD8)) upBad = true;
    size_t m = n;
    if (upPos + m > upMax) { m = upMax > upPos ? upMax - upPos : 0; upBad = true; }
    if (m) plat::flashWrite(upBase + upPos, d, m);
    upPos += n;
}

bool end() {
    if (!upKind) return false;
    bool ok;
    if (upKind == 1) {
        ok = !upBad && upPos == WALL_BYTES;
        writeHead(upSlot, ok ? 1 : 0, -1, 0);
    } else {
        ok = !upBad && upPos > 100;
        writeHead(-1, 0, upSlot, ok ? (uint32_t)upPos : 0);
    }
    upKind = 0;
    isBusy = false;
    return ok;
}

void abort() {
    if (!upKind) return;
    if (upKind == 1) writeHead(upSlot, 0, -1, 0);
    else writeHead(-1, 0, upSlot, 0);
    upKind = 0;
    isBusy = false;
}

bool deletePhoto(int i) {
    if (!map || isBusy || i < 0 || i >= NPHOTO) return false;
    writeHead(-1, 0, i, 0);
    return true;
}

const char* lastErr = "";
const char* lastError() { return lastErr; }

bool wallFromPhoto(int i) {
    size_t len;
    const uint8_t* src = photo(i, len);
    if (!src) { lastErr = "Foto fehlt"; return false; }
    // Puffer so gross wie moeglich, notfalls in vielen kleinen Durchgaengen
    static const int TRY[] = {48, 32, 16, 8};
    int ROWS = 0;
    uint16_t* buf = nullptr;
    for (int t : TRY) {
        buf = (uint16_t*)malloc((size_t)t * 320 * 2);
        if (buf) { ROWS = t; break; }
    }
    if (!buf) { lastErr = "zu wenig Speicher"; return false; }
    isBusy = true;
    bool ok = true;
    for (int portrait = 0; portrait < 2 && ok; portrait++) {
        int tw = portrait ? 240 : 320, th = portrait ? 320 : 240;
        size_t base = OFF_WALL + portrait * WALL_SLOT;
        plat::flashErase(base, WALL_SLOT);
        int nParts = (th + ROWS - 1) / ROWS;
        uint16_t* parts[40] = {nullptr};
        for (int p = 0; p < nParts && ok; p++) {
            for (int k = 0; k < nParts; k++) parts[k] = (k == p) ? buf : nullptr;
            memset(buf, 0, (size_t)ROWS * tw * 2);
            ok = jpegDecodeParts(src, len, parts, ROWS, tw, th);
            int rows = (p + 1) * ROWS > th ? th - p * ROWS : ROWS;
            if (ok) plat::flashWrite(base + (size_t)p * ROWS * tw * 2, buf, (size_t)rows * tw * 2);
        }
    }
    free(buf);
    if (!ok) lastErr = "Foto nicht lesbar";
    writeHead(0, ok ? 1 : 0, -1, 0);
    writeHead(1, ok ? 1 : 0, -1, 0);
    isBusy = false;
    return ok;
}
}  // namespace store
