// Issue #35: the top band and the dock's band reveal their controls independently, moving in the
// picture reveals nothing, and leaving a band hides its controls at once (no idle delay).
#include <cassert>
#include <cstdio>
#include <utility>
#include "../src/ui/play.h"

int main() {
  PlayView p;
  p.in.dur = 300; p.in.time = 30;
  const int W = 1280, H = 720;
  p.resize(W, H, 2);
  double t = 1;
  p.reset(t);
  auto run = [&](double secs) { for (int i = 0; i < (int)(secs * 60); ++i) { t += 1 / 60.0; p.tick(t, 1 / 60.0); } };
  run(0.5);
  assert(p.dock_visible() && p.top_visible());
  run(2.6);
  assert(!p.dock_visible() && !p.top_visible());

  // Moving within the picture brings neither band back.
  for (auto [x, y] : {std::pair{640, 360}, {200, 200}, {1000, 300}}) {
    p.mouse_move(x, y, t);
    assert(!p.dock_visible() && !p.top_visible());
    run(0.2);
    assert(!p.dock_visible() && !p.top_visible());
  }

  // The top band brings only the window controls; leaving it hides them at once.
  p.mouse_move(30, 10, t);
  assert(p.top_visible() && !p.dock_visible());
  run(0.3);
  assert(p.top_visible() && !p.dock_visible());
  p.mouse_move(640, 360, t);
  assert(!p.top_visible() && !p.dock_visible());
  run(0.2);
  assert(!p.top_visible() && !p.dock_visible());

  // The dock's band brings only playback; moving inside it keeps it, leaving hides it at once.
  p.mouse_move(640, H - 2, t);
  assert(!p.top_visible());
  run(0.3);
  assert(p.dock_visible() && !p.top_visible());
  p.mouse_move(650, H - 2, t);
  run(0.3);
  assert(p.dock_visible() && !p.top_visible());
  p.mouse_move(640, 360, t);
  assert(!p.dock_visible() && !p.top_visible());
  run(0.2);
  assert(!p.dock_visible() && !p.top_visible());

  // Entering the top band while the dock shows hides the dock, and the reverse.
  p.mouse_move(640, H - 2, t);
  run(0.3);
  assert(p.dock_visible());
  p.mouse_move(30, 10, t);
  assert(p.top_visible() && !p.dock_visible());
  p.mouse_move(640, H - 2, t);
  run(0.3);
  assert(p.dock_visible() && !p.top_visible());

  puts("Region controls: independent top/dock reveal, video moves ignored, instant hide on leave passed");
}
