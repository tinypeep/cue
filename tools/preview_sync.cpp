// The CC panel's sync line (1.4.2, "sincronia", look B: "auto" / "manual" beside the number) in its states,
// drawn by the real PlayView, at the four interface sizes on a 1080p screen at 125% and a 4K
// screen at 175%. Writes full frames (with and without the panel) for preview_sync.py to crop.
// CUE_LANG=de (or any language tag) draws it in that language.
//   g++ -std=c++20 -O1 -o preview_sync tools/preview_sync.cpp src/ui/*.cpp src/core/*.cpp <libfvad objects>
//   ./preview_sync OUT
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "../src/core/i18n.h"
#include "../src/core/sub_style.h"
#include "../src/core/ui_scale.h"
#define private public
#include "../src/ui/play.h"
#undef private

static void save_canvas(const Canvas& c, const std::string& name) {
  const std::string raw = "/tmp/preview-sync.rgba";
  FILE* f = std::fopen(raw.c_str(), "wb");
  std::vector<unsigned char> buf((size_t)c.w * c.h * 4);
  for (size_t i = 0; i < c.px.size(); ++i) {
    uint32_t v = c.px[i];
    unsigned a = v >> 24;
    auto un = [&](unsigned x) { return a ? std::min(255u, (x * 255 + a / 2) / a) : 0u; };
    buf[i * 4 + 0] = (unsigned char)un((v >> 16) & 255);
    buf[i * 4 + 1] = (unsigned char)un((v >> 8) & 255);
    buf[i * 4 + 2] = (unsigned char)un(v & 255);
    buf[i * 4 + 3] = (unsigned char)a;
  }
  std::fwrite(buf.data(), 1, buf.size(), f);
  std::fclose(f);
  const std::string cmd = "convert -size " + std::to_string(c.w) + "x" + std::to_string(c.h) + " -depth 8 rgba:" + raw + " " + name;
  if (std::system(cmd.c_str()) != 0) std::fprintf(stderr, "convert failed\n");
}

static Canvas frame_for(int W, int H, const SubStyle& st) {
  static int fw = 0, fh = 0;
  static Canvas cached;
  if (fw != W || fh != H) {
    const std::string cmd = "python3 tools/preview_frame.py " + std::to_string(W) + " " + std::to_string(H) +
                            " /tmp/frame-sync.png assets/fonts/" + std::string(st.font == 0 ? "CueOmni" : st.font == 1 ? "CueClean" : "CueReadable") +
                            ".ttf " + std::to_string(st.size) + " " + std::to_string(st.bg_op) + " " + std::to_string(st.pos) +
                            " 0.3 && convert /tmp/frame-sync.png -depth 8 rgba:/tmp/frame-sync.rgba";
    if (std::system(cmd.c_str()) != 0) std::fprintf(stderr, "frame failed\n");
    cached.resize(W, H);
    FILE* f = std::fopen("/tmp/frame-sync.rgba", "rb");
    std::vector<unsigned char> b((size_t)W * H * 4);
    if (f) { size_t n = std::fread(b.data(), 1, b.size(), f); (void)n; std::fclose(f); }
    for (size_t i = 0; i < cached.px.size(); ++i) cached.px[i] = 0xFF000000u | (b[i * 4] << 16) | (b[i * 4 + 1] << 8) | b[i * 4 + 2];
    fw = W; fh = H;
  }
  return cached;
}

constexpr double kShimmerPreview = PlayView::kShimmer;
struct State { const char* name; int mode, phase; double progress, delay; bool toast; const char* action; };

int main(int argc, char** argv) {
  { i18n::Lang l = i18n::Lang::PtBR; if (const char* e = std::getenv("CUE_LANG")) i18n::parse_tag(e, l); i18n::set_language(l); }
  const std::string out = argc > 1 ? argv[1] : "out";
  const State states[] = {
      {"1-automatica", 1, 0, 0, 0, false, nullptr},
      {"2-ouvindo", 1, 1, 0.35, 0, false, nullptr},
      {"3-acertada", 1, 2, 0, -2.4, true, "desfazer"},
      {"4-sem-certeza", 1, 3, 0, 0, true, nullptr},
      {"5-manual", 0, 0, 0, 0.3, false, nullptr},
      {"6-palavra-sob-o-cursor", 1, 0, 0, -2.4, false, nullptr},
      {"7-ja-certa", 1, 0, 0, 0, true, nullptr},
  };
  // the screens: 1080p at 125% (120 dpi) and 4K at 175% (168 dpi), the window full screen
  struct Screen { const char* name; int w, h; unsigned dpi; } screens[] = {{"1080p-125", 1920, 1080, 120}, {"4k-175", 3840, 2160, 168}};
  const char* sizes[] = {"pequena", "padrao", "grande", "maior"};
  for (const Screen& sc : screens) {
    for (int size = 0; size < kUiSizes; ++size) {
      const double s = ui_scale(sc.dpi, sc.w, sc.h, ui_size_choice(size));
      for (int look = 1; look < 2; ++look) {
        for (const State& st : states) {
          // every look in every state at the medium size of the 1080p screen; the others only for
          // the state that shows the most (the result and its notice)
          const bool full = sc.dpi == 120 && size == 1;
          if (!full && std::string(st.name) != "3-acertada" && std::string(st.name) != "4-sem-certeza") continue;
          PlayView pv;
          pv.in.dur = 5 * 3600 / 3.6; pv.in.time = 1869; pv.in.volume = 70;
          Track a{1, "sub", "por", "", "subrip"}, b{2, "sub", "eng", "English SDH", "subrip"};
          a.selected = true;
          pv.in.subs = {a, b}; pv.in.sid = 1; pv.in.kind = SubKind::Text;
          pv.in.ui_scale = ui_size_choice(size);
          pv.in.sub_sync_mode = st.mode;
          pv.in.sub_sync_phase = st.phase;
          pv.in.sub_sync_since = 1 - st.progress * kShimmerPreview;  // (where the light in "auto" is)
          pv.in.sub_delay = st.delay;
          pv.resize(sc.w, sc.h, s);
          double now = 1;
          pv.reset(now);
          pv.changed(now);
          char base[256];
          std::snprintf(base, sizeof base, "%s/%s-%s-%s-%s", out.c_str(), look == 0 ? "A" : "B", sc.name, sizes[size], st.name);
          auto run = [&](double secs) { for (int i = 0; i < (int)(secs * 60); ++i) { now += 1 / 60.0; pv.tick(now, 1 / 60.0); pv.take_actions(); } };
          auto shot = [&](const std::string& name) {
            Canvas fr = frame_for(pv.in.w, pv.in.h, pv.in.style);
            for (auto& L : pv.layers) if (L.visible) fr.blit(L.c, L.x, L.y);
            save_canvas(fr, name);
          };
          pv.set_hover_for_preview(sc.w / 2, sc.h - (int)(30 * s), now);
          run(0.7);
          shot(std::string(base) + "-sem-painel.png");
          pv.open_panel_for_preview(0, now);
          pv.set_hover_for_preview(10, 10, now);
          if (std::string(st.name) == "6-palavra-sob-o-cursor") {
            // the cursor on the line's word (a click switches it)
            for (const auto& r : pv.rows_)
              if (r.id == PlayView::R_DELAY && r.parts.size() > 2) {
                const Rect pr = pv.panel_rect();
                const int sy = pv.list_panel() ? pv.cc_viewport_.y - (int)pv.cc_scroll_.x : 0;
                const bool in_list = &r - &pv.rows_[0] >= pv.cc_first_ && &r - &pv.rows_[0] < pv.cc_first_ + pv.cc_count_;
                pv.set_hover_for_preview(pr.x + r.parts[2].cx(), pr.y + r.parts[2].cy() + (in_list ? sy : 0), now);
              }
          }
          if (st.toast) {
            if (std::string(st.name) == "7-ja-certa") pv.toast(tr(str::toast_sub_right), "check", now, true);
            else if (st.phase == 2) pv.toast_action(i18n::format(str::toast_sub_synced, {{"delay", "-2,4 s"}}), tr(str::toast_undo), now);
            else pv.toast(tr(str::toast_sync_unsure), nullptr, now);
          }
          run(0.7);
          shot(std::string(base) + ".png");
          std::printf("%s\n", base);
        }
      }
    }
  }
  return 0;
}
