// Schwache Platzhalter: werden durch echte Implementierungen ersetzt (nur Simulator)
#include "../src/apps.h"
namespace {
class Stub : public App { public: const char* n; Stub(const char* n):n(n){} const char* name() override {return n;}
  void draw(Gfx& g) override { ui::header(g, n); ui::emptyState(g, n, "kommt noch"); }
  void onTouch(const TouchEv& e) override { if (ui::backHit(e)) core::home(); } };
}
#define STUB(fn) __attribute__((weak)) App* apps::fn() { static Stub s(#fn); return &s; }
STUB(news) STUB(weather) STUB(fuel) STUB(war) STUB(notes) STUB(clock) STUB(calc) STUB(photos)
STUB(snake) STUB(maze) STUB(blocks) STUB(fly) STUB(ttt) STUB(quiz) STUB(settings) STUB(calibration)
__attribute__((weak)) void apps::init() {}
__attribute__((weak)) void apps::globalTick() {}
__attribute__((weak)) bool apps::alarmActive() { return false; }
__attribute__((weak)) void apps::drawAlarmOverlay(Gfx&) {}
__attribute__((weak)) bool apps::alarmOverlayTouch(const TouchEv&) { return false; }
__attribute__((weak)) bool apps::weatherSummary(int& t, int& c, bool& d) { t = 4; c = 3; d = true; return true; }
