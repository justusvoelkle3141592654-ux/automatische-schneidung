// JPEG dekodieren (TJpgDec) direkt in einen RGB565-Puffer der Zielgroesse.
// Das Bild wird dabei passend verkleinert und mittig zugeschnitten ("cover").
#pragma once
#include <stdint.h>
#include <stddef.h>

// Liefert malloc-Puffer tw*th (native RGB565) oder nullptr (z.B. progressives JPEG)
uint16_t* jpegDecodeCover(const uint8_t* data, size_t len, int tw, int th);
// Dekodiert in einen vorhandenen Puffer tw*th (native RGB565). true = ok
bool jpegDecodeInto(const uint8_t* data, size_t len, uint16_t* out, int tw, int th);
// Wie oben, Zielbild aber in mehreren Bloecken zu je partRows Zeilen
// (braucht keinen grossen zusammenhaengenden Speicherblock). Bloecke mit nullptr
// werden uebersprungen -> Bild in mehreren Durchgaengen dekodieren.
bool jpegDecodeParts(const uint8_t* data, size_t len, uint16_t* const* parts, int partRows, int tw, int th);
// Dekodiert und schreibt direkt aufs Display (plat::pushRect), auf dw x dh skaliert.
// Braucht nur ~5 KB Arbeitsspeicher. Nur aus dem Haupt-Task aufrufen.
bool jpegDecodeToScreen(const uint8_t* data, size_t len, int x, int y, int dw, int dh);
// Fuellt die Box (x,y,w,h) ganz aus ("cover", mittig zugeschnitten), direkt aufs Display.
// Gezeichnet werden nur die Zeilen clipY0..clipY1-1. Nur aus dem Haupt-Task.
bool jpegDrawCover(const uint8_t* data, size_t len, int x, int y, int w, int h, int clipY0, int clipY1);
