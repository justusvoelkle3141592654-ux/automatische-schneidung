#include "jpeg.h"
#include "plat.h"
#include "gfx.h"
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
    int ox, oy, dw, dh, sw, sh;  // skaliertes Bild liegt bei (ox,oy) mit Groesse dw x dh
    int cx0, cy0, cx1, cy1;      // nur in diesem Rechteck zeichnen
};
size_t scrIn(JDEC* jd, uint8_t* buf, size_t n) {
    ScrCtx* c = (ScrCtx*)jd->device;
    if (c->pos + n > c->len) n = c->len - c->pos;
    if (buf) memcpy(buf, c->data + c->pos, n);
    c->pos += n;
    return n;
}
const int TMP = 48;
uint16_t scrTmp[TMP * TMP];
int scrOut(JDEC* jd, void* bitmap, JRECT* r) {
    ScrCtx* c = (ScrCtx*)jd->device;
    const uint16_t* src = (const uint16_t*)bitmap;
    int bw = r->right - r->left + 1, bh = r->bottom - r->top + 1;
    int x0 = c->ox + (int)((long)r->left * c->dw / c->sw), x1 = c->ox + (int)((long)(r->right + 1) * c->dw / c->sw);
    int y0 = c->oy + (int)((long)r->top * c->dh / c->sh), y1 = c->oy + (int)((long)(r->bottom + 1) * c->dh / c->sh);
    if (x0 < c->cx0) x0 = c->cx0;
    if (y0 < c->cy0) y0 = c->cy0;
    if (x1 > c->cx1) x1 = c->cx1;
    if (y1 > c->cy1) y1 = c->cy1;
    int w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0) return 1;
    for (int ty = y0; ty < y1; ty += TMP) {
        int hh = y1 - ty < TMP ? y1 - ty : TMP;
        for (int tx = x0; tx < x1; tx += TMP) {
            int ww = x1 - tx < TMP ? x1 - tx : TMP;
            for (int j = 0; j < hh; j++) {
                int sy = (int)((long)(ty + j - c->oy) * c->sh / c->dh) - r->top;
                if (sy < 0) sy = 0;
                if (sy >= bh) sy = bh - 1;
                const uint16_t* srow = src + sy * bw;
                uint16_t* d = scrTmp + j * ww;
                for (int i = 0; i < ww; i++) {
                    int sx = (int)((long)(tx + i - c->ox) * c->sw / c->dw) - r->left;
                    if (sx < 0) sx = 0;
                    if (sx >= bw) sx = bw - 1;
                    d[i] = srow[sx];
                }
            }
            plat::pushRect(tx, ty, ww, hh, scrTmp);
        }
    }
    return 1;
}
bool drawScreen(const uint8_t* data, size_t len, ScrCtx& c, bool cover, int bx, int by, int bwid, int bhei) {
    if (!data || len < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
    static void* work = nullptr;  // nur Haupt-Task -> darf wiederverwendet werden
    if (!work) work = malloc(4096);
    if (!work) return false;
    c.data = data; c.len = len; c.pos = 0;
    JDEC jd;
    memset(&jd, 0, sizeof jd);  // TJpgDec setzt nicht alle Felder selbst
    if (jd_prepare(&jd, scrIn, work, 4096, &c) != JDR_OK) return false;
    // groessere Bilder schon im Decoder verkleinern
    int scale = 0;
    while (scale < 3 && (int)(jd.width >> (scale + 1)) >= bwid && (int)(jd.height >> (scale + 1)) >= bhei) scale++;
    c.sw = jd.width >> scale;
    c.sh = jd.height >> scale;
    if (c.sw < 1 || c.sh < 1) return false;
    if (cover) {
        // so skalieren, dass die Box ganz gefuellt ist, mittig
        if ((long)c.sw * bhei > (long)c.sh * bwid) { c.dh = bhei; c.dw = (int)((long)c.sw * bhei / c.sh); }
        else { c.dw = bwid; c.dh = (int)((long)c.sh * bwid / c.sw); }
        c.ox = bx + (bwid - c.dw) / 2;
        c.oy = by + (bhei - c.dh) / 2;
    }
    if (c.cx0 < 0) c.cx0 = 0;
    if (c.cy0 < 0) c.cy0 = 0;
    if (c.cx1 > SCR_W) c.cx1 = SCR_W;
    if (c.cy1 > SCR_H) c.cy1 = SCR_H;
    return jd_decomp(&jd, scrOut, (uint8_t)scale) == JDR_OK;
}
}  // namespace

bool jpegDecodeToScreen(const uint8_t* data, size_t len, int x, int y, int dw, int dh) {
    ScrCtx c;
    memset(&c, 0, sizeof c);
    c.ox = x; c.oy = y; c.dw = dw; c.dh = dh;
    c.cx0 = x; c.cy0 = y; c.cx1 = x + dw; c.cy1 = y + dh;
    // ohne cover: ganze Flaeche gestreckt; Skalierung im Decoder nur wenn gross genug
    return drawScreen(data, len, c, false, x, y, dw, dh);
}

bool jpegDrawCover(const uint8_t* data, size_t len, int x, int y, int w, int h, int clipY0, int clipY1) {
    ScrCtx c;
    memset(&c, 0, sizeof c);
    c.cx0 = x; c.cx1 = x + w;
    c.cy0 = clipY0 > y ? clipY0 : y;
    c.cy1 = clipY1 < y + h ? clipY1 : y + h;
    return drawScreen(data, len, c, true, x, y, w, h);
}
