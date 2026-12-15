#include "textutil.h"
#include <stdint.h>
#include <stdlib.h>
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
