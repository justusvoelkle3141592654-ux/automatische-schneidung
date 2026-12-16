// Gemeinsame Oberflaechen-Bausteine: Farben, Kopfzeile, Knoepfe, Icons,
// Scrollen mit Schwung, Bildschirmtastatur und das App-Grundgeruest.
#pragma once
#include "gfx.h"
#include "fonts.h"
#include <string>

// ── Farbschema (dunkel, ruhig, ein Akzent)
namespace col {
const uint16_t BG = rgb(10, 14, 26);
const uint16_t BG2 = rgb(16, 22, 40);
const uint16_t CARD = rgb(24, 31, 52);
const uint16_t CARD2 = rgb(34, 43, 70);
const uint16_t LINE = rgb(46, 57, 90);
const uint16_t TEXT = rgb(236, 240, 248);
const uint16_t MUTE = rgb(140, 150, 175);
const uint16_t DIM = rgb(92, 102, 130);
extern uint16_t ACCENT;   // Akzentfarbe (in "Personalisieren" waehlbar)
extern uint16_t ACCENT2;
const uint16_t GOOD = rgb(52, 208, 120);
const uint16_t WARN = rgb(255, 176, 46);
const uint16_t BAD = rgb(255, 84, 96);
const uint16_t WHITE = rgb(255, 255, 255);
const uint16_t BLACK = 0;
}  // namespace col

// ── Touch-Ereignisse
struct TouchEv {
    enum Type { DOWN, MOVE, UP, TAP, LONG } type;
    int x, y;    // aktuelle Position
    int x0, y0;  // Startposition
    int dx() const { return x - x0; }
    int dy() const { return y - y0; }
    bool moved = false;  // weiter als ein paar Pixel bewegt
};

inline bool hit(const TouchEv& e, int x, int y, int w, int h) {
    return e.x >= x && e.x < x + w && e.y >= y && e.y < y + h;
}

// ── App-Grundgeruest
class App {
public:
    virtual ~App() {}
    virtual const char* name() = 0;
    virtual void enter() {}
    virtual void leave() {}
    virtual void tick() {}               // jedes Bild (24 pro Sekunde)
    virtual void draw(Gfx& g) = 0;       // pro Streifen aufgerufen
    virtual void onTouch(const TouchEv& e) {}
    virtual bool animated() { return false; }  // true = jedes Bild neu zeichnen
    // true = dieser Streifen (ab Zeile y) wird von der App direkt beschrieben (Video)
    virtual bool keepBand(int y) { return false; }
    virtual bool portraitOK() { return false; }  // Layout auch fuer Hochformat?
    virtual int bgDim() { return 2; }   // Hintergrundbild: 0 hell, 1 mittel, 2 dunkel, -1 keins
    virtual bool allowSaver() { return true; }  // Nachtuhr darf starten
};

namespace core {
extern uint32_t now;         // ms seit Start, pro Bild aktualisiert
extern uint32_t frameCount;
void go(App* a);
void home();
App* current();
void invalidate();           // naechstes Bild neu zeichnen
void toast(const std::string& msg, uint32_t ms = 2200);
void setRotationPref(int r);  // 0 quer, 1 hoch, 2 hoch gedreht
int rotationPref();
uint32_t idleMs();            // Zeit seit der letzten Beruehrung
void setSaverMinutes(int m);  // Nachtuhr nach m Minuten (0 = aus)
int saverMinutes();
void drawOverlays(Gfx& g);   // Toast, Wecker-Overlay ...
bool overlayActive();        // Toast/Wecker sichtbar -> alle Baender werden neu gezeichnet
}  // namespace core

// ── Bausteine
namespace ui {
const int HEADER_H = 36;
void background(Gfx& g, int dim);
// Text mit leichtem Schatten (gut lesbar auf dem Hintergrundbild)
void shadowText(Gfx& g, int x, int y, const char* s, const Font& f, uint16_t c, Align al = AL_LEFT);
// Glasflaeche (halbtransparent dunkel)
void glass(Gfx& g, int x, int y, int w, int h, int r = 12, uint8_t a = 200);
// Kopfzeile mit Zurueck-Pfeil, Titel und Uhrzeit/WLAN rechts
void header(Gfx& g, const char* title, bool back = true, uint16_t accent = col::ACCENT);
bool backHit(const TouchEv& e);
void wallpaperFull(Gfx& g);
void statusIcons(Gfx& g, int rightX, int y);
void wifiIcon(Gfx& g, int x, int y, uint16_t c, int bars);
void button(Gfx& g, int x, int y, int w, int h, const char* label, uint16_t bg, uint16_t fg = col::TEXT,
            const Font& f = F_BODYB);
void pill(Gfx& g, int x, int y, int w, int h, const char* label, bool active);
void spinner(Gfx& g, int cx, int cy, int r, uint16_t c);
void card(Gfx& g, int x, int y, int w, int h, uint16_t c = col::CARD, int r = 10);
void emptyState(Gfx& g, const char* title, const char* sub, int y = 100);
void scrollbar(Gfx& g, int x, int y, int h, int contentH, int offset);
std::string clockStr();  // "14:05" oder "--:--"

enum IconId {
    IC_NEWS, IC_WEATHER, IC_FUEL, IC_WAR, IC_NOTES, IC_CLOCK, IC_CALC, IC_PHOTO,
    IC_VIDEO, IC_SNAKE, IC_MAZE, IC_BLOCKS, IC_FLY, IC_TTT, IC_QUIZ, IC_SETTINGS,
    IC_2048, IC_SUDOKU, IC_DICE, IC_TRAIN, IC_BALL, IC_ALERT, IC_CAL, IC_WEB,
    IC_PALETTE,
    IC_BACK, IC_PLAY, IC_PAUSE, IC_REFRESH, IC_PLUS, IC_TRASH, IC_CHECK, IC_BELL, IC_KEYBOARD,
};
void icon(Gfx& g, IconId id, float cx, float cy, float s, uint16_t c);

// Wetter-Symbol nach WMO-Code (animiert ueber t in ms)
void weatherIcon(Gfx& g, int code, bool day, float cx, float cy, float s, uint32_t t);
const char* weatherText(int code);

// Scrollen mit Schwung (kinetisch)
class Scroller {
public:
    float offset = 0;
    int contentH = 0, viewH = 0;
    bool dragging = false;
    // true = Ereignis verbraucht (Ziehen); TAP nur weiterreichen wenn !wasDrag
    bool handle(const TouchEv& e);
    bool tick();  // true = bewegt sich noch
    int maxOffset() const { return contentH > viewH ? contentH - viewH : 0; }
    void reset() { offset = 0; vel = 0; dragging = false; }
    void scrollTo(float o) { offset = o; clamp(); }
private:
    float vel = 0, startOff = 0, lastY = 0;
    uint32_t lastT = 0;
    void clamp();
};

// Bildschirmtastatur QWERTZ mit Umlauten
class Keyboard {
public:
    int y = 110;  // Oberkante
    static const int H = 130;
    int mode = 0;  // 0 klein, 1 gross, 2 Zahlen/Zeichen
    bool shiftOnce = false;
    void draw(Gfx& g);
    // liefert gedrueckte Taste: Text (UTF-8) oder Spezialcode
    enum { K_NONE = 0, K_TEXT, K_BACKSPACE, K_ENTER, K_HIDE };
    int onTouch(const TouchEv& e, std::string& out);
    int pressedKey = -1;
    uint32_t pressedAt = 0;
};

// UTF-8: letztes Zeichen entfernen
void utf8PopBack(std::string& s);
}  // namespace ui
