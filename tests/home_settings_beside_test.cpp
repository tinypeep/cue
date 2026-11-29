// "guardar recentes" off (25/11, Biel): "configurações" sits in the list's column, level with the
// eyes, and the Settings panel opens beside it, to its right, its middle on the line's; the line
// stays drawn and lit. A window without that room has the panel rise from the line as before.
// The two lines are never painted over by the list stepping out under the panel (found by Biel:
// the panel opened and "configurações" and "abra um arquivo" were gone). Every language, the
// interface sizes, small, square and large windows; the panel whole inside the window.
#define private public
#include "../src/ui/home.h"
#include "../src/ui/play.h"
#undef private
#include "../src/core/i18n.h"
#include <cassert>
#include <cstdio>

static bool overlap(const Rect& a, const Rect& b) { return a.w > 0 && b.w > 0 && a.x < b.r() && b.x < a.r() && a.y < b.b() && b.y < a.b(); }

int main() {
  int n = 0, beside = 0;
  for (int lang = 0; lang < i18n::kLangCount; ++lang) {
    i18n::set_language((i18n::Lang)lang);
    for (double s : {1.5, 2.0, 2.5, 3.0, 4.0})
      for (auto [aw, ah] : {std::pair{480, 300}, {560, 315}, {640, 360}, {960, 540}, {1280, 720}, {760, 294}, {480, 240}, {420, 420}}) {
        const int W = (int)(aw * s), H = (int)(ah * s);
        HomeView hv; hv.show_recents = false; hv.set_size(W, H, s); hv.set_rows({}); hv.set_size(W, H, s);
        double t = 10; for (int i = 0; i < 20; ++i) { t += 1 / 60.0; hv.tick(t, 1 / 60.0); }
        assert(hv.settings_beside());
        const Rect line = hv.r_settings_, open = hv.r_open_;
        // the list's reach (what steps out under the panel) is the title alone now
        assert(!overlap(hv.list_area(), line) && !overlap(hv.list_area(), open));
        PlayView p; p.in.dur = 0; double u = 1; p.resize(W, H, s); p.reset(u);
        p.open_settings_over_home(hv.settings_anchor(), u, hv.settings_beside());
        hv.settings_lit = true;
        for (int i = 0; i < 90; ++i) { u += 1 / 60.0; p.tick(u, 1 / 60.0); }
        const Layer& L = p.layers[PlayView::L_PANEL];
        assert(p.over_home() && L.visible);
        const Rect pr{L.x, L.y, L.c.w, L.c.h};
        assert(pr.x >= 0 && pr.y >= 0 && pr.r() <= W && pr.b() <= H);
        // never over the two lines nor the eyes (a window too small for it anywhere: beside, above
        // or below them, it holds to the window's right edge, as the short windows always did)
        const Rect both = hv.settings_anchor();
        const int m = (int)std::lround(8 * s), gap = (int)std::lround(4 * s);
        const bool room = both.r() + (int)std::lround(12 * s) + pr.w <= W - m || both.y - gap - pr.h >= m || both.b() + gap + pr.h <= H - m;
        if (!room) { ++n; continue; }  // (whole inside the window, checked above: nothing else to ask of it)
        if (overlap(pr, line) || overlap(pr, open) || overlap(pr, hv.face.bounds())) {
          std::fprintf(stderr, "covers: lang %d s %.1f %dx%d panel %d,%d %dx%d line %d,%d\n", lang, s, aw, ah, pr.x, pr.y, pr.w, pr.h, line.x, line.y);
          assert(false);
        }
        if (pr.x >= std::max(line.r(), open.r())) {
          ++beside;
          // beside: its middle on the line's (unless the window's edge holds it)
          const int mid = both.y + both.h / 2, pm = pr.y + pr.h / 2;
          assert(std::abs(mid - pm) <= 2 || pr.y <= 8 * s + 1 || pr.y <= p.chrome_room() || pr.b() >= H - 8 * s - 1);
        }
        // the list steps out under the panel: the lines stay drawn, "configurações" lit
        hv.cover_list(overlap(pr, hv.list_area()));
        for (int i = 0; i < 40; ++i) { t += 1 / 60.0; hv.tick(t, 1 / 60.0); }
        Canvas c; hv.render(c, t);
        const uint32_t bg = c.px[0];
        auto drawn = [&](const Rect& r) {
          for (int y = std::max(0, r.y); y < std::min(H, r.b()); ++y)
            for (int x = std::max(0, r.x); x < std::min(W, r.r()); ++x) if (c.px[(size_t)y * W + x] != bg) return true;
          return false;
        };
        assert(drawn(line) && drawn(open));
        ++n;
      }
  }
  i18n::set_language(i18n::Lang::PtBR);
  // (the default window, 560 x 315 at each size: beside it is)
  {
    for (double s : {1.0, 1.5, 2.0}) {
      const int W = (int)(560 * s), H = (int)(315 * s);
      HomeView hv; hv.show_recents = false; hv.set_size(W, H, s); hv.set_rows({}); hv.set_size(W, H, s);
      PlayView p; p.in.dur = 0; double u = 1; p.resize(W, H, s); p.reset(u);
      p.open_settings_over_home(hv.settings_anchor(), u, true);
      for (int i = 0; i < 90; ++i) { u += 1 / 60.0; p.tick(u, 1 / 60.0); }
      const Layer& L = p.layers[PlayView::L_PANEL];
      std::printf("  default window at %.1f: panel at x %d (lines end at %d) %s\n", s, L.x, std::max(hv.r_settings_.r(), hv.r_open_.r()),
                  L.x >= std::max(hv.r_settings_.r(), hv.r_open_.r()) ? "beside" : "rising");
    }
  }
  std::printf("home_settings_beside_test: %d layouts ok, %d beside\n", n, beside);
  return 0;
}
