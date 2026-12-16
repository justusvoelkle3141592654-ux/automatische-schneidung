// Kleiner HTML-Leser fuer den eingebauten Browser: liest eine Webseite als
// Datenstrom und macht daraus Absaetze, Ueberschriften und Links (ohne
// JavaScript, ohne Bilder). Speicher bleibt begrenzt, egal wie gross die Seite ist.
#pragma once
#include "plat.h"
#include <stdint.h>
#include <string>
#include <vector>

namespace html {

// Kompakt gespeichert (wenig RAM): aller Text in einem String, Abschnitte als
// Verweise darauf, Links in einem gemeinsamen Puffer.
struct Run {
    uint32_t off;     // Start in Page::text
    uint16_t len;
    int16_t link;     // Index des Links oder -1
    uint8_t kind;     // 0 Absatz, 1 Ueberschrift, 2 Listenpunkt
    uint8_t start;    // 1 = beginnt einen neuen Absatz
};
struct Page {
    std::string url, title;
    std::string text;
    std::vector<Run> runs;
    std::string linkPool;           // Links mit '\n' getrennt (gleicher Server: nur Pfad)
    std::vector<uint32_t> linkOff;
    std::string origin;             // "https://host"
    size_t textLen() const { return text.size(); }
    int linkCount() const { return (int)linkOff.size(); }
    std::string link(int i) const;
    void clear() {
        url.clear(); title.clear(); text.clear(); runs.clear(); linkPool.clear(); linkOff.clear(); origin.clear();
    }
};

// liest den Datenstrom (hoechstens maxRaw Bytes) und fuellt page
void parse(plat::Reader& r, const std::string& baseUrl, Page& page, size_t maxText = 12000, size_t maxRaw = 700000);
// relative Adresse aufloesen ("" = kein brauchbarer Link)
std::string resolve(const std::string& base, const std::string& href);

}  // namespace html
