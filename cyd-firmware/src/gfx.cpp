#include "gfx.h"

int g_scrW = 320, g_scrH = 240, g_bandH = 30;
void setScreenPortrait(bool p) {
    g_scrW = p ? 240 : 320;
    g_scrH = p ? 320 : 240;
    g_bandH = p ? 40 : 30;
}
#include <math.h>

static inline uint16_t sw(uint16_t c) { return (uint16_t)((c >> 8) | (c << 8)); }
static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }

uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t a) {
    if (a >= 250) return fg;
    if (a <= 5) return bg;
    uint32_t A = (a + 4) >> 3;  // 0..32
    uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81F;
    uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81F;
    uint32_t r = ((((f - b) * A) >> 5) + b) & 0x07E0F81F;
    return (uint16_t)(r | (r >> 16));
}

uint16_t lerp565(uint16_t c1, uint16_t c2, int t, int tmax) {
    if (tmax <= 0) return c1;
    if (t <= 0) return c1;
    if (t >= tmax) return c2;
    return blend565(c2, c1, (uint8_t)(t * 255 / tmax));
}

uint32_t utf8Next(const char*& p) {
    uint8_t c = (uint8_t)*p;
    if (!c) return 0;
    p++;
    if (c < 0x80) return c;
    int n = 0;
    uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) { n = 1; cp = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 2; cp = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 3; cp = c & 0x07; }
    else return '?';
    while (n-- > 0) {
        uint8_t d = (uint8_t)*p;
        if ((d & 0xC0) != 0x80) return '?';
        cp = (cp << 6) | (d & 0x3F);
        p++;
    }
    return cp;
}

// ───────────────────────────────── Grundfunktionen
void Gfx::beginBand(uint16_t* b, int y) {
    buf = b;
    bandY = y;
    resetClip();
}

void Gfx::setClip(int x, int y, int w, int h) {
    cx0 = imax(0, x); cy0 = imax(0, y);
    cx1 = imin(SCR_W, x + w); cy1 = imin(SCR_H, y + h);
}

bool Gfx::visible(int x, int y, int w, int h) const {
    int y0 = imax(cy0, bandY), y1 = imin(cy1, bandY + BAND_H);
    return !(x >= cx1 || x + w <= cx0 || y >= y1 || y + h <= y0);
}

void Gfx::fill(uint16_t c) {
    uint16_t s = sw(c);
    for (int i = 0; i < BAND_PIXELS; i++) buf[i] = s;
}

void Gfx::pixel(int x, int y, uint16_t c) {
    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1) return;
    int ry = y - bandY;
    if (ry < 0 || ry >= BAND_H) return;
    buf[ry * SCR_W + x] = sw(c);
}

void Gfx::pixelA(int x, int y, uint16_t c, uint8_t a) {
    if (!a) return;
    if (x < cx0 || x >= cx1 || y < cy0 || y >= cy1) return;
    int ry = y - bandY;
    if (ry < 0 || ry >= BAND_H) return;
    uint16_t* p = &buf[ry * SCR_W + x];
    *p = sw(blend565(c, sw(*p), a));
}

void Gfx::fillRect(int x, int y, int w, int h, uint16_t c) {
    if (alpha < 250) { fillRectA(x, y, w, h, c, alpha); return; }
    int x0 = imax(x, cx0), x1 = imin(x + w, cx1);
    int y0 = imax(imax(y, cy0), bandY), y1 = imin(imin(y + h, cy1), bandY + BAND_H);
    if (x0 >= x1 || y0 >= y1) return;
    uint16_t s = sw(c);
    for (int yy = y0; yy < y1; yy++) {
        uint16_t* p = &buf[(yy - bandY) * SCR_W + x0];
        for (int n = x1 - x0; n > 0; n--) *p++ = s;
    }
}

void Gfx::fillRectA(int x, int y, int w, int h, uint16_t c, uint8_t a) {
    if (a >= 250) { fillRect(x, y, w, h, c); return; }
    int x0 = imax(x, cx0), x1 = imin(x + w, cx1);
    int y0 = imax(imax(y, cy0), bandY), y1 = imin(imin(y + h, cy1), bandY + BAND_H);
    for (int yy = y0; yy < y1; yy++) {
        uint16_t* p = &buf[(yy - bandY) * SCR_W + x0];
        for (int xx = x0; xx < x1; xx++, p++) *p = sw(blend565(c, sw(*p), a));
    }
}

void Gfx::rect(int x, int y, int w, int h, uint16_t c, int t) {
    fillRect(x, y, w, t, c);
    fillRect(x, y + h - t, w, t, c);
    fillRect(x, y + t, t, h - 2 * t, c);
    fillRect(x + w - t, y + t, t, h - 2 * t, c);
}

void Gfx::gradientV(int x, int y, int w, int h, uint16_t top, uint16_t bottom) {
    int y0 = imax(imax(y, cy0), bandY), y1 = imin(imin(y + h, cy1), bandY + BAND_H);
    for (int yy = y0; yy < y1; yy++) fillRect(x, yy, w, 1, lerp565(top, bottom, yy - y, h - 1));
}

void Gfx::gradientH(int x, int y, int w, int h, uint16_t left, uint16_t right) {
    int x0 = imax(x, cx0), x1 = imin(x + w, cx1);
    for (int xx = x0; xx < x1; xx++) fillRect(xx, y, 1, h, lerp565(left, right, xx - x, w - 1));
}

// ───────────────────────────────── Kantengeglaettete Flaechen
// Jede Zeile wird in 4 Unterzeilen abgetastet; die horizontale Ueberdeckung
// wird exakt berechnet. Das reicht fuer saubere Kanten bei Kreisen, Linien usw.
namespace {
const int SUB = 4;
uint16_t covRow[SCR_MAX];

struct Span { float l, r; };

// Liefert bis zu 2 Spans fuer die Hoehe yf
template <typename F>
void rasterRows(Gfx& g, float top, float bottom, uint16_t c, F spans) {
    int y0 = imax(imax((int)floorf(top), g.cy0), g.bandY);
    int y1 = imin(imin((int)ceilf(bottom), g.cy1), g.bandY + BAND_H);
    for (int y = y0; y < y1; y++) {
        Span all[SUB * 2];
        int na = 0;
        for (int s = 0; s < SUB; s++) {
            float yf = y + (s + 0.5f) / SUB;
            if (yf < top || yf > bottom) continue;
            Span sp[2];
            int n = spans(yf, sp);
            for (int k = 0; k < n; k++) {
                float l = sp[k].l, r = sp[k].r;
                if (l < g.cx0) l = (float)g.cx0;
                if (r > g.cx1) r = (float)g.cx1;
                if (r <= l) continue;
                all[na].l = l; all[na].r = r; na++;
            }
        }
        if (!na) continue;
        int mn = SCR_W, mx = -1;
        for (int k = 0; k < na; k++) {
            int il = (int)floorf(all[k].l), ir = (int)ceilf(all[k].r) - 1;
            if (il < mn) mn = il;
            if (ir > mx) mx = ir;
        }
        if (mn < 0) mn = 0;
        if (mx >= SCR_W) mx = SCR_W - 1;
        for (int i = mn; i <= mx; i++) covRow[i] = 0;
        for (int k = 0; k < na; k++) {
            float l = all[k].l, r = all[k].r;
            int il = (int)floorf(l), ir = (int)ceilf(r) - 1;
            if (il < 0) il = 0;
            if (ir >= SCR_W) ir = SCR_W - 1;
            if (il == ir) { covRow[il] += (uint16_t)((r - l) * 64.f + 0.5f); continue; }
            covRow[il] += (uint16_t)((il + 1 - l) * 64.f + 0.5f);
            for (int i = il + 1; i < ir; i++) covRow[i] += 64;
            covRow[ir] += (uint16_t)((r - ir) * 64.f + 0.5f);
        }
        uint16_t sc = sw(c);
        uint16_t* p = &g.buf[(y - g.bandY) * SCR_W];
        int ga = g.alpha;
        for (int x = mn; x <= mx; x++) {
            int a = covRow[x];
            if (a <= 0) continue;
            if (ga < 255) {
                a = (a > 255 ? 255 : a) * ga / 255;
                if (a > 0) p[x] = sw(blend565(c, sw(p[x]), (uint8_t)a));
                continue;
            }
            if (a >= 252) p[x] = sc;
            else p[x] = sw(blend565(c, sw(p[x]), (uint8_t)a));
        }
    }
}

int circleSpan(float cx, float cy, float r, float yf, Span* sp) {
    float dy = yf - cy;
    float d = r * r - dy * dy;
    if (d <= 0) return 0;
    float h = sqrtf(d);
    sp[0].l = cx - h; sp[0].r = cx + h;
    return 1;
}

int polySpan(const float* xy, int n, float yf, Span* sp) {
    float l = 1e9f, r = -1e9f;
    for (int i = 0; i < n; i++) {
        float x0 = xy[i * 2], y0 = xy[i * 2 + 1];
        float x1 = xy[((i + 1) % n) * 2], y1 = xy[((i + 1) % n) * 2 + 1];
        if ((yf < y0 && yf < y1) || (yf > y0 && yf > y1) || y0 == y1) continue;
        float x = x0 + (yf - y0) * (x1 - x0) / (y1 - y0);
        if (x < l) l = x;
        if (x > r) r = x;
    }
    if (r <= l) return 0;
    sp[0].l = l; sp[0].r = r;
    return 1;
}
}  // namespace

void Gfx::fillCircle(float cx, float cy, float r, uint16_t c) {
    if (!visible((int)(cx - r - 1), (int)(cy - r - 1), (int)(2 * r + 3), (int)(2 * r + 3))) return;
    rasterRows(*this, cy - r, cy + r, c, [&](float yf, Span* sp) { return circleSpan(cx, cy, r, yf, sp); });
}

void Gfx::ring(float cx, float cy, float r, float t, uint16_t c) {
    if (!visible((int)(cx - r - 1), (int)(cy - r - 1), (int)(2 * r + 3), (int)(2 * r + 3))) return;
    float ri = r - t;
    rasterRows(*this, cy - r, cy + r, c, [&](float yf, Span* sp) {
        Span o;
        if (!circleSpan(cx, cy, r, yf, &o)) return 0;
        Span in;
        if (ri <= 0 || !circleSpan(cx, cy, ri, yf, &in)) { sp[0] = o; return 1; }
        sp[0].l = o.l; sp[0].r = in.l;
        sp[1].l = in.r; sp[1].r = o.r;
        return 2;
    });
}

void Gfx::arc(float cx, float cy, float r, float t, float a0, float a1, uint16_t c) {
    if (a1 < a0) { float tmp = a0; a0 = a1; a1 = tmp; }
    if (a1 - a0 >= 359.9f) { ring(cx, cy, r, t, c); return; }
    if (!visible((int)(cx - r - 1), (int)(cy - r - 1), (int)(2 * r + 3), (int)(2 * r + 3))) return;
    // Pixelweise: radiale Kantenglaettung, Winkel per atan2 (0 Grad = oben, im Uhrzeigersinn)
    int x0 = imax((int)(cx - r - 1), cx0), x1 = imin((int)(cx + r + 2), cx1);
    int y0 = imax(imax((int)(cy - r - 1), cy0), bandY), y1 = imin(imin((int)(cy + r + 2), cy1), bandY + BAND_H);
    float ri = r - t;
    float rm = r - t / 2;
    float ar0 = a0 * 0.0174533f, ar1 = a1 * 0.0174533f;
    for (int y = y0; y < y1; y++) {
        float dy = y + 0.5f - cy;
        for (int x = x0; x < x1; x++) {
            float dx = x + 0.5f - cx;
            float d2 = dx * dx + dy * dy;
            if (d2 > (r + 1) * (r + 1) || d2 < (ri - 1) * (ri - 1)) continue;
            float d = sqrtf(d2);
            float cov = fminf(1.f, fmaxf(0.f, r - d + 0.5f)) * fminf(1.f, fmaxf(0.f, d - ri + 0.5f));
            if (cov <= 0) continue;
            float ang = atan2f(dx, -dy);
            if (ang < 0) ang += 6.28319f;
            // Winkelkante weich ueber ca. 1 Pixel Bogenlaenge
            float da = 1.f / fmaxf(d, 1.f);
            float a = ang;
            float covA = 0;
            for (int k = -1; k <= 1; k++) {
                float aa = a + k * 6.28319f;
                float lo = fminf(1.f, fmaxf(0.f, (aa - ar0) / da + 0.5f));
                float hi = fminf(1.f, fmaxf(0.f, (ar1 - aa) / da + 0.5f));
                covA = fmaxf(covA, fminf(lo, hi));
            }
            cov *= covA;
            if (cov > 0.01f) pixelA(x, y, c, (uint8_t)(cov * 255));
        }
    }
    // runde Enden
    fillCircle(cx + sinf(ar0) * rm, cy - cosf(ar0) * rm, t / 2, c);
    fillCircle(cx + sinf(ar1) * rm, cy - cosf(ar1) * rm, t / 2, c);
}

void Gfx::fillPoly(const float* xy, int n, uint16_t c) {
    float top = 1e9f, bot = -1e9f, l = 1e9f, r = -1e9f;
    for (int i = 0; i < n; i++) {
        if (xy[i * 2 + 1] < top) top = xy[i * 2 + 1];
        if (xy[i * 2 + 1] > bot) bot = xy[i * 2 + 1];
        if (xy[i * 2] < l) l = xy[i * 2];
        if (xy[i * 2] > r) r = xy[i * 2];
    }
    if (!visible((int)l - 1, (int)top - 1, (int)(r - l) + 3, (int)(bot - top) + 3)) return;
    rasterRows(*this, top, bot, c, [&](float yf, Span* sp) { return polySpan(xy, n, yf, sp); });
}

void Gfx::fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t c) {
    float p[6] = {x0, y0, x1, y1, x2, y2};
    fillPoly(p, 3, c);
}

void Gfx::line(float x0, float y0, float x1, float y1, float w, uint16_t c) {
    float dx = x1 - x0, dy = y1 - y0;
    float len = sqrtf(dx * dx + dy * dy);
    if (len < 0.01f) { fillCircle(x0, y0, w / 2, c); return; }
    float nx = -dy / len * w / 2, ny = dx / len * w / 2;
    float p[8] = {x0 + nx, y0 + ny, x1 + nx, y1 + ny, x1 - nx, y1 - ny, x0 - nx, y0 - ny};
    fillPoly(p, 4, c);
}

void Gfx::fillRoundRect(int x, int y, int w, int h, int r, uint16_t c) {
    if (!visible(x, y, w, h)) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    if (r <= 0) { fillRect(x, y, w, h, c); return; }
    fillRect(x, y + r, w, h - 2 * r, c);
    float fr = (float)r;
    float L = x + fr, R = x + w - fr;
    float T = y + fr, B = y + h - fr;
    rasterRows(*this, (float)y, (float)(y + r), c, [&](float yf, Span* sp) {
        float dy = T - yf;
        float hw = sqrtf(fmaxf(0.f, fr * fr - dy * dy));
        sp[0].l = L - hw; sp[0].r = R + hw;
        return 1;
    });
    rasterRows(*this, (float)(y + h - r), (float)(y + h), c, [&](float yf, Span* sp) {
        float dy = yf - B;
        float hw = sqrtf(fmaxf(0.f, fr * fr - dy * dy));
        sp[0].l = L - hw; sp[0].r = R + hw;
        return 1;
    });
}

void Gfx::roundRect(int x, int y, int w, int h, int r, uint16_t c, int t) {
    if (!visible(x, y, w, h)) return;
    if (r * 2 > h) r = h / 2;
    if (r * 2 > w) r = w / 2;
    float fr = (float)r, fi = (float)(r - t);
    float L = x + fr, R = x + w - fr, T = y + fr, B = y + h - fr;
    auto spans = [&](float yf, Span* sp) {
        float dy = 0;
        if (yf < T) dy = T - yf;
        else if (yf > B) dy = yf - B;
        float ho = sqrtf(fmaxf(0.f, fr * fr - dy * dy));
        float ol = L - ho, orr = R + ho;
        if (yf < y + t || yf > y + h - t) { sp[0].l = ol; sp[0].r = orr; return 1; }
        float hi = (fi > 0) ? sqrtf(fmaxf(0.f, fi * fi - dy * dy)) : 0;
        if (dy > fi) hi = 0;
        float il = L - hi, ir = R + hi;
        if (dy == 0) { il = x + (float)t; ir = x + w - (float)t; }
        sp[0].l = ol; sp[0].r = il;
        sp[1].l = ir; sp[1].r = orr;
        return 2;
    };
    rasterRows(*this, (float)y, (float)(y + h), c, spans);
}

void Gfx::gradRoundRect(int x, int y, int w, int h, int r, uint16_t top, uint16_t bottom) {
    if (!visible(x, y, w, h)) return;
    int ox0 = cx0, oy0 = cy0, ox1 = cx1, oy1 = cy1;
    int y0 = imax(imax(y, cy0), bandY), y1 = imin(imin(y + h, cy1), bandY + BAND_H);
    for (int yy = y0; yy < y1; yy++) {
        cy0 = yy; cy1 = yy + 1;
        fillRoundRect(x, y, w, h, r, lerp565(top, bottom, yy - y, h - 1));
        cy0 = oy0; cy1 = oy1;
    }
    cx0 = ox0; cx1 = ox1;
}

// ───────────────────────────────── Bilder
void Gfx::wallpaper(const uint16_t* img, int dim) {
    int y0 = imax(cy0, bandY), y1 = imin(cy1, bandY + BAND_H);
    for (int y = y0; y < y1; y++) {
        const uint16_t* s = img + y * SCR_W;
        uint16_t* d = &buf[(y - bandY) * SCR_W];
        if (dim == 0) for (int x = cx0; x < cx1; x++) d[x] = sw(s[x]);
        else if (dim == 1) for (int x = cx0; x < cx1; x++) d[x] = sw((uint16_t)((s[x] >> 1) & 0x7BEF));
        else if (dim == 2) for (int x = cx0; x < cx1; x++) d[x] = sw((uint16_t)(((s[x] >> 2) & 0x39E7) + ((s[x] >> 3) & 0x18E3)));  // 37,5 %
        else for (int x = cx0; x < cx1; x++) d[x] = sw((uint16_t)((s[x] >> 2) & 0x39E7));  // 25 %
    }
}

void Gfx::blit(int x, int y, int w, int h, const uint16_t* px, int scale) {
    if (scale < 1) scale = 1;
    int W = w * scale, H = h * scale;
    int x0 = imax(x, cx0), x1 = imin(x + W, cx1);
    int y0 = imax(imax(y, cy0), bandY), y1 = imin(imin(y + H, cy1), bandY + BAND_H);
    for (int yy = y0; yy < y1; yy++) {
        const uint16_t* src = px + ((yy - y) / scale) * w;
        uint16_t* d = &buf[(yy - bandY) * SCR_W + x0];
        if (scale == 1) {
            for (int xx = x0; xx < x1; xx++) *d++ = sw(src[xx - x]);
        } else {
            for (int xx = x0; xx < x1; xx++) *d++ = sw(src[(xx - x) / scale]);
        }
    }
}

void Gfx::blitScaled(int x, int y, int dw, int dh, const uint16_t* px, int sw_, int sh) {
    int x0 = imax(x, cx0), x1 = imin(x + dw, cx1);
    int y0 = imax(imax(y, cy0), bandY), y1 = imin(imin(y + dh, cy1), bandY + BAND_H);
    for (int yy = y0; yy < y1; yy++) {
        const uint16_t* src = px + ((yy - y) * sh / dh) * sw_;
        uint16_t* d = &buf[(yy - bandY) * SCR_W + x0];
        for (int xx = x0; xx < x1; xx++) *d++ = sw(src[(xx - x) * sw_ / dw]);
    }
}

// ───────────────────────────────── Text
const Glyph* findGlyph(const Font& f, uint32_t cp) {
    // Glyphen sind nach Codepoint sortiert -> binaere Suche
    int lo = 0, hi = f.count - 1;
    while (lo <= hi) {
        int m = (lo + hi) >> 1;
        uint16_t v = f.glyphs[m].cp;
        if (v == cp) return &f.glyphs[m];
        if (v < cp) lo = m + 1; else hi = m - 1;
    }
    return nullptr;
}

static const Glyph* glyphOrFallback(const Font& f, uint32_t cp) {
    const Glyph* g = findGlyph(f, cp);
    if (g) return g;
    switch (cp) {  // haeufige Sonderzeichen ersetzen
        case 0x2013: case 0x2014: case 0x2212: cp = '-'; break;
        case 0x201E: case 0x201C: case 0x201D: case 0x00AB: case 0x00BB: cp = '"'; break;
        case 0x2018: case 0x2019: case 0x201A: cp = '\''; break;
        case 0x00A0: case 0x2009: case 0x202F: case 0x2002: case 0x2003: case 0x200A: cp = ' '; break;
        case 0x2032: case 0x00B4: case 0x0060: case 0x2039: case 0x203A: cp = '\''; break;
        case 0x2033: cp = '"'; break;
        case 0x00B2: cp = '2'; break;
        case 0x00B3: cp = '3'; break;
        case 0x00B9: cp = '1'; break;
        case 0x2026: cp = '.'; break;
        case 0x00D7: case 0x22C5: cp = 'x'; break;
        case 0x2022: case 0x00B7: case 0x2027: cp = '-'; break;
        case 0x2192: cp = '>'; break;
        case 0x2190: cp = '<'; break;
        case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3: case 0x00E5: cp = 'a'; break;
        case 0x00E8: case 0x00E9: case 0x00EA: case 0x00EB: cp = 'e'; break;
        case 0x00EC: case 0x00ED: case 0x00EE: case 0x00EF: cp = 'i'; break;
        case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5: case 0x00F8: cp = 'o'; break;
        case 0x00F9: case 0x00FA: case 0x00FB: cp = 'u'; break;
        case 0x00E7: case 0x0107: case 0x010D: cp = 'c'; break;
        case 0x00F1: case 0x0144: cp = 'n'; break;
        case 0x0161: case 0x015B: cp = 's'; break;
        case 0x017E: case 0x017A: case 0x017C: cp = 'z'; break;
        case 0x0142: cp = 'l'; break;
        case 0x00C9: case 0x00C8: cp = 'E'; break;
        case 0x00C0: case 0x00C1: case 0x00C2: cp = 'A'; break;
        case 0x0160: cp = 'S'; break;
        case 0x017D: cp = 'Z'; break;
        case 0x010C: case 0x00C7: cp = 'C'; break;
        default: cp = (cp >= 0x0300 && cp < 0x0370) ? 0 : '?';
    }
    if (!cp) return nullptr;
    return findGlyph(f, cp);
}

int textWidth(const char* s, const Font& f) {
    int w = 0;
    const char* p = s;
    uint32_t cp;
    while ((cp = utf8Next(p)) != 0) {
        const Glyph* g = glyphOrFallback(f, cp);
        if (g) w += g->adv;
    }
    return w;
}

void Gfx::drawGlyph(int x, int y, const Glyph& gl, const Font& f, uint16_t c) {
    if (!gl.w) return;
    int gx = x + gl.xo, gy = y + gl.yo;  // y = Grundlinie
    int y0 = imax(imax(gy, cy0), bandY), y1 = imin(imin(gy + gl.h, cy1), bandY + BAND_H);
    if (y0 >= y1) return;
    int x0 = imax(gx, cx0), x1 = imin(gx + gl.w, cx1);
    if (x0 >= x1) return;
    int stride = (gl.w + 1) / 2;
    const uint8_t* bits = f.bits + gl.off;
    uint16_t sc = sw(c);
    for (int yy = y0; yy < y1; yy++) {
        const uint8_t* row = bits + (yy - gy) * stride;
        uint16_t* d = &buf[(yy - bandY) * SCR_W];
        for (int xx = x0; xx < x1; xx++) {
            int i = xx - gx;
            uint8_t v = row[i >> 1];
            uint8_t a = (i & 1) ? (v & 0x0F) : (v >> 4);
            if (!a) continue;
            if (a == 15) d[xx] = sc;
            else d[xx] = sw(blend565(c, sw(d[xx]), (uint8_t)(a * 17)));
        }
    }
}

int Gfx::text(int x, int y, const char* s, const Font& f, uint16_t c, Align al) {
    int w = (al == AL_LEFT) ? 0 : textWidth(s, f);
    if (al == AL_CENTER) x -= w / 2;
    else if (al == AL_RIGHT) x -= w;
    // Schnelltest: Zeile ausserhalb des Bands?
    if (y >= bandY + BAND_H || y + f.lineH <= bandY || y >= cy1 || y + f.lineH <= cy0) {
        return al == AL_LEFT ? textWidth(s, f) : w;
    }
    int base = y + f.ascent;
    int cx = x;
    const char* p = s;
    uint32_t cp;
    while ((cp = utf8Next(p)) != 0) {
        const Glyph* g = glyphOrFallback(f, cp);
        if (!g) continue;
        if (cx < cx1 && cx + g->adv + 4 > cx0) drawGlyph(cx, base, *g, f, c);
        cx += g->adv;
    }
    return cx - x;
}

void Gfx::textFit(int x, int y, const char* s, int maxW, const Font& f, uint16_t c, Align al) {
    if (textWidth(s, f) <= maxW) { text(x, y, s, f, c, al); return; }
    std::string out;
    int ell = textWidth("…", f);
    int w = 0;
    const char* p = s;
    while (*p) {
        const char* q = p;
        uint32_t cp = utf8Next(q);
        const Glyph* g = glyphOrFallback(f, cp);
        int a = g ? g->adv : 0;
        if (w + a + ell > maxW) break;
        w += a;
        out.append(p, q - p);
        p = q;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    out += "…";
    text(x, y, out.c_str(), f, c, al);
}

std::vector<std::string> wrapLines(const char* s, int maxW, const Font& f, int maxLines) {
    std::vector<std::string> lines;
    std::string cur;
    int curW = 0;
    const char* p = s;
    int spaceW = textWidth(" ", f);
    while (*p && (int)lines.size() < maxLines) {
        if (*p == '\n') {
            lines.push_back(cur); cur.clear(); curW = 0; p++;
            continue;
        }
        if (*p == ' ') { p++; continue; }
        const char* ws = p;
        while (*p && *p != ' ' && *p != '\n') p++;
        std::string word(ws, p - ws);
        int ww = textWidth(word.c_str(), f);
        if (!cur.empty() && curW + spaceW + ww > maxW) {
            lines.push_back(cur); cur.clear(); curW = 0;
        }
        if (ww > maxW) {  // sehr langes Wort hart umbrechen
            const char* q = word.c_str();
            while (*q) {
                const char* r = q;
                uint32_t cp = utf8Next(r);
                const Glyph* g = glyphOrFallback(f, cp);
                int a = g ? g->adv : 0;
                if (curW + a > maxW && !cur.empty()) { lines.push_back(cur); cur.clear(); curW = 0; }
                cur.append(q, r - q); curW += a; q = r;
            }
            continue;
        }
        if (!cur.empty()) { cur += ' '; curW += spaceW; }
        cur += word; curW += ww;
    }
    if (!cur.empty() && (int)lines.size() < maxLines) lines.push_back(cur);
    return lines;
}
