// Persoenliche Einstellungen: Akzentfarbe, Hintergrund, Begruessung, Kachelstil,
// Nachtmodus. Gemeinsam genutzt von der App "Personalisieren" und der Begleit-App.
#pragma once
#include <stdint.h>
#include <string>

namespace perso {
enum Wall { W_OFF = 0, W_CAT = 1, W_CUSTOM = 2, W_GRADIENT = 3 };

extern int wall;       // Wall
extern int wallDim;    // 0..3 zusaetzliche Abdunkelung
extern int wallSrc;    // Herkunft des eigenen Bildes: -1 hochgeladen, 0..9 Foto
extern int tileStyle;  // 0 farbig, 1 Akzent, 2 Glas
extern bool greet;
extern std::string name;
extern int newsTab;
extern bool nightOn;
extern int nightFrom, nightTo, nightBright;  // Minuten des Tages, Helligkeit 10..255

const int NACCENT = 8;
extern const uint32_t ACCENTS[NACCENT];   // 0xRRGGBB
extern const char* const ACCENT_NAMES[NACCENT];

void load();  // beim Start
void setWall(int w);
void setWallDim(int d);
void setWallSrc(int s);
void setTileStyle(int s);
void setGreet(bool on);
void setName(const std::string& n);
void setNewsTab(int t);
void setNight(bool on, int from, int to, int bright);
void setAccent(uint32_t rgb888);
uint32_t accent();          // 0xRRGGBB
std::string accentHex();    // "#rrggbb"
bool parseHex(const char* s, uint32_t& out);
int accentIndex();          // Index in ACCENTS oder -1

int brightness();           // gewuenschte Helligkeit (Nachtmodus beruecksichtigt)
bool nightActive();
void tick();                // aus apps::globalTick
std::string greeting();     // "Guten Morgen, Name" oder ""
}  // namespace perso
