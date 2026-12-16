// Kleiner HTML-Leser fuer den eingebauten Browser: liest eine Webseite als
// Datenstrom und macht daraus Absaetze, Ueberschriften und Links (ohne
// JavaScript, ohne Bilder). Speicher bleibt begrenzt, egal wie gross die Seite ist.
#pragma once
#include "plat.h"
#include <stdint.h>
#include <string>
#include <vector>

namespace html {

struct Run {
    std::string text;
    int16_t link = -1;  // Index in Page::links oder -1
};
struct Block {
    uint8_t kind = 0;  // 0 Absatz, 1 Ueberschrift, 2 Listenpunkt
    std::vector<Run> runs;
};
struct Page {
    std::string url, title;
    std::vector<Block> blocks;
    std::vector<std::string> links;
    size_t textLen = 0;
    void clear() { url.clear(); title.clear(); blocks.clear(); links.clear(); textLen = 0; }
};

// liest den Datenstrom (hoechstens maxRaw Bytes) und fuellt page
void parse(plat::Reader& r, const std::string& baseUrl, Page& page, size_t maxText = 20000, size_t maxRaw = 700000);
// relative Adresse aufloesen ("" = kein brauchbarer Link)
std::string resolve(const std::string& base, const std::string& href);

}  // namespace html
