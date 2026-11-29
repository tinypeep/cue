// Real-film bench: <name>.ulaw (8 kHz mu-law) + <name>.legenda.txt, the helper's whole path:
// jitter (seed), analyse(whole) -> fine_pass -> fine_score against the right subtitle.
#include "../../src/core/sub_sync_plan.h"
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
using namespace subsync;
static std::string rd(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
class Pcm final : public SoundSource {
 public:
  explicit Pcm(std::vector<int16_t> p) : p_(std::move(p)) {}
  double duration() override { return p_.size() / (double)kRate; }
  bool listen(double start, double seconds, const std::function<void(const int16_t*, size_t)>& hear) override {
    const size_t a = (size_t)(start * kRate), b = std::min(p_.size(), (size_t)((start + seconds) * kRate));
    if (a >= b) return false;
    for (size_t at = a; at < b; at += 4096) hear(p_.data() + at, std::min<size_t>(4096, b - at));
    return true;
  }
  std::vector<int16_t> p_;
};
int main(int argc, char** argv) {
  const std::string base = argv[1];
  const int seeds = argc > 2 ? atoi(argv[2]) : 3;
  const bool verbose = argc > 3; const bool ascii = argc > 4;
  // NAME.ulaw (from the PC) or NAME.s16 (a made-up film); NAME.legenda.txt or NAME.srt
  std::string u = rd(base + ".ulaw");
  std::vector<int16_t> pcm(u.size());
  if (u.empty()) { const std::string r = rd(base + ".s16"); pcm.resize(r.size() / 2); std::memcpy(pcm.data(), r.data(), pcm.size() * 2); }
  for (size_t i = 0; i < u.size(); ++i) {
    int x = ~(uint8_t)u[i] & 0xFF, sg = x & 0x80, e = (x >> 4) & 7, m = x & 15;
    int y = (((m << 3) + 0x84) << e) - 0x84;
    pcm[i] = (int16_t)(sg ? -y : y);
  }
  Pcm sound(std::move(pcm));
  Subtitle right; { std::string t = rd(base + ".legenda.txt"); if (t.empty()) t = rd(base + ".srt"); parse_subtitle(t, right); } mark_non_speech(right);
  Request rq; rq.whole = true; rq.use_tracks = false;
  size_t L = 0, B = 0, W = 0, V = 0; double worst = 0, eb = 0, ea = 0;
  for (int seed = 0; seed <= seeds; ++seed) {
    Subtitle sub = right;
    jitter_lines(sub, seed, kFineMax);
    Outcome o = analyse(sub, {}, -1, sound, rq);
    const Fine f = fine_pass(sub, o);
    if (f.lines.empty()) { printf("seed %d: %s, no fine\n", seed, verdict_name(o.verdict)); continue; }
    const Subtitle messed = o.verdict == Verdict::Right ? sub : at_film_times(sub, o.fit.ratio, o.has_cuts() ? o.cuts : Cuts{}, o.fit.delay);
    const FineScore sc = fine_score(right, messed, f);
    printf("lead %.2f spread %.3f clear %zu  ", f.lead, f.spread, f.clear);
    { double g = 0, gm = 0; size_t n = 0, touch = 0; for (size_t i = 0; i < f.lines.size(); ++i) if (f.lines[i].grew) { double d = f.lines[i].end - messed.cues[i].end; g += d; gm = std::max(gm, d); ++n; if (i + 1 < f.lines.size() && f.lines[i].end >= f.lines[i + 1].start - 0.001) ++touch; }
      printf("grow avg %.2f max %.2f up-to-next %zu cut %zu->%zu  ", n ? g / n : 0, gm, touch, fine_score(right, messed, f).cut_before, fine_score(right, messed, f).cut_after); }
    printf("seed %d: %s %+.2f moved %zu grew %zu | better %zu worse %zu visible %zu worst %.2f | err %.3f -> %.3f\n", seed, verdict_name(o.verdict), o.fit.delay,
           f.moved, f.grew, sc.better, sc.worse, sc.worse_visible, sc.worst, sc.before, sc.after);
    if (seed > 0) { L += sc.lines; B += sc.better; W += sc.worse; V += sc.worse_visible; worst = std::max(worst, sc.worst); eb += sc.before; ea += sc.after; }
    if (verbose)
      for (size_t i = 0; i < f.lines.size(); ++i) {
        const double b = std::fabs(messed.cues[i].start - right.cues[i].start), a = std::fabs(f.lines[i].start - right.cues[i].start);
        auto share = [&](double x, double y) { int n = 0, k = 0; for (int q = (int)(x * 100); q < (int)(y * 100) && q < (int)o.speech.size(); ++q, ++n) k += o.speech[(size_t)q]; return n ? k / (double)n : 0.0; };
        if (f.lines[i].moved && std::getenv("CLS")) printf("   MOVE %s d %+.2f old %.2f new %.2f\n", a > b + 0.25 ? "BAD " : a < b - 0.05 ? "GOOD" : "same", f.lines[i].start - messed.cues[i].start, share(messed.cues[i].start, messed.cues[i].end), share(f.lines[i].start, f.lines[i].end));
        if (a > b + 0.25) {
          printf("   WORSE %zu right %.2f-%.2f messed %.2f -> %.2f-%.2f  %s\n", i + 1, right.cues[i].start, right.cues[i].end, messed.cues[i].start, f.lines[i].start, f.lines[i].end, right.cues[i].text.substr(0, 60).c_str());
          if (ascii) {
            const int f0 = std::max(0, (int)((right.cues[i].start - 2.5) * 100)), f1 = std::min((int)o.speech.size(), (int)((right.cues[i].end + 2) * 100));
            std::string a1, a2, a3, a4;
            for (int k = f0; k < f1; ++k) {
              const double t = k / 100.0;
              a1 += o.speech[(size_t)k] ? '#' : '.';
              auto in = [&](const Subtitle& S, size_t j) { for (size_t q = (j > 2 ? j - 2 : 0); q < S.cues.size() && q < j + 3; ++q) if (t >= S.cues[q].start && t < S.cues[q].end) return q == j ? 'R' : 'o'; return ' '; };
              a2 += in(right, i);
              a3 += in(messed, i);
              char c = ' '; for (size_t q = (i > 2 ? i - 2 : 0); q < f.lines.size() && q < i + 3; ++q) if (t >= f.lines[q].start && t < f.lines[q].end) c = q == i ? 'F' : 'o';
              a4 += c;
            }
            printf("      t0 %.2f\n      voice %s\n      right %s\n      messd %s\n      fine  %s\n", f0 / 100.0, a1.c_str(), a2.c_str(), a3.c_str(), a4.c_str());
          }
        }
      }
  }
  printf("TOTAL %s: lines %zu better %zu worse %zu visible %zu worst %.2f err %.3f -> %.3f\n", base.c_str(), L, B, W, V, worst, eb / seeds, ea / seeds);
}
