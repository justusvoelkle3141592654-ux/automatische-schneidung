// Verzeichnis aller Apps
#pragma once
#include "ui.h"

namespace apps {
void init();
void globalTick();
void newsRelease();  // Nachrichten-Bilder freigeben, sobald moeglich  // Wecker/Timer laufen auch im Hintergrund
void beep(uint32_t freq, uint32_t ms);  // kurzer Ton (falls Toene an)

App* home();
App* news();
App* weather();
App* fuel();
App* war();
App* notes();
App* clock();
App* calc();
App* photos();
App* wallview();
App* videos();
App* snake();
App* maze();
App* blocks();
App* fly();
App* ttt();
App* quiz();
App* game2048();
App* sudoku();
App* dice();
App* bahn();
App* sport();
App* warn();
App* calendar();
App* browser();
App* perso();
void calendarTick();         // Termin-Erinnerungen
std::string calendarExport();
void calendarReload();
App* settings();
// Startbildschirm-Kacheln (fuer die Begleit-App)
void homeReload();
int tileCount();
const char* tileKey(int i);
const char* tileLabel(int i);
void startNightClock();  // Nachtuhr anzeigen (zurueck per Beruehrung)
App* calibration();

// Wecker/Timer-Alarm (ueberdeckt jede App)
bool alarmActive();
void drawAlarmOverlay(Gfx& g);
bool alarmOverlayTouch(const TouchEv& e);

// Kurzinfo Wetter fuer den Startbildschirm
bool weatherSummary(int& tempC, int& code, bool& day);
}  // namespace apps
