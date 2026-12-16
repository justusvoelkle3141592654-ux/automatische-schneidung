#include "jpeg.h"
#include "plat.h"
#include <stdlib.h>
#include <string.h>
extern "C" {
#include "tjpgd.h"
}

namespace {
struct Ctx {
    const uint8_t* data;
    size_t len, pos;
    uint16_t* const* parts;  // Zielbild, aufgeteilt in Bloecke zu je partRows Zeilen
    int partRows;
    int tw, th;
    int dw, dh;    // dekodierte Groesse (nach Skalierung)
    int cropX, cropY, cropW, cropH;  // Ausschnitt im dekodierten Bild
};

size_t inFunc(JDEC* jd, uint8_t* buf, size_t n) {
    Ctx* c = (Ctx*)jd->device;
    if (c->pos + n > c->len) n = c->len - c->pos;
    if (buf) memcpy(buf, c->data + c->pos, n);
    c->pos += n;
    return n;
}

// nullptr = dieser Block wird gerade nicht gebraucht (Dekodieren in mehreren Durchgaengen)
inline uint16_t* rowPtr(Ctx* c, int ty) {
    uint16_t* p = c->parts[ty / c->partRows];
    return p ? p + (ty % c->partRows) * c->tw : nullptr;
}

int outFunc(JDEC* jd, void* bitmap, JRECT* r) {
    Ctx* c = (Ctx*)jd->device;
    uint16_t* src = (uint16_t*)bitmap;
    int bw = r->right - r->left + 1;
    if (c->cropW == c->tw && c->cropH == c->th) {  // 1:1 - schnell zeilenweise kopieren
        for (int y = r->top; y <= r->bottom; y++) {
            int ty = y - c->cropY;
            if (ty < 0 || ty >= c->th) continue;
            int x0 = r->left, x1 = r->right;
            if (x0 < c->cropX) x0 = c->cropX;
            if (x1 >= c->cropX + c->tw) x1 = c->cropX + c->tw - 1;
            if (x1 < x0) continue;
            uint16_t* row = rowPtr(c, ty);
            if (!row) continue;
            memcpy(row + (x0 - c->cropX), src + (y - r->top) * bw + (x0 - r->left), (x1 - x0 + 1) * 2);
        }
        return 1;
    }
    for (int y = r->top; y <= r->bottom; y++) {
        int ry = y - c->cropY;
        if (ry < 0 || ry >= c->cropH) continue;
        int ty0 = ry * c->th / c->cropH, ty1 = (ry + 1) * c->th / c->cropH;
        if (ty1 <= ty0) ty1 = ty0 + 1;
        for (int x = r->left; x <= r->right; x++) {
            int rx = x - c->cropX;
            if (rx < 0 || rx >= c->cropW) continue;
            int tx0 = rx * c->tw / c->cropW, tx1 = (rx + 1) * c->tw / c->cropW;
            if (tx1 <= tx0) tx1 = tx0 + 1;
            uint16_t v = src[(y - r->top) * bw + (x - r->left)];
            for (int ty = ty0; ty < ty1 && ty < c->th; ty++) {
                uint16_t* row = rowPtr(c, ty);
                if (!row) continue;
                for (int tx = tx0; tx < tx1 && tx < c->tw; tx++) row[tx] = v;
            }
        }
    }
    return 1;
}
}  // namespace

static bool decode(const uint8_t* data, size_t len, uint16_t* const* parts, int partRows, int tw, int th) {
    if (!data || len < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
    void* work = malloc(4096);  // pro Aufruf: wird aus mehreren Tasks genutzt
    if (!work) return false;
    Ctx c;
    memset(&c, 0, sizeof c);
    c.data = data; c.len = len; c.tw = tw; c.th = th;
    JDEC jd;
    memset(&jd, 0, sizeof jd);  // TJpgDec setzt nicht alle Felder selbst
    JRESULT res = jd_prepare(&jd, inFunc, work, 4096, &c);
    if (res != JDR_OK) { free(work); return false; }
    // groesstmoegliche Verkleinerung, die noch >= Zielgroesse ist
    int scale = 0;
    while (scale < 3 && (int)(jd.width >> (scale + 1)) >= tw && (int)(jd.height >> (scale + 1)) >= th) scale++;
    c.dw = jd.width >> scale;
    c.dh = jd.height >> scale;
    // "cover": Seitenverhaeltnis des Ziels mittig ausschneiden
    if ((long)c.dw * th > (long)c.dh * tw) {
        c.cropH = c.dh;
        c.cropW = c.dh * tw / th;
    } else {
        c.cropW = c.dw;
        c.cropH = c.dw * th / tw;
    }
    if (c.cropW < 1) c.cropW = 1;
    if (c.cropH < 1) c.cropH = 1;
    c.cropX = (c.dw - c.cropW) / 2;
    c.cropY = (c.dh - c.cropH) / 2;
    c.parts = parts;
    c.partRows = partRows;
    res = jd_decomp(&jd, outFunc, (uint8_t)scale);
    free(work);
    return res == JDR_OK;
}

bool jpegDecodeInto(const uint8_t* data, size_t len, uint16_t* out, int tw, int th) {
    uint16_t* p[1] = {out};
    return decode(data, len, p, th, tw, th);
}

bool jpegDecodeParts(const uint8_t* data, size_t len, uint16_t* const* parts, int partRows, int tw, int th) {
    return decode(data, len, parts, partRows, tw, th);
}

uint16_t* jpegDecodeCover(const uint8_t* data, size_t len, int tw, int th) {
    uint16_t* out = (uint16_t*)malloc((size_t)tw * th * 2);
    if (!out) return nullptr;
    memset(out, 0, (size_t)tw * th * 2);
    uint16_t* p[1] = {out};
    if (!decode(data, len, p, th, tw, th)) { free(out); return nullptr; }
    return out;
}

// ── direkt aufs Display
namespace {
struct ScrCtx {
    const uint8_t* data;
    size_t len, pos;
    int x, y, dw, dh, sw, sh;
};
size_t scrIn(JDEC* jd, uint8_t* buf, size_t n) {
    ScrCtx* c = (ScrCtx*)jd->device;
    if (c->pos + n > c->len) n = c->len - c->pos;
    if (buf) memcpy(buf, c->data + c->pos, n);
    c->pos += n;
    return n;
}
uint16_t scrTmp[40 * 40];
int scrOut(JDEC* jd, void* bitmap, JRECT* r) {
    ScrCtx* c = (ScrCtx*)jd->device;
    const uint16_t* src = (const uint16_t*)bitmap;
    int bw = r->right - r->left + 1;
    int dx0 = r->left * c->dw / c->sw, dx1 = (r->right + 1) * c->dw / c->sw;
    int dy0 = r->top * c->dh / c->sh, dy1 = (r->bottom + 1) * c->dh / c->sh;
    int w = dx1 - dx0, h = dy1 - dy0;
    if (w <= 0 || h <= 0) return 1;
    if (w == bw && h == r->bottom - r->top + 1) {  // 1:1
        plat::pushRect(c->x + dx0, c->y + dy0, w, h, src);
        return 1;
    }
    if (w > 40 || h > 40) return 1;
    for (int j = 0; j < h; j++) {
        int sy = (dy0 + j) * c->sh / c->dh - r->top;
        if (sy < 0) sy = 0;
        if (sy > r->bottom - r->top) sy = r->bottom - r->top;
        for (int i = 0; i < w; i++) {
            int sx = (dx0 + i) * c->sw / c->dw - r->left;
            if (sx < 0) sx = 0;
            if (sx >= bw) sx = bw - 1;
            scrTmp[j * w + i] = src[sy * bw + sx];
        }
    }
    plat::pushRect(c->x + dx0, c->y + dy0, w, h, scrTmp);
    return 1;
}
}  // namespace

bool jpegDecodeToScreen(const uint8_t* data, size_t len, int x, int y, int dw, int dh) {
    if (!data || len < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
    static void* work = nullptr;  // nur Haupt-Task -> darf wiederverwendet werden
    if (!work) work = malloc(4096);
    if (!work) return false;
    ScrCtx c;
    c.data = data; c.len = len; c.pos = 0;
    c.x = x; c.y = y; c.dw = dw; c.dh = dh;
    JDEC jd;
    memset(&jd, 0, sizeof jd);  // TJpgDec setzt nicht alle Felder selbst
    if (jd_prepare(&jd, scrIn, work, 4096, &c) != JDR_OK) return false;
    c.sw = jd.width;
    c.sh = jd.height;
    return jd_decomp(&jd, scrOut, 0) == JDR_OK;
}
