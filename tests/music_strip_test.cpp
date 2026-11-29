// The strip (28/11, Biel's sketch): the cover, its words and the playback stand together from the
// left at every width, nothing over anything else (the window's buttons and the corner arrow
// included), the spectrum that stands in for a missing cover kept inside the cover's square, and
// the artist alone under the title.
#define private public
#include "../src/ui/play.h"
#undef private
#include "../src/core/audio_mode.h"
#include "../src/core/i18n.h"
#include "../src/core/ui_scale.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

static void run(PlayView& p, double& t, int frames) {
  for (int i = 0; i < frames; ++i) { t += 1. / 60; p.tick(t, 1. / 60); p.take_actions(); p.prepare(t); }
}
// the framing the app gives the strip (App::music_view_target)
static void frame(PlayView& p) {
  MusicView v; v.frame = MusicFrame::Strip; v.f = 1;
  if (Rect c = p.card_cover(); c.w > 0) { v.f = c.w / (double)p.in.music_scene.side; v.ox = c.x - p.in.music_scene.x * v.f; v.oy = c.y - p.in.music_scene.y * v.f; }
  p.in.music_view = v;
}
static PlayView* strip(int W, int H, double s, bool cover, const std::string& title, double& t) {
  PlayView* p = new PlayView;
  p->in.audio_only = true; p->in.cover_scene = true; p->in.cover_art = cover; p->in.has_cover = cover;
  p->in.dur = 200; p->in.time = 50;
  p->in.music_title = title; p->in.music_artist = "Jane Remover \xc2\xb7 Census Designated"; p->in.music_by = "Jane Remover";
  p->in.music_scene = MusicScene::wide();
  p->in.has_next = p->in.has_prev = true;
  frame(*p);
  p->resize(W, H, s); t = 1; p->reset(t);
  for (int pass = 0; pass < 3; ++pass) { frame(*p); p->changed(t); run(*p, t, 20); }
  p->mouse_move(W / 2, H / 2, t); run(*p, t, 30);
  return p;
}
static bool overlap(const Rect& a, const Rect& b) { return a.w > 0 && b.w > 0 && a.x < b.r() && b.x < a.r() && a.y < b.b() && b.y < a.b(); }

int main() {
  i18n::set_language(i18n::Lang::PtBR);
  int cases = 0;
  // 1. from the floor (460 x 96 at 100%) to a 4K screen's width, at 100% to 200%, the four sizes
  for (unsigned dpi : {96u, 120u, 144u, 168u, 192u})
    for (int size = 0; size < kUiSizes; ++size)
      for (int wd : {460, 600, 805, 1200, 1920, 2560, 3840})
        for (int hd : {96, 110, 119})
          for (bool cover : {true, false}) {
            const double k = dpi / 96.0;
            const int W = (int)std::lround(wd * k), H = (int)std::lround(hd * k);
            if (W > 3840 * 2) continue;
            if (music_frame_for(W, H, ui_scale(dpi, W, H, ui_size_choice(size)), MusicFrame::Strip, k) != MusicFrame::Strip) continue;
            const double ps = music_small_scale(dpi, W, H, ui_size_choice(size), true);
            double t;
            PlayView* p = strip(W, H, ps, cover, "Ice Palace Adolescence", t);
            assert(p->music_card_mode() == 3);
            const Rect cv = p->card_cover(), col = p->card_col_, d = p->dock_rect();
            const Layer& M = p->layers[PlayView::L_MUSIC];
            const Rect words{M.x, M.y, M.c.w, M.c.h};
            // the cover's square: clear of the corner arrow, inside the window
            assert(cv.w > 0 && cv.x >= p->back_rect().grow(2 * ps).r() && cv.y >= 0 && cv.b() <= H);
            // the spectrum standing in for it never reaches past the cover's square, nor the words
            if (!cover) {
              const double f = cv.w / (double)p->in.music_scene.side;
              const double half = kMusicSpectrumW / 2.0 * f, mid = cv.x + cv.w / 2.0;
              assert(mid - half >= p->back_rect().grow(2 * ps).r() - 1 && mid + half <= col.x);
              assert(p->strip_spectrum() && p->layout_strip_spec_);
            }
            // the words: beside the cover, centred on its middle, never under the playback
            assert(M.visible && words.x >= col.x && words.r() <= col.r() && words.r() <= d.x);
            assert(std::abs(words.cy() - cv.cy()) <= 1 + (int)ps);
            // the playback: right after the words, level with the cover's middle; previous, play and
            // next apart; none under the window's buttons or the corner arrow; inside the window
            Rect r[3]; int n = 0;
            for (auto& hb : p->hots_) {
              const Rect q{d.x + (int)hb.r.x, d.y + (int)hb.r.y, (int)hb.r.w, (int)hb.r.h};
              assert(q.x >= col.r() && q.r() <= W && q.y >= 0 && q.b() <= H);
              for (int i = 0; i < 4; ++i) assert(!overlap(q, p->chrome.rect(i, W).grow(2 * ps)));
              assert(!overlap(q, p->back_rect().grow(2 * ps)));
              if (hb.id == PlayView::B_PREV || hb.id == PlayView::B_PLAY || hb.id == PlayView::B_NEXT) r[n++] = q;
            }
            assert(n == 3);
            for (int i = 0; i < 3; ++i) for (int j = i + 1; j < 3; ++j) assert(!overlap(r[i], r[j]));
            assert(std::abs(r[1].cy() - cv.cy()) <= 1 + (int)ps);
            if (!p->strip_line_) {
              // one group from the left: in a wide window what is left over stays on the right
              // (the playback ends at most 8 px of art past the words' column and the bar's width)
              assert(d.r() <= col.r() + (int)std::lround((8 + 2 * 44 + 30) * ps) + 1);
              assert(W / ps < 1000);  // (wider: always the timeline)
            } else {
              // the wide strip: the time, the timeline and the length between the words and the
              // playback, none over another, the playback at the right end
              const Rect tl{d.x + p->tl_.x, d.y + p->tl_.y - 7 * (int)ps, p->tl_.w, 14 * (int)ps};
              assert(p->tl_.w >= (int)std::lround(100 * ps) && tl.x > col.r() && tl.r() < r[0].x);
              assert(p->in_bar(PlayView::B_TIMELINE) && p->in_bar(PlayView::B_TIME) && p->dur_shown_);
              const int tw = text_w("00:00", std::round(ps * 3) / 2);
              assert(d.x + tw < tl.x && d.x + (int)std::lround(p->strip_t1_ * ps) <= r[0].x && d.x + (int)std::lround(p->strip_t1_ * ps) - tw > tl.r());
              assert(r[2].r() <= W - (int)std::lround(40 * ps));
              // (Biel's drawing: the time played 36 px of art after the words, next's middle 61 from the edge)
              assert(std::abs(d.x - col.r() - (int)std::lround(36 * ps)) <= 2 * (int)ps + 1 && std::abs(W - r[2].cx() - (int)std::lround(61 * ps)) <= 2 * (int)ps + 1);
            }
            // whole pixels of the interface: the places on the art grid's own px
            assert(col.w >= (int)std::lround(60 * ps));
            delete p;
            ++cases;
          }
  // 2. the strip: who alone under the title (the album stays out); other compositions keep both
  {
    double t;
    PlayView* p = strip(1600, 160, 2, true, "Song", t);
    assert(p->music_card_mode() == 3);
    const Layer& M = p->layers[PlayView::L_MUSIC];
    assert(M.visible && M.c.w == text_w("Jane Remover", 2.5));  // (the artist a step up, alone; the title is shorter)
    delete p;
  }
  // 3. a song with a cover after one without (and back): laid out again for it at once, and at
  //    rest never again and again
  {
    double t;
    PlayView* p = strip(1200, 150, 1.5, false, "Song", t);
    const int spec_w = p->card_cover().w;
    p->in.cover_art = p->in.has_cover = true; p->changed(t);
    for (int pass = 0; pass < 3; ++pass) { frame(*p); p->changed(t); run(*p, t, 10); }
    assert(p->card_cover().w > spec_w && !p->layout_strip_spec_);
    const uint32_t n = p->layouts_;
    for (int i = 0; i < 50; ++i) { p->in.time += 0.03; p->changed(t); run(*p, t, 1); }
    assert(p->layouts_ == n);
    delete p;
  }
  // 4. the edge pass in the strip: the light eases out over all the room right of the cover (the
  //    picture ends in the middle of a wide window), never over the cover or the spectrum
  {
    const MusicScene S = MusicScene::wide();
    MusicView v; v.f = 0.185; v.ox = 24 - S.x * v.f; v.oy = 12 - S.y * v.f; v.frame = MusicFrame::Strip;
    const int cw = 1600, ch = 120;
    const MusicVisible vis = music_visible(S, v, cw, ch);
    for (bool spectrum : {false, true}) {
      double e[4];
      music_edge_fade(S, v, vis, cw, ch, true, spectrum, e);
      const double right = v.ox + (S.x + S.side / 2.0 + (spectrum ? kMusicSpectrumW : S.side) / 2.0) * v.f;
      assert(e[1] > 0.3 && std::fabs((1 - e[1]) * vis.w + vis.x - right) < 0.5);
      assert(e[0] == 0 && e[2] == 0 && e[3] == 0);  // (the picture runs past the window there)
    }
  }
  std::printf("music_strip_test: %d windows\n", cases);
  return 0;
}
