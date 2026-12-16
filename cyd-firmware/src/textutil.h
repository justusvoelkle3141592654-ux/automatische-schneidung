#pragma once
#include <stdint.h>
#include <string>

// HTML-Tags entfernen, Entities (&amp; &quot; &#8222; ...) in UTF-8 wandeln,
// Leerraum zusammenfassen.
std::string cleanHtml(const std::string& in);
std::string urlEncode(const std::string& s);
std::string urlDecode(const std::string& s);  // %xx und + -> Leerzeichen
void appendUtf8(std::string& out, uint32_t cp);
// "2026-12-15T13:42:10+01:00" -> "13:42"
std::string isoTime(const std::string& iso);
// "2026-12-16T13:17:00Z" (UTC) -> Sekunden seit 1970 (0 = ungueltig)
long long utcSeconds(const std::string& iso);
// UTC-Sekunden -> "14:17" in deutscher Ortszeit (MEZ/MESZ)
std::string localHM(long long utc);
// "2026-12-15T..." -> "15.12."
std::string isoDay(const std::string& iso);
// Zahl mit Tausenderpunkten
std::string groupNum(long long v);
