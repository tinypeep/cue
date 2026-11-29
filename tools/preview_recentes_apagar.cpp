// The ··· menu's "mostrar na tela inicial" and "apagar histórico" (1.4.2, 25/11), with the home's
// own code: a GIF at 30 frames a second (the pointer opens the ···, turns the switch off and on,
// erases and undoes), as App does with each action.
//   g++ -std=c++20 -O1 -o preview_recentes_apagar tools/preview_recentes_apagar.cpp <src/ui, src/core and libfvad objects>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "../src/core/i18n.h"
#include "../src/ui/gfx.h"
#define private public
#include "../src/ui/home.h"
#undef private

static std::vector<unsigned char> rgba(const Canvas& c) {
  std::vector<unsigned char> buf((size_t)c.w * c.h * 4);
  for (size_t i = 0; i < c.px.size(); ++i) { uint32_t v = c.px[i]; unsigned a = v >> 24;
    auto un = [&](unsigned x) { return a ? std::min(255u, (x * 255 + a / 2) / a) : 0u; };
    buf[i*4] = (unsigned char)un((v >> 16) & 255); buf[i*4+1] = (unsigned char)un((v >> 8) & 255); buf[i*4+2] = (unsigned char)un(v & 255); buf[i*4+3] = 255; }
  return buf;
}
// the pointer: a plain arrow, white with a dark edge, at the art's 1 px = s
static void cursor(std::vector<unsigned char>& b, int W, int H, int x, int y, int s) {
  static const char* a[] = {"#", "##", "#.#", "#..#", "#...#", "#....#", "#.....#", "#......#", "#....###", "#.#..#", "##.#..#", "#..#..#", "....##"};
  for (int r = 0; r < 13; ++r)
    for (int col = 0; a[r][col]; ++col) {
      char ch = a[r][col]; if (ch == ' ') continue;
      bool inside = ch == '.'; if (!inside && ch != '#') continue;
      if (r == 12 && col < 4) continue;
      unsigned char v = inside ? 255 : 10;
      for (int dy = 0; dy < s; ++dy) for (int dx = 0; dx < s; ++dx) {
        int X = x + col * s + dx, Y = y + r * s + dy; if (X < 0 || Y < 0 || X >= W || Y >= H) continue;
        size_t i = ((size_t)Y * W + X) * 4; b[i] = b[i+1] = b[i+2] = v; }
    }
}

int main(int argc, char** argv) {
  i18n::set_language(i18n::Lang::PtBR);
  const std::string out = argc > 1 ? argv[1] : "out";
  const double s = 2;
  const int W = 560 * 2, H = 330 * 2;
  std::vector<HomeRow> recents = {
      {"You Can See Everything", "faltam 2 h 45 min", 0.06, "ontem", false, HomeKind::Video, "C:\\v\\ycse.mkv"},
      {"RuPaul's Drag Race", "faltam 41 min", 0.3, "S18E15 · ontem", false, HomeKind::Episode, "C:\\v\\rp.mkv"},
      {"Vídeos 5", "12 min", -1, "visto", false, HomeKind::Video, "C:\\v\\v5.mkv"},
      {"eMfnZSQ3cB1Dk55", "3 min", -1, "visto", false, HomeKind::Video, "C:\\v\\em.mp4"},
  };
  auto make = [&](HomeView& hv) {
    hv.has_recents = true;
    hv.remote_available = true;
    hv.set_size(W, H, s);
    hv.set_rows(recents);
  };
  auto run = [](HomeView& hv, double& now, double secs) { for (double t = 0; t < secs; t += 1 / 60.0) { now += 1 / 60.0; hv.tick(now, 1 / 60.0); } };
  HomeView hv; make(hv);
  double now = 10; run(hv, now, 1.2);
  FILE* f = std::fopen((out + "/frames.rgba").c_str(), "wb");
  double cx = W * 0.62, cy = H * 0.15;
  Canvas c, scratch;
  auto frame = [&]() { hv.render(c, now); auto b = rgba(c); cursor(b, W, H, (int)cx, (int)cy, (int)s); std::fwrite(b.data(), 1, b.size(), f); };
  auto hold = [&](double secs) { for (double t = 0; t < secs; t += 1 / 30.0) { run(hv, now, 1 / 30.0); frame(); } };
  auto glide = [&](double tx, double ty, double secs) {
    const double x0 = cx, y0 = cy; const int n = (int)(secs * 30);
    for (int i = 1; i <= n; ++i) { double k = (double)i / n; k = k * k * (3 - 2 * k);
      cx = x0 + (tx - x0) * k; cy = y0 + (ty - y0) * k; hv.mouse_move((int)cx, (int)cy, now); run(hv, now, 1 / 30.0); frame(); }
  };
  // App's answers (App::set_show_recents, erase_history, undo_erase)
  auto act = [&](HomeAction a) {
    if (a.a == HomeAct::ShowRecents) { hv.swap_animated(now, &scratch, true); hv.show_recents = a.index == 1; hv.set_rows(hv.show_recents ? recents : std::vector<HomeRow>{}); }
    if (a.a == HomeAct::ClearRecents) { hv.clear_animated(now, &scratch, true); hv.has_recents = false; hv.set_rows({}); }
    if (a.a == HomeAct::UndoErase) { hv.swap_animated(now, &scratch, true); hv.has_recents = true; hv.set_rows(recents); }
    hv.set_size(W, H, s);
    hv.mouse_move((int)cx, (int)cy, now);
  };
  auto at = [&](int id) { for (size_t i = 0; i < hv.menu_ids_.size(); ++i) if (hv.menu_ids_[i] == id) return hv.r_menu_items_[i]; return Rect{}; };
  hold(0.4);
  const Rect d = hv.dots_rect();
  glide(d.x + d.w / 2.0, d.y + d.h / 2.0, 0.6);
  hold(0.2);
  hv.mouse_down(d.x + d.w / 2, d.y + d.h / 2, now);
  hold(0.5);
  Rect sw = at(HomeView::kMenuKeep);
  glide(sw.r() - 9 * s, sw.y + sw.h / 2.0, 0.7);
  hold(0.4);
  act(hv.mouse_down((int)cx, (int)cy, now));  // off
  hold(1.2);
  act(hv.mouse_down((int)cx, (int)cy, now));  // on again, the pointer not moved
  hold(1.0);
  Rect cl = at(HomeView::kMenuClear);
  glide(cl.x + cl.w * 0.4, cl.y + cl.h / 2.0, 0.5);
  hold(0.4);
  act(hv.mouse_down((int)cx, (int)cy, now));  // apagar histórico
  hold(1.2);
  glide(hv.r_undo_.cx(), hv.r_undo_.cy(), 0.5);
  hold(0.5);
  act(hv.mouse_down((int)cx, (int)cy, now));  // desfazer
  hold(1.5);
  std::fclose(f);
  std::printf("%dx%d\n", W, H);
}
