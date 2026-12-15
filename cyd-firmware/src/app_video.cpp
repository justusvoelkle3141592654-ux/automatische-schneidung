// Videos: streamt MJPEG-Dateien (aneinandergehaengte JPEGs, 256x144, 12 B/s)
// von der GitHub-Pages-Seite und spielt sie Bild fuer Bild ab.
// Der Hintergrund-Task laedt und zerlegt den Datenstrom in Einzelbilder
// (zwei Puffer im Wechsel), der Haupt-Task dekodiert im Takt des Videos und
// schreibt die Pixel direkt aufs Display (kein grosser Bildspeicher noetig).
// Die Streifen mit dem Video zeichnet die normale Darstellung dann nicht neu.
#include "apps.h"
#include "jpeg.h"
#include "plat.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace {
const char* BASE = "https://justusvoelkle3141592654-ux.github.io/automatische-schneidung/videos/";
const int VW = 256, VH = 144;      // Videogroesse
const int PW = 96, PH = 54;        // Vorschaubild
const size_t SLOT = 16 * 1024;     // max. Groesse eines JPEG-Einzelbilds
const int ITEM_H = 66, LIST_TOP = 40;

struct Video {
    std::string title, file, info;
    int fps = 12, frames = 0;
    uint16_t* poster = nullptr;
};

// ── Datenstrom (gemeinsam mit dem Hintergrund-Task)
uint8_t* slot[2] = {nullptr, nullptr};
size_t slotLen[2];
volatile bool slotReady[2];
volatile bool sRunning = false, sStop = false;

void streamJob(std::string url, int skip) {
    int wi = 0;
    size_t pos = 0;
    bool inFrame = false, overflow = false;
    uint8_t prev = 0;
    int seen = 0;
    bool abortHost = false;
    plat::httpGet(url, [&](plat::Reader& r, int) {
        char buf[512];
        while (!sStop && !abortHost) {
            size_t n = r.readBytes(buf, sizeof buf);
            if (n == 0) break;
            for (size_t i = 0; i < n && !abortHost; i++) {
                uint8_t b = (uint8_t)buf[i];
                if (!inFrame) {
                    if (prev == 0xFF && b == 0xD8) {
                        inFrame = true;
                        overflow = false;
                        if (seen >= skip) {
                            // warten, bis der Puffer frei ist (Abspieltempo bestimmt der Haupt-Task)
                            while (slotReady[wi] && !sStop) {
#ifdef HOST_SIM
                                abortHost = true;  // Simulator: kein echter Parallelbetrieb
                                break;
#else
                                plat::sleepMs(4);
#endif
                            }
                            if (abortHost || sStop) break;
                            slot[wi][0] = 0xFF;
                            slot[wi][1] = 0xD8;
                            pos = 2;
                        }
                    }
                } else if (seen < skip) {
                    if (prev == 0xFF && b == 0xD9) { inFrame = false; seen++; }
                } else {
                    if (pos < SLOT) slot[wi][pos++] = b;
                    else overflow = true;
                    if (prev == 0xFF && b == 0xD9) {
                        inFrame = false;
                        seen++;
                        if (!overflow) {
                            slotLen[wi] = pos;
                            plat::lock();
                            slotReady[wi] = true;
                            plat::unlock();
                            wi ^= 1;
                        }
                    }
                }
                prev = b;
            }
        }
    });
    sRunning = false;
}

class Videos : public App {
    std::vector<Video> list;
    volatile int state = 0;  // 0 leer, 1 laedt, 2 ok, 3 Fehler
    std::vector<Video> incoming;
    ui::Scroller sc;

    // Abspielen
    int view = 0;  // 0 Liste, 1 Player
    int sel = -1;
    bool have = false;        // Videobild steht gerade auf dem Display
    bool playing = false, full = false, finished = false;
    int frameNo = 0, readIdx = 0, retries = 0;
    int pendingSkip = -1;     // >=0: Datenstrom ab diesem Bild neu starten
    uint32_t nextAt = 0;
    uint32_t bgFrame = 0;     // in diesem Bild wird der Hintergrund komplett gezeichnet
    uint8_t* last = nullptr;  // Kopie des letzten Einzelbilds (zum Neuzeichnen)
    size_t lastLen = 0;
    bool needRepaint = false;
    bool netError = false;

    // Videobereich auf dem Display
    int vx() const { return full ? 0 : (SCR_W - VW) / 2; }
    int vy() const { return full ? 30 : 63; }
    int vw() const { return full ? 320 : VW; }
    int vh() const { return full ? 180 : VH; }
    // Streifen, die das Video selbst beschreibt (normal: 60..209, Vollbild: 30..209)
    bool videoBand(int y) const { return y >= (full ? 30 : 60) && y < 210; }

    void loadList() {
        state = 1;
        plat::runInBackground([this]() {
            std::vector<Video> v;
            std::vector<std::string> posterNames;
            int code = plat::httpGet(std::string(BASE) + "list.json", [&](plat::Reader& r, int) {
                DynamicJsonDocument doc(6144);
                if (deserializeJson(doc, r)) return;
                for (JsonObject o : doc["videos"].as<JsonArray>()) {
                    Video x;
                    x.title = o["titel"] | "";
                    x.file = o["datei"] | "";
                    x.info = o["info"] | "";
                    x.fps = o["fps"] | 12;
                    x.frames = o["frames"] | 0;
                    if (x.fps < 1 || x.fps > 30) x.fps = 12;
                    std::string img = o["bild"] | "";
                    if (!x.file.empty()) {
                        v.push_back(x);
                        posterNames.push_back(img);
                    }
                }
            });
            for (size_t i = 0; i < v.size() && i < posterNames.size(); i++) {
                if (posterNames[i].empty()) continue;
                uint8_t* data = nullptr;
                size_t len = 0;
                if (plat::httpGetBuffer(std::string(BASE) + posterNames[i], &data, &len, 20000) == 200 && data)
                    v[i].poster = jpegDecodeCover(data, len, PW, PH);
                free(data);
            }
            plat::lock();
            incoming.swap(v);
            state = (code == 200 && !incoming.empty()) ? 2 : 3;
            plat::unlock();
            core::invalidate();
        });
    }
    void startStream(int skip) {
        sStop = false;
        slotReady[0] = slotReady[1] = false;
        readIdx = 0;
        sRunning = true;
        std::string url = std::string(BASE) + list[sel].file;
        plat::runInBackground([url, skip]() { streamJob(url, skip); });
    }
    void requestStream(int skip) {
        if (sRunning) sStop = true;
        pendingSkip = skip;
    }
    // Layout hat sich geaendert: ein Bild lang alles normal zeichnen, dann Video drauf
    void relayout() {
        have = false;
        bgFrame = core::frameCount;
        needRepaint = lastLen > 0;
        core::invalidate();
    }
    void showFrame(const uint8_t* d, size_t n) {
        if (jpegDecodeToScreen(d, n, vx(), vy(), vw(), vh())) have = true;
    }

    void openVideo(int i) {
        if (!slot[0]) slot[0] = (uint8_t*)malloc(SLOT);
        if (!slot[1]) slot[1] = (uint8_t*)malloc(SLOT);
        if (!slot[0] || !slot[1]) {
            char b[64];
            snprintf(b, sizeof b, "Zu wenig Speicher (frei %u KB)", (unsigned)(plat::freeHeap() / 1024));
            core::toast(b, 4000);
            return;
        }
        if (!last) last = (uint8_t*)malloc(SLOT);  // optional
        lastLen = 0;
        sel = i;
        view = 1;
        netError = false;
        playing = true;
        finished = false;
        full = false;
        frameNo = 0;
        retries = 0;
        nextAt = core::now;
        relayout();
        requestStream(0);
    }
    void closePlayer() {
        if (sRunning) sStop = true;
        pendingSkip = -1;
        view = 0;
        full = false;
        playing = false;
        have = false;
        free(last);
        last = nullptr;
        lastLen = 0;
        core::invalidate();
    }
    int total() const { return sel >= 0 ? list[sel].frames : 0; }
    int fps() const { return sel >= 0 ? list[sel].fps : 12; }
    static void fmtTime(char* b, size_t n, int sec) { snprintf(b, n, "%d:%02d", sec / 60, sec % 60); }

public:
    const char* name() override { return "Videos"; }
    void enter() override {
        view = 0;
        sc.reset();
        if (state != 2 && plat::wifiState() == plat::NET_CONNECTED && !plat::backgroundBusy()) loadList();
    }
    void leave() override { closePlayer(); }
    bool animated() override {
        return state == 1 || view == 1 || sc.dragging || sc.tick() || pendingSkip >= 0;
    }
    bool keepBand(int y) override {
        return view == 1 && have && core::frameCount > bgFrame && videoBand(y);
    }

    void tick() override {
        if (state == 2 && !incoming.empty()) {
            plat::lock();
            for (auto& v : list) free(v.poster);
            list.swap(incoming);
            incoming.clear();
            plat::unlock();
            sc.contentH = (int)list.size() * ITEM_H + 8;
            sc.viewH = SCR_H - LIST_TOP;
            core::invalidate();
        }
        if (view != 1) return;
        if (pendingSkip >= 0 && !sRunning && !plat::backgroundBusy()) {
            int s = pendingSkip;
            pendingSkip = -1;
            startStream(s);
        }
        if (core::frameCount <= bgFrame) return;  // erst Hintergrund zeichnen lassen
        if (needRepaint) {
            needRepaint = false;
            if (last && lastLen) showFrame(last, lastLen);
        }
        if (!playing) return;
        if (core::now + 1 < nextAt) return;
        int ri = readIdx;
        if (slotReady[ri]) {
            showFrame(slot[ri], slotLen[ri]);
            if (last) { memcpy(last, slot[ri], slotLen[ri]); lastLen = slotLen[ri]; }
            plat::lock();
            slotReady[ri] = false;
            plat::unlock();
            readIdx ^= 1;
            frameNo++;
            retries = 0;
            uint32_t step = 1000 / fps();
            nextAt += step;
            if ((int32_t)(core::now - nextAt) > 250) nextAt = core::now + step;  // nicht hinterherhetzen
        } else if (!sRunning && pendingSkip < 0) {
            // Datenstrom zu Ende
            if (total() == 0 || frameNo >= total() - 2) {
                playing = false;
                finished = true;
                if (full) { full = false; relayout(); }
            } else if (retries < 3) {
                retries++;
                requestStream(frameNo);  // Verbindung abgerissen: an gleicher Stelle weiter
            } else {
                playing = false;
                netError = true;
                core::invalidate();
            }
        } else {
            nextAt = core::now;  // Puffer leer: warten
        }
    }

    void drawList(Gfx& g) {
        ui::header(g, "Videos");
        if (plat::wifiState() != plat::NET_CONNECTED && state != 2) {
            ui::emptyState(g, "Kein WLAN", "Videos werden aus dem Internet gestreamt. WLAN unter Einstellungen einrichten.");
            return;
        }
        if (state == 1 || (state == 0 && list.empty())) {
            ui::spinner(g, SCR_W / 2, 120, 14, col::ACCENT);
            g.text(SCR_W / 2, 146, "Lade Videoliste ...", F_BODY, col::MUTE, AL_CENTER);
            return;
        }
        if (state == 3 && list.empty()) {
            ui::emptyState(g, "Keine Videos gefunden", "Bitte später noch einmal versuchen.");
            return;
        }
        g.setClip(0, LIST_TOP, SCR_W, SCR_H - LIST_TOP);
        int y0 = LIST_TOP + 4 - (int)sc.offset;
        for (size_t i = 0; i < list.size(); i++) {
            int y = y0 + (int)i * ITEM_H;
            if (!g.visible(0, y, SCR_W, ITEM_H)) continue;
            Video& v = list[i];
            ui::card(g, 8, y, SCR_W - 16, ITEM_H - 6);
            int px = 14, py = y + 3;
            if (v.poster) g.blit(px, py, PW, PH, v.poster);
            else g.fillRoundRect(px, py, PW, PH, 6, col::CARD2);
            // Play-Symbol auf dem Vorschaubild
            g.fillCircle(px + PW / 2.f, py + PH / 2.f, 11, rgb(20, 24, 36));
            ui::icon(g, ui::IC_PLAY, px + PW / 2.f + 1, py + PH / 2.f, 12, col::WHITE);
            g.textFit(px + PW + 10, y + 12, v.title.c_str(), SCR_W - px - PW - 34, F_BODYB, col::TEXT);
            g.text(px + PW + 10, y + 32, v.info.c_str(), F_SMALL, col::MUTE);
        }
        g.resetClip();
        ui::scrollbar(g, SCR_W - 4, LIST_TOP, SCR_H - LIST_TOP, sc.contentH, (int)sc.offset);
    }

    void drawPlayer(Gfx& g) {
        Video& v = list[sel];
        // Videostreifen werden gerade normal gezeichnet -> danach Video neu aufs Display
        if (have && videoBand(g.bandY)) needRepaint = true, have = false, bgFrame = core::frameCount;
        bool loading = playing && (frameNo == 0 || pendingSkip >= 0 || (sRunning && !slotReady[readIdx] && core::now > nextAt + 600));
        if (full) {
            g.fill(col::BLACK);
            if (total() > 0) {
                int w = SCR_W * std::min(frameNo, total()) / total();
                g.fillRect(0, SCR_H - 3, w, 3, col::ACCENT);
            }
        } else {
            ui::header(g, v.title.c_str());
            g.text(SCR_W / 2, 41, v.info.c_str(), F_SMALL, col::MUTE, AL_CENTER);
            g.fillRect(vx(), vy(), VW, VH, col::BLACK);
            // Steuerleiste
            int cy = 225;
            g.fillCircle(26, cy, 13, col::ACCENT);
            if (finished) ui::icon(g, ui::IC_REFRESH, 26, cy, 12, col::WHITE);
            else ui::icon(g, playing ? ui::IC_PAUSE : ui::IC_PLAY, 26.f + (playing ? 0 : 1), cy, 12, col::WHITE);
            int bx = 50, bw = 170;
            if (netError) {
                g.text(bx, cy - 7, "Verbindung weg – Play tippen", F_SMALL, col::BAD);
            } else {
                float f = total() > 0 ? std::min(1.f, (float)frameNo / total()) : 0;
                g.fillRoundRect(bx, cy - 2, bw, 4, 2, col::CARD2);
                g.fillRoundRect(bx, cy - 2, std::max(4, (int)(bw * f)), 4, 2, col::ACCENT);
                g.fillCircle(bx + bw * f, cy, 5, col::WHITE);
                char a[12], b[12], t[28];
                fmtTime(a, sizeof a, frameNo / fps());
                fmtTime(b, sizeof b, total() / fps());
                snprintf(t, sizeof t, "%s / %s", a, b);
                g.text(bx + bw + 8, cy - 7, t, F_SMALL, col::MUTE);
            }
            g.fillRoundRect(SCR_W - 30, cy - 9, 22, 18, 4, col::CARD2);
            g.rect(SCR_W - 25, cy - 5, 12, 10, col::TEXT);
        }
        if (loading) {
            float cy = vy() + vh() / 2.f;
            g.fillCircle(SCR_W / 2.f, cy, 20, rgb(20, 24, 36));
            ui::spinner(g, SCR_W / 2, (int)cy, 12, col::WHITE);
        }
    }

    void draw(Gfx& g) override {
        if (view == 1 && sel >= 0 && sel < (int)list.size()) drawPlayer(g);
        else { g.fill(col::BG); drawList(g); }
    }

    void onTouch(const TouchEv& e) override {
        if (view == 1) {
            if (e.type != TouchEv::TAP) return;
            if (full) { full = false; relayout(); return; }
            if (ui::backHit(e)) { closePlayer(); return; }
            if (hit(e, vx(), vy(), VW, VH) || e.x > SCR_W - 40 && e.y > 205) {
                if (frameNo > 0) { full = true; relayout(); }
            } else if (e.y > 205 && e.x < 44) {
                if (finished) {
                    finished = false;
                    playing = true;
                    frameNo = 0;
                    nextAt = core::now;
                    requestStream(0);
                } else if (netError) {
                    netError = false;
                    playing = true;
                    retries = 0;
                    nextAt = core::now;
                    requestStream(frameNo);
                } else {
                    playing = !playing;
                    nextAt = core::now;
                }
            } else if (e.y > 205 && e.x >= 44 && e.x < 226 && total() > 0) {  // spulen
                float f = (e.x - 50) / 170.f;
                f = f < 0 ? 0 : (f > 1 ? 1 : f);
                frameNo = (int)(f * total());
                finished = false;
                playing = true;
                nextAt = core::now;
                requestStream(frameNo);
            }
            core::invalidate();
            return;
        }
        if (ui::backHit(e)) { core::home(); return; }
        if (sc.handle(e)) { core::invalidate(); return; }
        if (e.type == TouchEv::TAP && e.y >= LIST_TOP && state == 2) {
            int i = (e.y - LIST_TOP - 4 + (int)sc.offset) / ITEM_H;
            if (i >= 0 && i < (int)list.size()) openVideo(i);
            core::invalidate();
        } else if (e.type == TouchEv::TAP && state != 1 && plat::wifiState() == plat::NET_CONNECTED &&
                   !plat::backgroundBusy()) {
            loadList();
        }
    }
};
Videos videosInst;
}  // namespace

App* apps::videos() { return &videosInst; }
