// The film's mini player: its timeline's hover is steady (1.4.2, Biel: "sensível, fica voltando pro
// estado de não hover"). The line takes the whole lower row; once on it, a hand drifting a little
// off (toward the buttons, down to the window's foot, past an end) keeps it; the buttons still answer
// where they are; leaving and coming back within half a second keeps the picture shown.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#define private public
#include "../src/ui/play.h"
#undef private

static Rect hot(const PlayView& p, int id) {
  for (const auto& h : p.hots_) if (h.id == id) return h.r;
  return {};
}

int main() {
  int checks = 0;
  for (double scale : {1.25, 1.5, 2.0, 2.5}) {
    PlayView p;
    p.in.mini_player = true; p.in.dur = 3883; p.in.time = 1472;
    const int W = (int)std::lround(360 * scale), H = W * 9 / 16;
    p.in.w = W; p.in.h = H;
    p.set_base_scale(scale); p.resize(W, H, scale);
    double t = 1;
    p.reset(t);
    p.activity(t);
    for (int i = 0; i < 40; ++i) { t += 1. / 60; p.tick(t, 1. / 60); }
    assert(p.mini_row_);
    const Rect d = p.dock_rect(), tl = hot(p, PlayView::B_TIMELINE), play = hot(p, PlayView::B_PLAY);
    assert(tl.w > 0 && play.w > 0);
    const int line_y = d.y + p.tl_.y, mid_x = d.x + tl.x + tl.w / 2;
    auto at = [&](int x, int y) { t += 0.05; p.mouse_move(x, y, t); return p.hover_; };
    auto run = [&](double secs) { for (int i = 0; i < (int)(secs * 60); ++i) { t += 1. / 60; p.tick(t, 1. / 60); } };
    // coming from the picture: the line answers 3 art px above and below it (it used to end there)
    assert(at(mid_x, d.y - 20) != PlayView::B_TIMELINE);
    assert(at(mid_x, line_y + (int)std::lround(5 * scale)) == PlayView::B_TIMELINE);
    assert(at(mid_x, line_y - (int)std::lround(8 * scale)) == PlayView::B_TIMELINE);
    // on it: down to the window's foot and a little past the line's ends, still the line
    assert(at(mid_x, H - 1) == PlayView::B_TIMELINE);
    assert(at(d.x + tl.x - (int)std::lround(4 * scale), line_y) == PlayView::B_TIMELINE);
    {  // (past the right end: the length's time, a button, answers when it is there)
      const int b = at(d.x + tl.x + tl.w + (int)std::lround(4 * scale), line_y);
      assert(b == PlayView::B_TIMELINE || (p.mini_times_ && b == PlayView::B_TIME));
    }
    // the buttons win where they are
    assert(at(d.x + play.x + play.w / 2, d.y + play.y + play.h / 2) == PlayView::B_PLAY);
    // the foot alone, not coming from the line, is not the line
    assert(at(mid_x, d.y - 20) != PlayView::B_TIMELINE);
    assert(at(mid_x, H - 1) != PlayView::B_TIMELINE);
    // far away: off
    assert(at(mid_x, d.y - (int)std::lround(40 * scale)) != PlayView::B_TIMELINE);
    // back within half a second: the picture shown stays; later, an empty card again
    at(mid_x, line_y);
    run(0.08);
    at(mid_x + 1, line_y);
    assert(p.hover_ == PlayView::B_TIMELINE);
    p.set_thumb(std::vector<uint32_t>(16 * 9, 0xFF336699u), 16, 9, 100);
    assert(!p.thumb_.px.empty());
    at(mid_x, d.y - (int)std::lround(40 * scale));
    t += 0.2;
    at(mid_x, line_y);
    run(0.08);
    at(mid_x + 1, line_y);
    assert(p.hover_ == PlayView::B_TIMELINE && !p.thumb_.px.empty());
    at(mid_x, d.y - (int)std::lround(40 * scale));
    t += 0.7;
    at(mid_x, line_y);
    run(0.08);
    at(mid_x + 1, line_y);
    assert(p.hover_ == PlayView::B_TIMELINE && p.thumb_.px.empty());
    checks += 14;
  }
  std::printf("Mini player timeline hover: %d steady hover checks at four scales passed\n", checks);
}
