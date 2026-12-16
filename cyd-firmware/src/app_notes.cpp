// Notizen: Liste mit Farben, Bearbeiten mit Bildschirmtastatur (QWERTZ, Umlaute),
// Loeschen, Scrollen. Bearbeiten geht auch im Browser (http://cyd.local).
#include "apps.h"
#include "notes_store.h"
#include "plat.h"
#include <stdio.h>
#include <vector>

// ───────────────────────────────── Speicher
namespace notes {
static std::vector<std::string> items;
static std::vector<int> colors;
static bool loaded = false;

static void saveAll() {
    plat::putInt("ncount", (int)items.size());
    for (size_t i = 0; i < items.size(); i++) {
        char k[8];
        snprintf(k, sizeof k, "n%d", (int)i);
        plat::putStr(k, items[i]);
        snprintf(k, sizeof k, "nc%d", (int)i);
        plat::putInt(k, colors[i]);
    }
}

void load() {
    if (loaded) return;
    loaded = true;
    int n = plat::getInt("ncount", 0);
    if (n > MAX) n = MAX;
    for (int i = 0; i < n; i++) {
        char k[8];
        snprintf(k, sizeof k, "n%d", i);
        items.push_back(plat::getStr(k, ""));
        snprintf(k, sizeof k, "nc%d", i);
        colors.push_back(plat::getInt(k, i % 5));
    }
}
int count() { load(); return (int)items.size(); }
const std::string& text(int i) { return items[i]; }
int color(int i) { return colors[i]; }
void set(int i, const std::string& t) {
    if (i < 0 || i >= count()) return;
    items[i] = t.size() > (size_t)MAX_LEN ? t.substr(0, MAX_LEN) : t;
    char k[8];
    snprintf(k, sizeof k, "n%d", i);
    plat::putStr(k, items[i]);
}
void setColor(int i, int c) {
    if (i < 0 || i >= count()) return;
    colors[i] = c;
    char k[8];
    snprintf(k, sizeof k, "nc%d", i);
    plat::putInt(k, c);
}
int add(const std::string& t) {
    load();
    if ((int)items.size() >= MAX) return -1;
    items.insert(items.begin(), t);
    colors.insert(colors.begin(), (int)(plat::randomU32() % 5));
    saveAll();
    return 0;
}
void remove(int i) {
    if (i < 0 || i >= count()) return;
    items.erase(items.begin() + i);
    colors.erase(colors.begin() + i);
    char k[8];
    snprintf(k, sizeof k, "n%d", (int)items.size());
    plat::removeKey(k);
    saveAll();
}
std::string title(int i) {
    const std::string& s = items[i];
    size_t nl = s.find('\n');
    std::string t = s.substr(0, nl);
    if (t.empty()) t = "(leer)";
    return t;
}
}  // namespace notes

// ───────────────────────────────── App
namespace {
const uint16_t NOTE_COL[5] = {rgb(255, 196, 64), rgb(82, 140, 255), rgb(52, 208, 120), rgb(255, 96, 140), rgb(170, 120, 255)};

class Notes : public App {
    int view = 0;  // 0 Liste, 1 Bearbeiten
    int sel = -1;
    std::string buf;
    ui::Scroller sc, edSc;
    ui::Keyboard kb;
    bool kbShown = true;
    int confirmDel = -1;
    std::vector<std::string> lines;
    bool linesDirty = true;

public:
    const char* name() override { return "Notizen"; }
    bool portraitOK() override { return true; }
    void enter() override { notes::load(); view = 0; sc.reset(); confirmDel = -1; }
    void leave() override { if (view == 1) save(); }
    bool animated() override {
        bool a = sc.tick();
        if (view == 1) a = edSc.tick() || true;  // Cursor blinkt
        return a;
    }

    void save() {
        if (sel >= 0) notes::set(sel, buf);
    }

    void openNote(int i) {
        sel = i;
        buf = notes::text(i);
        view = 1;
        kbShown = true;
        kb.mode = 0;
        kb.shiftOnce = buf.empty();
        linesDirty = true;
        edSc.reset();
        core::invalidate();
    }

    // ── Liste
    void drawList(Gfx& g) {
        ui::header(g, "Notizen");
        int n = notes::count();
        g.setClip(0, ui::HEADER_H, SCR_W, SCR_H - ui::HEADER_H);
        if (n == 0) ui::emptyState(g, "Noch keine Notizen", "Tippe unten rechts auf +, um eine neue Notiz anzulegen.", 96);
        int y = 44 - (int)sc.offset;
        for (int i = 0; i < n; i++) {
            const int H = 54;
            if (g.visible(0, y, SCR_W, H)) {
                bool del = confirmDel == i;
                ui::card(g, 10, y, SCR_W - 20, H - 6, del ? rgb(70, 24, 34) : col::CARD, 10);
                g.fillRoundRect(10, y, 5, H - 6, 2, NOTE_COL[notes::color(i) % 5]);
                if (del) {
                    g.text(24, y + 15, "Notiz löschen?", F_BODYB, col::TEXT);
                    ui::button(g, SCR_W - 150, y + 8, 64, 32, "Löschen", col::BAD, col::WHITE, F_SMALL);
                    ui::button(g, SCR_W - 80, y + 8, 64, 32, "Nein", col::CARD2, col::TEXT, F_SMALL);
                } else {
                    std::string t = notes::title(i);
                    g.textFit(24, y + 7, t.c_str(), SCR_W - 50, F_BODYB, col::TEXT);
                    const std::string& full = notes::text(i);
                    size_t nl = full.find('\n');
                    std::string prev = nl == std::string::npos ? std::string("") : full.substr(nl + 1);
                    for (auto& ch : prev) if (ch == '\n') ch = ' ';
                    if (prev.empty()) prev = "Keine weiteren Zeilen";
                    g.textFit(24, y + 26, prev.c_str(), SCR_W - 50, F_SMALL, col::MUTE);
                }
            }
            y += H;
        }
        sc.contentH = n * 54 + 60;
        sc.viewH = SCR_H - 44;
        ui::scrollbar(g, SCR_W - 6, 44, SCR_H - 50, sc.contentH, (int)sc.offset);
        g.resetClip();
        // Plus-Knopf
        g.fillCircle(SCR_W - 38, SCR_H - 36, 24, col::ACCENT);
        ui::icon(g, ui::IC_PLUS, SCR_W - 38, SCR_H - 36, 26, col::WHITE);
        if (n > 0 && g.visible(0, SCR_H - 16, 200, 16))
            g.text(14, SCR_H - 16, "Lang drücken zum Löschen", F_SMALL, col::DIM);
    }

    void touchList(const TouchEv& e) {
        if (ui::backHit(e)) { core::home(); return; }
        if (e.type == TouchEv::TAP && (e.x - (SCR_W - 38)) * (e.x - (SCR_W - 38)) + (e.y - (SCR_H - 36)) * (e.y - (SCR_H - 36)) < 900) {
            int i = notes::add("");
            if (i >= 0) openNote(i);
            else core::toast("Maximal 40 Notizen");
            return;
        }
        if (sc.handle(e)) return;
        int idx = (e.y - 44 + (int)sc.offset) / 54;
        if (e.y < 44 || idx < 0 || idx >= notes::count()) return;
        if (e.type == TouchEv::LONG) { confirmDel = idx; core::invalidate(); return; }
        if (e.type != TouchEv::TAP) return;
        if (confirmDel == idx) {
            if (e.x >= SCR_W - 150 && e.x < SCR_W - 86) { notes::remove(idx); core::toast("Notiz gelöscht"); }
            confirmDel = -1;
            core::invalidate();
            return;
        }
        confirmDel = -1;
        openNote(idx);
    }

    // ── Bearbeiten
    int colX() const { return isPortrait() ? 104 : 150; }
    int kbX() const { return isPortrait() ? 124 : 174; }
    void drawEdit(Gfx& g) {
        ui::header(g, "Notiz");
        // Farbe + Tastatur-Schalter in der Kopfzeile
        if (g.visible(0, 0, SCR_W, ui::HEADER_H)) {
            int cx = colX(), kx = kbX();
            g.fillCircle((float)cx, 18, 9, NOTE_COL[notes::color(sel) % 5]);
            g.ring((float)cx, 18, 12, 1.5f, col::LINE);
            g.fillRoundRect(kx, 6, 38, 24, 8, kbShown ? col::ACCENT : col::CARD2);
            ui::icon(g, ui::IC_KEYBOARD, kx + 19.f, 18, 22, col::WHITE);
        }
        kb.y = SCR_H - ui::Keyboard::H;
        int top = ui::HEADER_H + 4;
        int bottom = kbShown ? kb.y : SCR_H;
        if (linesDirty) {
            lines = wrapLines((buf + "\x01").c_str(), SCR_W - 34, F_BODY);
            linesDirty = false;
        }
        const int LH = 18;
        edSc.viewH = bottom - top - 4;
        edSc.contentH = (int)lines.size() * LH + 8;
        g.setClip(0, top, SCR_W, bottom - top);
        g.fillRectA(0, top, SCR_W, bottom - top, col::BG, 215);
        int y = top + 4 - (int)edSc.offset;
        bool blink = (core::now / 500) % 2 == 0;
        for (size_t i = 0; i < lines.size(); i++, y += LH) {
            if (!g.visible(0, y, SCR_W, LH)) continue;
            std::string l = lines[i];
            size_t cpos = l.find('\x01');
            if (cpos != std::string::npos) {
                l.erase(cpos);
                int w = g.text(14, y, l, F_BODY, col::TEXT);
                if (blink) g.fillRect(15 + w, y + 1, 2, 16, col::ACCENT);
            } else {
                g.text(14, y, l, F_BODY, col::TEXT);
            }
        }
        if (buf.empty() && g.visible(0, top, SCR_W, 30)) g.text(22, top + 4, "Schreib etwas ...", F_BODY, col::DIM);
        ui::scrollbar(g, SCR_W - 6, top + 4, bottom - top - 8, edSc.contentH, (int)edSc.offset);
        g.resetClip();
        if (kbShown) kb.draw(g);
    }

    void scrollToCursor() {
        int maxO = edSc.maxOffset();
        edSc.scrollTo((float)maxO);
    }

    void touchEdit(const TouchEv& e) {
        if (ui::backHit(e)) {
            save();
            // leere Notizen nicht aufbewahren
            if (buf.find_first_not_of(" \n") == std::string::npos) notes::remove(sel);
            view = 0;
            core::invalidate();
            return;
        }
        if (e.type == TouchEv::TAP && e.y < ui::HEADER_H) {
            if (abs(e.x - colX()) < 18) { notes::setColor(sel, (notes::color(sel) + 1) % 5); }
            if (e.x >= kbX() - 2 && e.x < kbX() + 44) { kbShown = !kbShown; }
            core::invalidate();
            return;
        }
        if (kbShown && e.y >= kb.y) {
            std::string out;
            int k = kb.onTouch(e, out);
            if (k == ui::Keyboard::K_NONE) return;
            apps::beep(2200, 12);
            if (k == ui::Keyboard::K_TEXT) {
                if ((int)buf.size() < notes::MAX_LEN) buf += out;
            } else if (k == ui::Keyboard::K_BACKSPACE) {
                ui::utf8PopBack(buf);
            } else if (k == ui::Keyboard::K_ENTER) {
                buf += '\n';
            } else if (k == ui::Keyboard::K_HIDE) {
                kbShown = false;
            }
            linesDirty = true;
            // Zeilen neu berechnen, damit zum Cursor gescrollt werden kann
            lines = wrapLines((buf + "\x01").c_str(), SCR_W - 34, F_BODY);
            linesDirty = false;
            edSc.contentH = (int)lines.size() * 18 + 8;
            scrollToCursor();
            core::invalidate();
            return;
        }
        if (edSc.handle(e)) return;
        if (e.type == TouchEv::TAP && !kbShown) { kbShown = true; core::invalidate(); }
    }

    void draw(Gfx& g) override {
        if (view == 0) drawList(g);
        else drawEdit(g);
    }
    void onTouch(const TouchEv& e) override {
        if (view == 0) touchList(e);
        else touchEdit(e);
    }
};
Notes inst;
}  // namespace

App* apps::notes() { return &inst; }
