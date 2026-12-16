#include "htmllite.h"
#include "textutil.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

namespace html {
namespace {

const struct { const char* n; uint32_t cp; } ENT[] = {
    {"amp", '&'}, {"quot", '"'}, {"apos", '\''}, {"lt", '<'}, {"gt", '>'}, {"nbsp", ' '},
    {"auml", 0xE4}, {"ouml", 0xF6}, {"uuml", 0xFC}, {"Auml", 0xC4}, {"Ouml", 0xD6}, {"Uuml", 0xDC},
    {"szlig", 0xDF}, {"bdquo", 0x201E}, {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"ndash", 0x2013},
    {"mdash", 0x2014}, {"hellip", 0x2026}, {"euro", 0x20AC}, {"shy", 0}, {"lsquo", 0x2018},
    {"rsquo", 0x2019}, {"sbquo", 0x201A}, {"laquo", 0xAB}, {"raquo", 0xBB}, {"middot", 0xB7},
    {"copy", 0xA9}, {"deg", 0xB0}, {"eacute", 0xE9}, {"egrave", 0xE8}, {"aacute", 0xE1},
    {"agrave", 0xE0}, {"ccedil", 0xE7}, {"thinsp", ' '}, {"ensp", ' '}, {"emsp", ' '}, {"zwnj", 0},
    {"times", 0xD7}, {"bull", 0x2022}, {"rarr", 0x2192}, {"larr", 0x2190}, {"#039", '\''},
};

// Elemente, deren Inhalt komplett uebersprungen wird
const char* SKIP[] = {"script", "style", "svg", "noscript", "template", "iframe", "select", "button",
                      "sup", "math", "canvas", "video", "audio", "object", "textarea",
                      "nav", "footer", "dialog"};
const char* BLOCKS[] = {"p", "div", "br", "li", "tr", "table", "ul", "ol", "section", "article", "header",
                        "footer", "nav", "main", "blockquote", "pre", "dt", "dd", "figure", "figcaption",
                        "form", "h1", "h2", "h3", "h4", "h5", "h6", "hr", "aside", "summary", "details",
                        "caption", "dl", "center", "address", "td", "th"};
const char* VOIDS[] = {"br", "img", "hr", "meta", "link", "input", "source", "wbr", "area", "base", "col"};

bool inList(const std::string& n, const char* const* l, size_t cnt) {
    for (size_t i = 0; i < cnt; i++)
        if (n == l[i]) return true;
    return false;
}
#define IN(n, arr) inList(n, arr, sizeof(arr) / sizeof(arr[0]))

// UTF-8 pruefen, ungueltige Bytes als Latin-1 deuten
void appendFixed(std::string& out, const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        bool ok = n >= 0 && i + n < s.size() + (n == 0 ? 1 : 0);
        for (int k = 1; ok && k <= n; k++)
            if (i + k >= s.size() || ((unsigned char)s[i + k] >> 6) != 2) ok = false;
        if (ok) { out.append(s, i, n + 1); i += n + 1; }
        else { appendUtf8(out, c); i++; }
    }
}

std::string attr(const std::string& tag, const char* name) {
    size_t nl = strlen(name);
    for (size_t p = 0; (p = tag.find(name, p)) != std::string::npos; p += nl) {
        if (p == 0 || !(isspace((unsigned char)tag[p - 1]))) continue;
        size_t q = p + nl;
        while (q < tag.size() && tag[q] == ' ') q++;
        if (q >= tag.size() || tag[q] != '=') continue;
        q++;
        while (q < tag.size() && tag[q] == ' ') q++;
        if (q >= tag.size()) return "";
        char qc = tag[q];
        if (qc == '"' || qc == '\'') {
            size_t e = tag.find(qc, q + 1);
            return tag.substr(q + 1, e == std::string::npos ? std::string::npos : e - q - 1);
        }
        size_t e = q;
        while (e < tag.size() && !isspace((unsigned char)tag[e])) e++;
        return tag.substr(q, e - q);
    }
    return "";
}

std::string decodeEntities(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '&') {
            size_t e = s.find(';', i);
            if (e != std::string::npos && e - i < 10) {
                std::string n = s.substr(i + 1, e - i - 1);
                uint32_t cp = 0xFFFFFFFF;
                if (n.size() > 1 && n[0] == '#')
                    cp = (uint32_t)strtoul(n.c_str() + ((n[1] == 'x' || n[1] == 'X') ? 2 : 1), nullptr,
                                           (n[1] == 'x' || n[1] == 'X') ? 16 : 10);
                else
                    for (auto& en : ENT)
                        if (n == en.n) { cp = en.cp; break; }
                if (cp != 0xFFFFFFFF) {
                    if (cp == 0xA0) cp = ' ';
                    if (cp) appendUtf8(o, cp);
                    i = e;
                    continue;
                }
            }
        }
        o += s[i];
    }
    return o;
}

class Parser {
public:
    Parser(const std::string& base, Page& p, size_t maxText) : base(base), page(p), maxText(maxText) {}
    bool full() const { return page.text.size() >= maxText; }

    void text(const std::string& raw) {
        if (skipName.size()) return;
        if (inTitle) { titleBuf += raw; return; }
        if (full()) return;
        std::string fixed;
        appendFixed(fixed, raw);
        std::string t = decodeEntities(fixed);
        // Leerraum zusammenfassen
        std::string o;
        for (char c : t) {
            bool sp = c == ' ' || c == '\n' || c == '\r' || c == '\t';
            if (sp) { pendingSpace = true; continue; }
            if (pendingSpace && haveText) o += ' ';
            pendingSpace = false;
            o += c;
            haveText = true;
        }
        if (o.empty()) return;
        bool newBlock = page.runs.empty() || blockClosed;
        if (newBlock || page.runs.back().link != curLink) {
            // Leerzeichen am Anfang gehoert nicht zum Link
            if (!newBlock && o[0] == ' ') { page.text += ' '; page.runs.back().len++; o.erase(0, 1); }
            Run r;
            r.off = (uint32_t)page.text.size();
            r.len = 0;
            r.link = (int16_t)curLink;
            r.kind = newBlock ? nextKind : page.runs.back().kind;
            r.start = newBlock ? 1 : 0;
            page.runs.push_back(r);
            blockClosed = false;
        }
        if (page.runs.back().len + o.size() > 60000) return;
        page.text += o;
        page.runs.back().len += (uint16_t)o.size();
    }

    void endBlock(uint8_t kindAfter = 0) {
        blockClosed = true;
        haveText = false;
        pendingSpace = false;
        nextKind = kindAfter;
    }

    void tag(const std::string& t) {
        if (t.empty() || t[0] == '!' || t[0] == '?') return;
        bool closing = t[0] == '/';
        size_t s = closing ? 1 : 0, e = s;
        while (e < t.size() && (isalnum((unsigned char)t[e]))) e++;
        std::string name = t.substr(s, e - s);
        for (auto& c : name) c = (char)tolower((unsigned char)c);
        if (name.empty()) return;
        bool selfClose = !t.empty() && t.back() == '/';

        if (skipName.size()) {
            if (name == skipName) {
                if (closing) { if (--skipDepth <= 0) skipName.clear(); }
                else if (!selfClose) skipDepth++;
            }
            return;
        }
        if (name == "title") {
            if (!closing && page.title.empty()) { inTitle = true; titleBuf.clear(); }
            else if (closing && inTitle) {
                inTitle = false;
                std::string f;
                appendFixed(f, titleBuf);
                page.title = cleanHtml(decodeEntities(f));
            }
            return;
        }
        if (name == "body") { skipName.clear(); return; }
        bool isVoid = IN(name, VOIDS);
        if (!closing && !isVoid && !selfClose) {
            bool hide = IN(name, SKIP) || t.find(" hidden") != std::string::npos ||
                        t.find("aria-hidden=\"true\"") != std::string::npos ||
                        t.find("display:none") != std::string::npos;
            if (hide && name != "body" && name != "html") { skipName = name; skipDepth = 1; return; }
        }
        if (name == "a") {
            if (closing) { curLink = -1; return; }
            std::string u = resolve(base, decodeEntities(attr(t, "href")));
            curLink = -1;
            if (!u.empty() && page.linkOff.size() < 250 && u.size() < 300) {
                if (!page.origin.empty() && u.rfind(page.origin + "/", 0) == 0) u.erase(0, page.origin.size());
                page.linkOff.push_back((uint32_t)page.linkPool.size());
                page.linkPool += u;
                page.linkPool += '\n';
                curLink = (int)page.linkOff.size() - 1;
            }
            return;
        }
        if (name == "img" && !closing) {
            std::string alt = attr(t, "alt");
            if (alt.size() > 2 && alt.size() < 60 && curLink >= 0) text("[" + alt + "] ");
            return;
        }
        if (name == "td" || name == "th") { if (!closing) text(" "); pendingSpace = true; return; }
        if (IN(name, BLOCKS)) {
            bool heading = name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6';
            if (!closing && heading) endBlock(1);
            else if (!closing && name == "li") endBlock(2);
            else endBlock(0);
        }
    }

private:
    std::string base;
    Page& page;
    size_t maxText;
    std::string skipName, titleBuf;
    int skipDepth = 0;
    bool inTitle = false;
    int curLink = -1;
    bool blockClosed = true, haveText = false, pendingSpace = false;
    uint8_t nextKind = 0;
};

}  // namespace

std::string resolve(const std::string& base, const std::string& href0) {
    std::string href = href0;
    while (!href.empty() && isspace((unsigned char)href.back())) href.pop_back();
    while (!href.empty() && isspace((unsigned char)href[0])) href.erase(0, 1);
    if (href.empty() || href[0] == '#') return "";
    if (href.rfind("javascript:", 0) == 0 || href.rfind("mailto:", 0) == 0 || href.rfind("tel:", 0) == 0 ||
        href.rfind("data:", 0) == 0)
        return "";
    size_t hash = href.find('#');
    if (hash != std::string::npos) href.erase(hash);
    std::string out;
    if (href.rfind("http://", 0) == 0 || href.rfind("https://", 0) == 0) out = href;
    else {
        size_t se = base.find("://");
        if (se == std::string::npos) return "";
        std::string scheme = base.substr(0, se);
        size_t hostEnd = base.find('/', se + 3);
        std::string origin = base.substr(0, hostEnd);
        if (href.rfind("//", 0) == 0) out = scheme + ":" + href;
        else if (href[0] == '/') out = origin + href;
        else if (href[0] == '?') {
            size_t q = base.find('?');
            out = base.substr(0, q) + href;
        } else {
            std::string dir = hostEnd == std::string::npos ? origin + "/" : base.substr(0, base.rfind('/', base.find('?')) + 1);
            if (dir.size() < origin.size() + 1) dir = origin + "/";
            out = dir + href;
            // ./ und ../ aufloesen
            size_t p;
            while ((p = out.find("/./")) != std::string::npos) out.erase(p, 2);
            while ((p = out.find("/../")) != std::string::npos && p > origin.size()) {
                size_t prev = out.rfind('/', p - 1);
                if (prev == std::string::npos || prev < origin.size()) break;
                out.erase(prev, p + 3 - prev);
            }
        }
    }
    // Weiterleitungen von Suchmaschinen direkt aufloesen (…?uddg=ZIEL)
    size_t u = out.find("uddg=");
    if (u != std::string::npos && out.find("duckduckgo.com") != std::string::npos) {
        std::string enc = out.substr(u + 5);
        size_t amp = enc.find('&');
        if (amp != std::string::npos) enc.erase(amp);
        std::string dec = urlDecode(enc);
        if (dec.rfind("http", 0) == 0) out = dec;
    }
    if (out.size() > 400) return "";
    return out;
}

std::string Page::link(int i) const {
    if (i < 0 || i >= (int)linkOff.size()) return "";
    size_t a = linkOff[i], e = linkPool.find('\n', a);
    std::string u = linkPool.substr(a, e == std::string::npos ? std::string::npos : e - a);
    if (!u.empty() && u[0] == '/') u = origin + u;
    return u;
}

void parse(plat::Reader& r, const std::string& baseUrl, Page& page, size_t maxText, size_t maxRaw) {
    {
        size_t se = baseUrl.find("://");
        size_t he = se == std::string::npos ? std::string::npos : baseUrl.find('/', se + 3);
        page.origin = se == std::string::npos ? "" : baseUrl.substr(0, he);
    }
    page.text.reserve(maxText + 512);
    Parser p(baseUrl, page, maxText);
    std::string txt, tg;
    char buf[512];
    size_t total = 0;
    int st = 0;  // 0 Text, 1 Tag, 2 Kommentar
    char quote = 0;
    int dash = 0;
    while (total < maxRaw && !p.full()) {
        size_t n = r.readBytes(buf, sizeof buf);
        if (n == 0) break;
        total += n;
        for (size_t i = 0; i < n; i++) {
            char c = buf[i];
            if (st == 0) {
                if (c == '<') {
                    if (!txt.empty()) { p.text(txt); txt.clear(); }
                    st = 1;
                    tg.clear();
                    quote = 0;
                } else if (txt.size() < 4000) txt += c;
            } else if (st == 1) {
                if (quote) {
                    if (c == quote) quote = 0;
                    if (tg.size() < 1500) tg += c;
                } else if (c == '>') {
                    st = 0;
                    p.tag(tg);
                } else {
                    if ((c == '"' || c == '\'') && !tg.empty() && (tg.back() == '=' || tg.back() == ' ')) quote = c;
                    if (tg.size() < 1500) tg += c;
                    if (tg.size() == 3 && tg == "!--") { st = 2; dash = 0; }
                }
            } else {  // Kommentar bis -->
                if (c == '-') dash++;
                else {
                    if (c == '>' && dash >= 2) st = 0;
                    dash = 0;
                }
            }
        }
    }
    if (!txt.empty() && st == 0) p.text(txt);
    // leere Abschnitte entfernen, Speicher straffen
    std::vector<Run> keep;
    keep.reserve(page.runs.size());
    for (size_t i = 0; i < page.runs.size(); i++) {
        Run r = page.runs[i];
        if (r.len == 0) {
            if (r.start && i + 1 < page.runs.size()) page.runs[i + 1].start = 1;
            continue;
        }
        keep.push_back(r);
    }
    page.runs.swap(keep);
    page.text.shrink_to_fit();
    page.linkPool.shrink_to_fit();
}

}  // namespace html
