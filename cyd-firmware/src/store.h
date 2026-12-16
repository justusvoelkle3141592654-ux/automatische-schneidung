// Bilder im Flash: eigenes Hintergrundbild (quer + hoch) und bis zu 10 eigene Fotos.
// Liegt roh in der Datenpartition und wird direkt aus dem Flash gelesen (kein RAM).
//
// Aufbau:  0        Kopf (4 KB): "CYDW", [4] quer gueltig, [5] hoch gueltig,
//                   [16 + 4*i] Laenge von Foto i (0 / 0xFFFFFFFF = leer)
//          4096     Hintergrund quer   (320x240 RGB565, Platz 152 KB)
//          159744   Hintergrund hoch   (240x320 RGB565)
//          315392   10 Fotos (JPEG) zu je 56 KB
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace store {
const int NPHOTO = 10;
const size_t PHOTO_MAX = 14 * 4096;          // 57344 Bytes je Foto
const size_t WALL_BYTES = 320 * 240 * 2;      // 153600
const size_t WALL_SLOT = 38 * 4096;
const size_t OFF_WALL = 4096;
const size_t OFF_PHOTO = OFF_WALL + 2 * WALL_SLOT;
const size_t TOTAL = OFF_PHOTO + NPHOTO * PHOTO_MAX;  // 888832

void init();
bool available();
bool busy();

// eigenes Hintergrundbild oder nullptr
const uint16_t* wallpaper(bool portrait);
// Foto i (JPEG) oder nullptr
const uint8_t* photo(int i, size_t& len);
int photoCount();
int firstFree();  // freier Platz oder -1

// Schreiben in Stuecken (Web-Upload). begin* loescht den Platz.
bool beginWall(bool portrait);
bool beginPhoto(int i);
void write(const uint8_t* d, size_t n);
bool end();      // true = vollstaendig und gueltig
void abort();

bool deletePhoto(int i);
// Foto i als Hintergrund (quer + hoch) umrechnen. Dauert ~1-2 s, nur aus dem Haupt-Task.
bool wallFromPhoto(int i);
// Grund des letzten Fehlschlags (fuer Anzeige)
const char* lastError();
}  // namespace store
