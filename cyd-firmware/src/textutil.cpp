#include "textutil.h"
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) out += (char)cp;
    else if (cp < 0x800) { out += (char)(0xC0 | (cp >> 6)); out += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) {
        out += (char)(0xE0 | (cp >> 12)); out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18)); out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F)); out += (char)(0x80 | (cp & 0x3F));
    }
}

static const struct { const char* n; uint32_t cp; } ENT[] = {
    {"amp", '&'}, {"quot", '"'}, {"apos", '\''}, {"lt", '<'}, {"gt", '>'}, {"nbsp", ' '},
    {"auml", 0xE4}, {"ouml", 0xF6}, {"uuml", 0xFC}, {"Auml", 0xC4}, {"Ouml", 0xD6}, {"Uuml", 0xDC},
    {"szlig", 0xDF}, {"bdquo", 0x201E}, {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"ndash", 0x2013},
    {"mdash", 0x2014}, {"hellip", 0x2026}, {"euro", 0x20AC}, {"shy", 0}, {"lsquo", 0x2018}, {"rsquo", 0x2019},
};

std::string cleanHtml(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    bool space = false;
    for (size_t i = 0; i < in.size(); i++) {
        char c = in[i];
        if (c == '<') {
            size_t e = in.find('>', i);
            if (e == std::string::npos) break;
            // <br> -> Zeilenumbruch
            if (in.compare(i, 3, "<br") == 0) { out += '\n'; space = false; }
            i = e;
            continue;
        }
        if (c == '&') {
            size_t e = in.find(';', i);
            if (e != std::string::npos && e - i < 10) {
                std::string n = in.substr(i + 1, e - i - 1);
                uint32_t cp = 0xFFFFFFFF;
                if (!n.empty() && n[0] == '#') cp = (uint32_t)strtoul(n.c_str() + (n[1] == 'x' ? 2 : 1), nullptr, n[1] == 'x' ? 16 : 10);
                else for (auto& en : ENT) if (n == en.n) { cp = en.cp; break; }
                if (cp != 0xFFFFFFFF) {
                    if (cp == ' ' || cp == 0xA0) { if (!space && !out.empty()) out += ' '; space = true; }
                    else if (cp) { appendUtf8(out, cp); space = false; }
                    i = e;
                    continue;
                }
            }
        }
        if (c == '\r' || c == '\t' || c == '\n' || c == ' ') {
            if (!space && !out.empty() && out.back() != '\n') out += ' ';
            space = true;
            continue;
        }
        out += c;
        space = false;
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '\n')) out.pop_back();
    return out;
}

std::string urlEncode(const std::string& s) {
    std::string o;
    const char* hex = "0123456789ABCDEF";
    for (unsigned char c : s) {
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
        else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
    }
    return o;
}

std::string isoTime(const std::string& iso) { return iso.size() >= 16 ? iso.substr(11, 5) : ""; }
static long long daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    long long era = (y >= 0 ? y : y - 399) / 400;
    unsigned yoe = (unsigned)(y - era * 400);
    unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + (long long)doe - 719468;
}
long long utcSeconds(const std::string& iso) {
    if (iso.size() < 19) return 0;
    int Y = atoi(iso.substr(0, 4).c_str()), M = atoi(iso.substr(5, 2).c_str()), D = atoi(iso.substr(8, 2).c_str());
    int h = atoi(iso.substr(11, 2).c_str()), mi = atoi(iso.substr(14, 2).c_str()), se = atoi(iso.substr(17, 2).c_str());
    if (Y < 2000 || M < 1 || M > 12) return 0;
    return daysFromCivil(Y, M, D) * 86400 + h * 3600 + mi * 60 + se;
}
std::string localHM(long long utc) {
    if (utc <= 0) return "";
    // Sommerzeit: letzter Sonntag im Maerz 01:00 UTC bis letzter Sonntag im Oktober 01:00 UTC
    long long days = utc / 86400;
    long long y = 1970 + days / 366;
    while (daysFromCivil((int)y + 1, 1, 1) <= days) y++;
    auto lastSunday = [](int yy, int mm) {
        long long d = daysFromCivil(yy, mm, 31);
        long long wd = (d + 4) % 7;  // 0 = Sonntag
        return d - wd;
    };
    long long s0 = lastSunday((int)y, 3) * 86400 + 3600, s1 = lastSunday((int)y, 10) * 86400 + 3600;
    long long t = utc + ((utc >= s0 && utc < s1) ? 7200 : 3600);
    int sec = (int)(t % 86400);
    char b[8];
    snprintf(b, sizeof b, "%02d:%02d", sec / 3600, (sec / 60) % 60);
    return b;
}

std::string isoDay(const std::string& iso) {
    if (iso.size() < 10) return "";
    return iso.substr(8, 2) + "." + iso.substr(5, 2) + ".";
}

std::string groupNum(long long v) {
    bool neg = v < 0;
    if (neg) v = -v;
    std::string s = std::to_string(v), o;
    int n = 0;
    for (int i = (int)s.size() - 1; i >= 0; i--) {
        o.insert(o.begin(), s[i]);
        if (++n % 3 == 0 && i > 0) o.insert(o.begin(), '.');
    }
    return neg ? "-" + o : o;
}

std::string urlDecode(const std::string& enc) {
    std::string dec;
    dec.reserve(enc.size());
    for (size_t i = 0; i < enc.size(); i++) {
        if (enc[i] == '%' && i + 2 < enc.size() && isxdigit((unsigned char)enc[i + 1]) && isxdigit((unsigned char)enc[i + 2])) {
            dec += (char)strtol(enc.substr(i + 1, 2).c_str(), nullptr, 16);
            i += 2;
        } else dec += enc[i] == '+' ? ' ' : enc[i];
    }
    return dec;
}
