// Personalisieren: Akzentfarbe, Hintergrund, Abdunkelung, Kachelstil, Begruessung
// mit Namen, Nachtmodus, Start-Rubrik der Nachrichten und Apps auf dem Startbildschirm.
#include "apps.h"
#include "perso.h"
#include "plat.h"
#include "store.h"
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <vector>

namespace {

const char* NEWS_TABS[6] = {"Top", "Inland", "Ausland", "Wirtschaft", "Sport", "Wissen"};

enum Item { I_ACCENT, I_WALL, I_PHOTO, I_DIM, I_TILES, I_GREET, I_NAME, I_NIGHT, I_NFROM, I_NTO, I_NBRIGHT, I_NEWS, I_APPS, I_COUNT };
const int H_BIG = 78, H_ROW = 48;
int itemH(int i) { return (i == I_ACCENT || i == I_WALL || i == I_DIM || i == I_TILES) ? H_BIG : H_ROW; }

uint16_t rgbOf(uint32_t c) { return rgb((c >> 16) & 255, (c >> 8) & 255, c & 255); }

class Perso : public App {
    int view = 0;  // 0 Liste, 1 Name eingeben, 2 Apps waehlen
    ui::Scroller sc, appSc;
    ui::Keyboard kb;
    std::string buf;
    std::vector<std::string> enabled;  // Schluessel der sichtbaren Kacheln (Reihenfolge)

    bool visible(int i) const {
        if (!perso::nightOn && (i == I_NFROM || i == I_NTO || i == I_NBRIGHT)) return false;
        if (!perso::greet && i == I_NAME) return false;
        return true;
    }

    // ── Bausteine
    void title(Gfx& g, int y, const char* t, const char* sub = nullptr) {
        g.text(22, y + 8, t, F_BODYB, col::TEXT);
        if (sub) g.textFit(SCR_W - 22, y + 10, sub, 150, F_SMALL, col::MUTE, AL_RIGHT);
    }
    void chevron(Gfx& g, int y) {
        g.line(SCR_W - 30, (float)y + 18, SCR_W - 24, (float)y + 24, 2, col::DIM);
        g.line(SCR_W - 24, (float)y + 24, SCR_W - 30, (float)y + 30, 2, col::DIM);
    }
    void toggle(Gfx& g, int y, bool on) {
        int x = SCR_W - 66;
        g.fillRoundRect(x, y + 13, 44, 24, 12, on ? col::ACCENT : col::CARD2);
        g.fillCircle((float)(on ? x + 32 : x + 12), (float)y + 25, 9, col::WHITE);
    }
    void stepper(Gfx& g, int y, const char* val) {
        int x = SCR_W - 140;
        g.fillRoundRect(x, y + 10, 30, 28, 8, col::CARD2);
        g.fillRoundRect(x + 88, y + 10, 30, 28, 8, col::CARD2);
        g.fillRect(x + 9, y + 23, 12, 2, col::TEXT);
        g.fillRect(x + 97, y + 23, 12, 2, col::TEXT);
        g.fillRect(x + 102, y + 18, 2, 12, col::TEXT);
        g.text(x + 59, y + 15, val, F_BODYB, col::ACCENT, AL_CENTER);
    }
    // n gleich breite Auswahlknoepfe unter dem Titel
    void pills(Gfx& g, int y, const char* const* labels, int n, int active) {
        int x0 = 20, w = (SCR_W - 40 - (n - 1) * 6) / n;
        for (int i = 0; i < n; i++) ui::pill(g, x0 + i * (w + 6), y + 40, w, 28, labels[i], i == active);
    }
    int pillHit(const TouchEv& e, int y, int n) {
        if (e.y < y + 36 || e.y > y + 72) return -1;
        int w = (SCR_W - 40 - (n - 1) * 6) / n;
        int k = (e.x - 20) / (w + 6);
        return (k >= 0 && k < n && e.x >= 20) ? k : -1;
    }
    static std::string hm(int m) {
        char b[8];
        snprintf(b, sizeof b, "%02d:%02d", m / 60, m % 60);
        return b;
    }

    void drawItem(Gfx& g, int i, int y) {
        int h = itemH(i);
        if (!g.visible(0, y, SCR_W, h)) return;
        ui::card(g, 10, y, SCR_W - 20, h - 6, col::CARD, 12);
        switch (i) {
            case I_ACCENT: {
                int ai = perso::accentIndex();
                title(g, y, "Akzentfarbe", ai >= 0 ? perso::ACCENT_NAMES[ai] : "Eigene");
                int step = (SCR_W - 40) / perso::NACCENT;
                for (int k = 0; k < perso::NACCENT; k++) {
                    float cx = 20 + step * k + step / 2.f, cy = y + 52;
                    if (k == ai) g.ring(cx, cy, 14, 2, col::WHITE);
                    g.fillCircle(cx, cy, 10.5f, rgbOf(perso::ACCENTS[k]));
                }
                break;
            }
            case I_WALL: {
                static const char* L[4] = {"Aus", "Katze", "Eigenes", "Verlauf"};
                bool has = store::wallpaper(false) != nullptr;
                title(g, y, "Hintergrund", has ? nullptr : "Eigenes: Foto wählen");
                pills(g, y, L, 4, perso::wall);
                break;
            }
            case I_PHOTO: {
                char s[48];
                int n = store::photoCount();
                snprintf(s, sizeof s, n ? "%d eigene Fotos in der Galerie" : "Fotos über die Begleit-App hochladen", n);
                g.text(22, y + 6, "Foto als Hintergrund", F_BODYB, col::TEXT);
                g.textFit(22, y + 24, s, SCR_W - 80, F_SMALL, col::MUTE);
                chevron(g, y);
                break;
            }
            case I_DIM: {
                static const char* L[4] = {"Aus", "Leicht", "Mittel", "Stark"};
                title(g, y, "Abdunkeln", "für bessere Lesbarkeit");
                pills(g, y, L, 4, perso::wallDim);
                break;
            }
            case I_TILES: {
                static const char* L[3] = {"Farbig", "Akzent", "Glas"};
                title(g, y, "Kachelstil");
                pills(g, y, L, 3, perso::tileStyle);
                break;
            }
            case I_GREET:
                g.text(22, y + 6, "Begrüßung", F_BODYB, col::TEXT);
                g.textFit(22, y + 24, "„Guten Morgen“ auf dem Startbildschirm", SCR_W - 110, F_SMALL, col::MUTE);
                toggle(g, y, perso::greet);
                break;
            case I_NAME:
                g.text(22, y + 6, "Dein Name", F_BODYB, col::TEXT);
                g.textFit(22, y + 24, perso::name.empty() ? "antippen zum Eingeben" : perso::name.c_str(), SCR_W - 80, F_SMALL,
                          perso::name.empty() ? col::MUTE : col::ACCENT);
                chevron(g, y);
                break;
            case I_NIGHT:
                g.text(22, y + 6, "Nachtmodus", F_BODYB, col::TEXT);
                g.textFit(22, y + 24, "Bildschirm nachts automatisch dunkler", SCR_W - 110, F_SMALL, col::MUTE);
                toggle(g, y, perso::nightOn);
                break;
            case I_NFROM:
                g.text(22, y + 14, "Ab", F_BODYB, col::TEXT);
                stepper(g, y, hm(perso::nightFrom).c_str());
                break;
            case I_NTO:
                g.text(22, y + 14, "Bis", F_BODYB, col::TEXT);
                stepper(g, y, hm(perso::nightTo).c_str());
                break;
            case I_NBRIGHT: {
                char b[8];
                snprintf(b, sizeof b, "%d %%", perso::nightBright * 100 / 255);
                g.text(22, y + 14, "Helligkeit", F_BODYB, col::TEXT);
                stepper(g, y, b);
                break;
            }
            case I_NEWS:
                g.text(22, y + 6, "Nachrichten starten mit", F_BODYB, col::TEXT);
                g.text(22, y + 24, "antippen zum Wechseln", F_SMALL, col::MUTE);
                g.text(SCR_W - 24, y + 14, NEWS_TABS[perso::newsTab % 6], F_BODYB, col::ACCENT, AL_RIGHT);
                break;
            case I_APPS: {
                g.text(22, y + 6, "Apps auf dem Startbildschirm", F_BODYB, col::TEXT);
                char s[40];
                loadEnabled();
                snprintf(s, sizeof s, "%d von %d sichtbar", (int)enabled.size(), apps::tileCount());
                g.text(22, y + 24, s, F_SMALL, col::MUTE);
                chevron(g, y);
                break;
            }
        }
    }

    // ── Apps-Auswahl
    void loadEnabled() {
        enabled.clear();
        std::string a = plat::getStr("apps", "");
        size_t p = 0;
        while (p < a.size()) {
            size_t e = a.find(',', p);
            if (e == std::string::npos) e = a.size();
            std::string k = a.substr(p, e - p);
            for (int i = 0; i < apps::tileCount(); i++)
                if (k == apps::tileKey(i) && std::find(enabled.begin(), enabled.end(), k) == enabled.end()) enabled.push_back(k);
            p = e + 1;
        }
        if (enabled.empty())
            for (int i = 0; i < apps::tileCount(); i++) enabled.push_back(apps::tileKey(i));
    }
    void saveEnabled() {
        std::string s;
        for (auto& k : enabled) { if (!s.empty()) s += ","; s += k; }
        plat::putStr("apps", s);
        apps::homeReload();
    }

    void drawApps(Gfx& g) {
        ui::header(g, "Apps wählen");
        g.setClip(0, ui::HEADER_H, SCR_W, SCR_H - ui::HEADER_H);
        int y = 44 - (int)appSc.offset;
        int n = apps::tileCount();
        for (int i = 0; i < n; i++, y += 40) {
            if (!g.visible(0, y, SCR_W, 40)) continue;
            const char* k = apps::tileKey(i);
            bool on = std::find(enabled.begin(), enabled.end(), k) != enabled.end();
            bool fixed = !strcmp(k, "settings");
            ui::card(g, 10, y, SCR_W - 20, 36, col::CARD, 10);
            g.text(22, y + 9, apps::tileLabel(i), F_BODY, fixed ? col::MUTE : col::TEXT);
            int bx = SCR_W - 46;
            if (on) {
                g.fillRoundRect(bx, y + 7, 22, 22, 6, fixed ? col::DIM : col::ACCENT);
                ui::icon(g, ui::IC_CHECK, bx + 11, (float)y + 18, 14, col::WHITE);
            } else {
                g.roundRect(bx, y + 7, 22, 22, 6, col::DIM, 2);
            }
        }
        appSc.contentH = n * 40 + 8;
        appSc.viewH = SCR_H - 44;
        g.resetClip();
    }

    void drawName(Gfx& g) {
        ui::header(g, "Dein Name");
        int fy = 48;
        g.fillRoundRect(16, fy, SCR_W - 32, 36, 10, col::CARD2);
        std::string s = buf;
        if ((core::now / 500) % 2) s += "|";
        g.textFit(28, fy + 9, s.empty() ? " " : s.c_str(), SCR_W - 56, F_BODYB, col::TEXT);
        if (buf.empty()) g.text(30, fy + 9, "z. B. Justus", F_BODY, col::DIM);
        if (isPortrait()) g.text(SCR_W / 2, fy + 50, "Fertig mit ⏎", F_SMALL, col::MUTE, AL_CENTER);
        kb.y = SCR_H - ui::Keyboard::H;
        kb.draw(g);
    }

public:
    const char* name() override { return "Personalisieren"; }
    bool portraitOK() override { return true; }
    void enter() override {
        view = 0;
        sc.reset();
        loadEnabled();
    }
    bool animated() override { return view == 1 || sc.tick() || appSc.tick(); }

    void draw(Gfx& g) override {
        if (view == 1) { drawName(g); return; }
        if (view == 2) { drawApps(g); return; }
        ui::header(g, "Personalisieren");
        g.setClip(0, ui::HEADER_H, SCR_W, SCR_H - ui::HEADER_H);
        int y = 44 - (int)sc.offset;
        for (int i = 0; i < I_COUNT; i++) {
            if (!visible(i)) continue;
            drawItem(g, i, y);
            y += itemH(i);
        }
        sc.contentH = y + (int)sc.offset - 44 + 4;
        sc.viewH = SCR_H - 44;
        g.resetClip();
    }

    void onTouch(const TouchEv& e) override {
        if (view == 1) { touchName(e); return; }
        if (view == 2) { touchApps(e); return; }
        if (ui::backHit(e)) { core::home(); return; }
        if (sc.handle(e)) { core::invalidate(); return; }
        if (e.type != TouchEv::TAP) return;
        int y = 44 - (int)sc.offset;
        for (int i = 0; i < I_COUNT; i++) {
            if (!visible(i)) continue;
            int h = itemH(i);
            if (e.y >= y && e.y < y + h) { tapItem(i, e, y); break; }
            y += h;
        }
        core::invalidate();
    }

    void tapItem(int i, const TouchEv& e, int y) {
        apps::beep(2000, 10);
        switch (i) {
            case I_ACCENT: {
                if (e.y < y + 34) return;
                int step = (SCR_W - 40) / perso::NACCENT;
                int k = (e.x - 20) / step;
                if (k >= 0 && k < perso::NACCENT) perso::setAccent(perso::ACCENTS[k]);
                break;
            }
            case I_WALL: {
                int k = pillHit(e, y, 4);
                if (k < 0) return;
                if (k == perso::W_CUSTOM && !store::wallpaper(false)) {
                    if (store::photoCount()) { core::go(apps::photos()); core::toast("Foto öffnen und „Als Hintergrund“ tippen", 3000); }
                    else core::toast("Erst ein Foto über die Begleit-App hochladen", 3000);
                    return;
                }
                perso::setWall(k);
                break;
            }
            case I_PHOTO:
                if (store::photoCount()) {
                    core::go(apps::photos());
                    core::toast("Foto öffnen und „Als Hintergrund“ tippen", 3000);
                } else {
                    std::string s = plat::wifiState() == plat::NET_CONNECTED ? "Begleit-App: http://" + plat::wifiIp() : std::string("Erst WLAN verbinden");
                    core::toast(s, 3500);
                }
                break;
            case I_DIM: { int k = pillHit(e, y, 4); if (k >= 0) perso::setWallDim(k); break; }
            case I_TILES: { int k = pillHit(e, y, 3); if (k >= 0) perso::setTileStyle(k); break; }
            case I_GREET: perso::setGreet(!perso::greet); break;
            case I_NAME:
                buf = perso::name;
                kb.mode = 0;
                kb.shiftOnce = buf.empty();
                view = 1;
                break;
            case I_NIGHT:
                perso::setNight(!perso::nightOn, perso::nightFrom, perso::nightTo, perso::nightBright);
                break;
            case I_NFROM: case I_NTO: case I_NBRIGHT: {
                int x = SCR_W - 140, d = 0;
                if (e.x >= x - 6 && e.x < x + 36) d = -1;
                else if (e.x >= x + 82 && e.x < x + 124) d = 1;
                if (!d) return;
                int f = perso::nightFrom, t = perso::nightTo, b = perso::nightBright;
                if (i == I_NFROM) f += d * 30;
                else if (i == I_NTO) t += d * 30;
                else b = std::max(5, std::min(200, b + d * 10));
                perso::setNight(true, f, t, b);
                if (i == I_NBRIGHT) {  // Vorschau
                    plat::setBacklight((uint8_t)b);
                    previewUntil = core::now + 1500;
                }
                break;
            }
            case I_NEWS: perso::setNewsTab((perso::newsTab + 1) % 6); break;
            case I_APPS:
                loadEnabled();
                appSc.reset();
                view = 2;
                break;
        }
    }

    uint32_t previewUntil = 0;
    void tick() override {
        if (previewUntil && core::now > previewUntil) {
            previewUntil = 0;
            plat::setBacklight((uint8_t)perso::brightness());
        }
    }

    void touchName(const TouchEv& e) {
        if (ui::backHit(e)) { view = 0; core::invalidate(); return; }
        if (e.y < kb.y) return;
        std::string out;
        int k = kb.onTouch(e, out);
        if (k == ui::Keyboard::K_NONE) return;
        apps::beep(2200, 12);
        if (k == ui::Keyboard::K_TEXT) { if (buf.size() < 24) buf += out; }
        else if (k == ui::Keyboard::K_BACKSPACE) ui::utf8PopBack(buf);
        else if (k == ui::Keyboard::K_ENTER || k == ui::Keyboard::K_HIDE) {
            perso::setName(buf);
            if (!buf.empty() && !perso::greet) perso::setGreet(true);
            view = 0;
            core::toast(buf.empty() ? "Name entfernt" : "Gespeichert", 1500);
        }
        core::invalidate();
    }

    void touchApps(const TouchEv& e) {
        if (ui::backHit(e)) { view = 0; core::invalidate(); return; }
        if (appSc.handle(e)) { core::invalidate(); return; }
        if (e.type != TouchEv::TAP) return;
        int i = (e.y - 44 + (int)appSc.offset) / 40;
        if (e.y < 44 || i < 0 || i >= apps::tileCount()) return;
        std::string k = apps::tileKey(i);
        if (k == "settings") { core::toast("Einstellungen bleiben immer sichtbar", 1800); return; }
        auto it = std::find(enabled.begin(), enabled.end(), k);
        if (it != enabled.end()) enabled.erase(it);
        else enabled.push_back(k);
        saveEnabled();
        apps::beep(2000, 10);
        core::invalidate();
    }
};
Perso inst;
}  // namespace

App* apps::perso() { return &inst; }
