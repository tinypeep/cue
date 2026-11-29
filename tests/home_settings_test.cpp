// The home's "configurações": a line under "open a file" (the same column, never over the eyes,
// the list or the window's edge), and the player's own Settings panel beside that column (1.4.2;
// rising from the line in a window without room beside it), whole inside the window, never
// covering the line; the list dimmed under it while it is open; back and Esc close it (there is
// no "..." under it on the home). Every language, the four interface sizes, small and large windows.
#define private public
#include "../src/ui/home.h"
#include "../src/ui/play.h"
#undef private
#include "../src/core/i18n.h"
#include <cassert>
#include <cstdio>

static bool overlap(const Rect& a, const Rect& b) { return a.x < b.r() && b.x < a.r() && a.y < b.b() && b.y < a.b(); }

int main() {
  int n = 0, covered = 0, beside = 0;
  for (int lang = 0; lang < i18n::kLangCount; ++lang) {
    i18n::set_language((i18n::Lang)lang);
    for (double s : {1.5, 2.0, 3.0, 4.0}) for (auto [aw, ah] : {std::pair{480, 300}, {640, 360}, {960, 540}, {760, 294}, {480, 240}}) {
      const int W = (int)(aw * s), H = (int)(ah * s);
      HomeView hv; hv.set_size(W, H, s);
      hv.set_rows({{"Twin Peaks", "faltam 12 min", 0.62, "S01E04", false, HomeKind::Episode, "C:\\v\\tp.mkv"},
                   {"Cena", "", -1, "", false, HomeKind::Video, "C:\\v\\c.mkv"}});
      double t = 10; for (int i = 0; i < 20; ++i) { t += 1 / 60.0; hv.tick(t, 1 / 60.0); }
      const Rect r = hv.settings_rect();
      assert(r.w > 0 && r.x >= 0 && r.r() <= W && r.b() <= H);
      assert(r.y >= hv.r_open_.b() && r.x == hv.r_open_.x);   // under "open a file", the same column
      assert(!overlap(r, hv.face.bounds()) && !overlap(r, hv.r_list_));
      // the click and the keyboard reach it
      HomeAction a = hv.mouse_down(r.cx(), r.cy(), t);
      assert(a.a == HomeAct::Settings);
      // the panel over it
      PlayView p; p.in.dur = 0; double u = 1; p.resize(W, H, s); p.reset(u);
      p.open_settings_over_home(hv.settings_anchor(), u, hv.settings_beside(), hv.settings_column());
      for (int i = 0; i < 90; ++i) { u += 1 / 60.0; p.tick(u, 1 / 60.0); }
      const Layer& L = p.layers[PlayView::L_PANEL];
      assert(p.over_home() && L.visible);
      assert(L.x >= 0 && L.y >= 0 && L.x + L.c.w <= W && L.y + L.c.h <= H);
      const Rect pr{L.x, L.y, L.c.w, L.c.h};
      if (pr.b() <= r.y || pr.y >= r.b() || pr.x >= std::max(r.r(), hv.r_open_.r())) {} else { std::printf("covers the line: lang %d s %.1f %dx%d (panel %d..%d, line %d..%d)\n", lang, s, aw, ah, pr.y, pr.b(), r.y, r.b()); assert(false); }
      // beside the column, its middle on the column's: the eyes and the two lines in view
      {
        const Rect col = hv.settings_column();
        if (pr.x >= col.r()) { assert(!overlap(pr, hv.face.bounds())); ++beside; }
      }
      // (1.4.2, Biel 26/11) the list stays in its place under Settings, dimmed: its pixels there,
      // fainter; closed, it comes back whole
      {
        const Rect lr = hv.list_area(), op = p.over_home_rect();
        assert(op.w == pr.w && op.h == pr.h);
        auto light = [&](Canvas& c) {
          long sum = 0;
          for (int y = std::max(0, lr.y); y < std::min(H, lr.b()); ++y)
            for (int x = std::max(0, lr.x); x < std::min(W, lr.r()); ++x) { const uint32_t v = c.px[(size_t)y * W + x]; sum += ((v >> 16) & 255) + ((v >> 8) & 255) + (v & 255); }
          return sum;
        };
        Canvas c;
        hv.render(c, t);
        const long whole = light(c);
        hv.cover_list(true);
        for (int i = 0; i < 30; ++i) { t += 1 / 60.0; hv.tick(t, 1 / 60.0); }
        hv.render(c, t);
        const long dim = light(c);
        const long bgl = [&] { const uint32_t v = c.px[0]; return (long)(((v >> 16) & 255) + ((v >> 8) & 255) + (v & 255)); }() * std::max(0, std::min(H, lr.b()) - std::max(0, lr.y)) * std::max(0, std::min(W, lr.r()) - std::max(0, lr.x));
        if (!(dim > bgl && dim < whole)) { std::printf("list under the panel: lang %d s %.1f %dx%d whole %ld dim %ld bg %ld\n", lang, s, aw, ah, whole, dim, bgl); assert(false); }
        hv.cover_list(false);
        for (int i = 0; i < 40; ++i) { t += 1 / 60.0; hv.tick(t, 1 / 60.0); }
        hv.render(c, t);
        assert(light(c) == whole);
        covered += overlap(op, lr);
      }
      p.key("esc", false, false, u);
      assert(!p.over_home());
      p.open_settings_over_home(r, u); for (int i = 0; i < 30; ++i) { u += 1 / 60.0; p.tick(u, 1 / 60.0); }
      p.key("esc", false, false, u);  // (the same from a second opening)
      assert(!p.over_home() && p.take_actions().size() < 100);
      ++n;
    }
  }
  assert(covered > 0 && beside > 0);
  std::printf("home_settings_test: ok (%d, beside the column in %d, over the dimmed list in %d)\n", n, beside, covered);
}
