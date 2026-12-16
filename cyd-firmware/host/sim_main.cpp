// Simulator: fuehrt ein Skript aus und speichert Screenshots (PPM).
//   frames N | tap X Y | hold X Y MS | drag X0 Y0 X1 Y1 [STEPS] | shot NAME | wifi 0/1
#include "../src/store.h"
#include "../src/perso.h"
#include "../src/core.h"
#include "../src/gfx.h"
#include "../src/plat.h"
#include "../src/apps.h"
#include <stdio.h>
#include <string.h>
#include <string>

extern uint16_t g_fb[320 * 240];
extern bool g_touchDown;
extern int g_touchX, g_touchY;
extern bool g_wifi;

static void shot(const char* name) {
    std::string fn = std::string("host/out/") + name + ".ppm";
    FILE* f = fopen(fn.c_str(), "wb");
    if (!f) { perror(fn.c_str()); return; }
    fprintf(f, "P6\n%d %d\n255\n", SCR_W, SCR_H);
    for (int i = 0; i < SCR_W * SCR_H; i++) {
        uint16_t c = g_fb[i];
        unsigned char px[3] = {(unsigned char)(((c >> 11) & 31) * 255 / 31), (unsigned char)(((c >> 5) & 63) * 255 / 63),
                               (unsigned char)((c & 31) * 255 / 31)};
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    FILE* in = argc > 1 ? fopen(argv[1], "r") : stdin;
    if (!in) { perror("script"); return 1; }
    plat::begin();
    core::setup();
    char line[256];
    while (fgets(line, sizeof line, in)) {
        char cmd[32] = {0};
        int a = 0, b = 0, c = 0, d = 0, e = 0;
        char s[128] = {0};
        if (sscanf(line, "%31s", cmd) != 1 || cmd[0] == '#') continue;
        if (!strcmp(cmd, "frames")) {
            sscanf(line, "%*s %d", &a);
            for (int i = 0; i < a; i++) core::frame();
        } else if (!strcmp(cmd, "tap")) {
            sscanf(line, "%*s %d %d", &a, &b);
            g_touchX = a; g_touchY = b; g_touchDown = true;
            core::frame(); core::frame();
            g_touchDown = false;
            for (int i = 0; i < 3; i++) core::frame();
        } else if (!strcmp(cmd, "hold")) {
            sscanf(line, "%*s %d %d %d", &a, &b, &c);
            g_touchX = a; g_touchY = b; g_touchDown = true;
            for (int i = 0; i < c / 41 + 1; i++) core::frame();
            g_touchDown = false;
            for (int i = 0; i < 3; i++) core::frame();
        } else if (!strcmp(cmd, "drag")) {
            e = 8;
            sscanf(line, "%*s %d %d %d %d %d", &a, &b, &c, &d, &e);
            g_touchDown = true;
            for (int i = 0; i <= e; i++) {
                g_touchX = a + (c - a) * i / e; g_touchY = b + (d - b) * i / e;
                core::frame();
            }
            g_touchDown = false;
            for (int i = 0; i < 3; i++) core::frame();
        } else if (!strcmp(cmd, "rot")) {
            sscanf(line, "%*s %d", &a);
            core::setRotationPref(a);
            core::frame();
        } else if (!strcmp(cmd, "shot")) {
            sscanf(line, "%*s %127s", s);
            shot(s);
        } else if (!strcmp(cmd, "pref")) {
            char k[64] = {0}, v[128] = {0};
            sscanf(line, "%*s %63s %127s", k, v);
            plat::putStr(k, v);
        } else if (!strcmp(cmd, "go")) {
            sscanf(line, "%*s %127s", s);
            struct { const char* n; App* (*f)(); } L[] = {
                {"snake", apps::snake}, {"maze", apps::maze}, {"blocks", apps::blocks}, {"fly", apps::fly},
                {"ttt", apps::ttt}, {"quiz", apps::quiz}, {"2048", apps::game2048}, {"sudoku", apps::sudoku},
                {"dice", apps::dice}, {"bahn", apps::bahn}, {"sport", apps::sport}, {"warn", apps::warn}, {"cal", apps::calendar}, {"browser", apps::browser}, {"perso", apps::perso}, {"photos", apps::photos}, {"wallview", apps::wallview}, {"news", apps::news}, {"home", apps::home}, {"settings", apps::settings}};
            for (auto& x : L) if (!strcmp(x.n, s)) core::go(x.f());
            for (int i = 0; i < 3; i++) core::frame();
        } else if (!strcmp(cmd, "photo")) {  // photo <platz> <datei>
            char f[200] = {0};
            sscanf(line, "%*s %d %199s", &a, f);
            FILE* fp = fopen(f, "rb");
            if (fp && store::beginPhoto(a)) {
                uint8_t chunk[1460];
                size_t n;
                while ((n = fread(chunk, 1, sizeof chunk, fp)) > 0) store::write(chunk, n);
                printf("[photo] %d -> %s\n", a, store::end() ? "ok" : "FEHLER");
            }
            if (fp) fclose(fp);
        } else if (!strcmp(cmd, "reload")) {
            perso::load();
            apps::homeReload();
        } else if (!strcmp(cmd, "wifi")) {
            sscanf(line, "%*s %d", &a);
            g_wifi = a != 0;
        }
    }
    return 0;
}
