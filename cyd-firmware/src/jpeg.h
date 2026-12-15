// JPEG dekodieren (TJpgDec) direkt in einen RGB565-Puffer der Zielgroesse.
// Das Bild wird dabei passend verkleinert und mittig zugeschnitten ("cover").
#pragma once
#include <stdint.h>
#include <stddef.h>

// Liefert malloc-Puffer tw*th (native RGB565) oder nullptr (z.B. progressives JPEG)
uint16_t* jpegDecodeCover(const uint8_t* data, size_t len, int tw, int th);
// Dekodiert in einen vorhandenen Puffer tw*th (native RGB565). true = ok
bool jpegDecodeInto(const uint8_t* data, size_t len, uint16_t* out, int tw, int th);
