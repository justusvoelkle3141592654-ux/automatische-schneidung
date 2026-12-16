// Kleiner Software-Rasterizer fuer einen Streifen ("Band") des Bildschirms.
//
// Warum: Ein ganzer 320x240-Framebuffer (150 KB) passt beim ESP32 ohne PSRAM
// nicht zuverlaessig neben WLAN/TLS in den Speicher. Stattdessen wird jedes
// Bild in 8 Streifen zu je 30 Zeilen gerendert und per DMA zum Display
// geschickt, waehrend schon der naechste Streifen entsteht. Es wird nie ein
// halbfertiges Bild sichtbar -> kein Flackern, konstante Bildrate.
#pragma once
#include <stdint.h>
#include <string.h>
#include <string>

#ifndef PROGMEM
#define PROGMEM
#endif

// Bildschirmgroesse haengt von der Ausrichtung ab (quer 320x240, hoch 240x320).
// Ein Streifen hat immer 9600 Pixel: quer 320x30, hoch 240x40.
extern int g_scrW, g_scrH, g_bandH;
#define SCR_W g_scrW
#define SCR_H g_scrH
#define BAND_H g_bandH
#define BAND_COUNT 8
#define BAND_PIXELS 9600
#define SCR_MAX 320
void setScreenPortrait(bool portrait);
inline bool isPortrait() { return g_scrW < g_scrH; }

struct Glyph {
    uint16_t cp;
    uint8_t w, h;
    int8_t xo, yo;  // Versatz zur Grundlinie
    uint8_t adv;
    uint32_t off;
};

struct Font {
    const uint8_t* bits;
    const Glyph* glyphs;
    uint16_t count;
    uint8_t ascent, descent, lineH;
};

enum Align { AL_LEFT = 0, AL_CENTER = 1, AL_RIGHT = 2 };

static inline uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
uint16_t blend565(uint16_t fg, uint16_t bg, uint8_t a);  // a: 0..255
uint16_t lerp565(uint16_t c1, uint16_t c2, int t, int tmax);

// UTF-8 -> Codepoint, schiebt p weiter
uint32_t utf8Next(const char*& p);

class Gfx {
public:
    uint16_t* buf = nullptr;  // SCR_W * BAND_H Pixel, Byte-vertauscht (fuer SPI)
    int bandY = 0;            // erste Bildschirmzeile dieses Bands
    int cx0 = 0, cy0 = 0, cx1 = SCR_W, cy1 = SCR_H;  // Clip (exklusiv)
    uint8_t alpha = 255;      // Deckkraft fuer gefuellte Formen (Glas-Effekt)

    void beginBand(uint16_t* b, int y);
    void setClip(int x, int y, int w, int h);
    void resetClip() { cx0 = 0; cy0 = 0; cx1 = SCR_W; cy1 = SCR_H; }
    bool visible(int x, int y, int w, int h) const;  // schneidet Band+Clip?

    void fill(uint16_t c);
    void pixel(int x, int y, uint16_t c);
    void pixelA(int x, int y, uint16_t c, uint8_t a);
    void fillRect(int x, int y, int w, int h, uint16_t c);
    void fillRectA(int x, int y, int w, int h, uint16_t c, uint8_t a);
    void rect(int x, int y, int w, int h, uint16_t c, int t = 1);
    void hline(int x, int y, int w, uint16_t c) { fillRect(x, y, w, 1, c); }
    void vline(int x, int y, int h, uint16_t c) { fillRect(x, y, 1, h, c); }
    void gradientV(int x, int y, int w, int h, uint16_t top, uint16_t bottom);
    void gradientH(int x, int y, int w, int h, uint16_t left, uint16_t right);
    void fillRoundRect(int x, int y, int w, int h, int r, uint16_t c);
    void fillRoundRectA(int x, int y, int w, int h, int r, uint16_t c, uint8_t a) {
        alpha = a; fillRoundRect(x, y, w, h, r, c); alpha = 255;
    }
    void fillCircleA(float cx, float cy, float r, uint16_t c, uint8_t a) {
        alpha = a; fillCircle(cx, cy, r, c); alpha = 255;
    }
    // Vollbild-Hintergrundbild (SCR_W x SCR_H, native RGB565); dim: 0 voll, 1 halb, 2 viertel
    void wallpaper(const uint16_t* img, int dim = 0);
    void roundRect(int x, int y, int w, int h, int r, uint16_t c, int t = 1);
    void gradRoundRect(int x, int y, int w, int h, int r, uint16_t top, uint16_t bottom);
    void fillCircle(float cx, float cy, float r, uint16_t c);
    void ring(float cx, float cy, float r, float t, uint16_t c);
    void arc(float cx, float cy, float r, float t, float a0, float a1, uint16_t c);  // Grad, 0=oben, im Uhrzeigersinn
    void line(float x0, float y0, float x1, float y1, float w, uint16_t c);
    void fillTriangle(float x0, float y0, float x1, float y1, float x2, float y2, uint16_t c);
    void fillPoly(const float* xy, int n, uint16_t c);
    // RGB565-Bild (native Byte-Reihenfolge). scale>=1 vergroessert ganzzahlig.
    void blit(int x, int y, int w, int h, const uint16_t* px, int scale = 1);
    void blitScaled(int x, int y, int dw, int dh, const uint16_t* px, int sw, int sh);

    // Text (UTF-8). y = Oberkante der Zeile.
    int text(int x, int y, const char* s, const Font& f, uint16_t c, Align al = AL_LEFT);
    int text(int x, int y, const std::string& s, const Font& f, uint16_t c, Align al = AL_LEFT) {
        return text(x, y, s.c_str(), f, c, al);
    }
    // Text, der auf maxW gekuerzt wird ("...")
    void textFit(int x, int y, const char* s, int maxW, const Font& f, uint16_t c, Align al = AL_LEFT);

private:
    void spanA(int y, float xl, float xr, uint16_t c);
    void drawGlyph(int x, int y, const Glyph& gl, const Font& f, uint16_t c);
};

int textWidth(const char* s, const Font& f);
inline int textWidth(const std::string& s, const Font& f) { return textWidth(s.c_str(), f); }
const Glyph* findGlyph(const Font& f, uint32_t cp);

// Bricht Text (mit \n als Absatz) in Zeilen der Breite maxW um.
#include <vector>
std::vector<std::string> wrapLines(const char* s, int maxW, const Font& f, int maxLines = 1000);
