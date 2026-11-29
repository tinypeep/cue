#include "sub_fine.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace subsync {

namespace {

// The detector's answer as runs of voice: gaps shorter than kClose closed (a breath inside a
// word), runs shorter than kShort dropped (a click, a door).
constexpr int kClose = 12;   // 0.12 s
constexpr int kShort = 12;   // 0.12 s
constexpr int kVoiced = 20;  // a voice that starts a line lasts at least 0.2 s (a drum hit does not)
struct Run { int a, b; };    // frames [a, b)

std::vector<Run> runs_of(const std::vector<uint8_t>& v) {
  std::vector<Run> r;
  const int n = (int)v.size();
  for (int i = 0; i < n;) {
    if (!v[(size_t)i]) { ++i; continue; }
    int j = i;
    while (j < n && v[(size_t)j]) ++j;
    if (!r.empty() && i - r.back().b <= kClose) r.back().b = j;
    else r.push_back({i, j});
    i = j;
  }
  std::vector<Run> out;
  for (auto& x : r) if (x.b - x.a >= kShort) out.push_back(x);
  return out;
}

int frame(double t) { return (int)std::lround(t * kFps); }
double secs(int f) { return f / (double)kFps; }

}  // namespace

Fine fine_tune(const Subtitle& film, const std::vector<uint8_t>& speech, bool starts) {
  Fine out;
  const size_t n = film.cues.size();
  out.lines.resize(n);
  for (size_t i = 0; i < n; ++i) out.lines[i] = {film.cues[i].start, film.cues[i].end, false, false};
  if (speech.empty() || n == 0) return out;

  const std::vector<Run> runs = runs_of(speech);
  // how busy the detector is around a time: the share of frames said to be speech
  std::vector<int> sum(speech.size() + 1, 0);
  for (size_t i = 0; i < speech.size(); ++i) sum[i + 1] = sum[i] + (speech[i] ? 1 : 0);
  auto busy = [&](double from, double to) {
    const int a = std::clamp(frame(from), 0, (int)speech.size()), b = std::clamp(frame(to), 0, (int)speech.size());
    return b > a ? (sum[(size_t)b] - sum[(size_t)a]) / (double)(b - a) : 1.0;
  };
  // the run that holds frame f (index), or -1
  auto run_at = [&](int f) {
    auto it = std::upper_bound(runs.begin(), runs.end(), f, [](int x, const Run& r) { return x < r.a; });
    if (it == runs.begin()) return -1;
    --it;
    return f < it->b ? (int)(it - runs.begin()) : -1;
  };
  // how well a line at [a, b) agrees with the voice around it (the frames from 0.5 s before the
  // earlier of the two places to 0.5 s after the later one): the share of frames where "line"
  // and "voice" say the same
  auto agree = [&](double a, double b, double a2, double b2) {
    const int from = std::max(0, frame(std::min(a, a2) - 0.5)), to = std::min((int)speech.size(), frame(std::max(b, b2) + 0.5));
    const int fa = frame(a), fb = frame(b);
    int same = 0;
    for (int f = from; f < to; ++f) same += ((f >= fa && f < fb) == (speech[(size_t)f] != 0)) ? 1 : 0;
    return to > from ? same / (double)(to - from) : 0.0;
  };
  // a voice that starts clearly: after a silence, not a long blur of "speech"
  auto clear_start = [&](size_t k) {
    const Run& r = runs[k];
    const int before = k == 0 ? r.a : r.a - runs[k - 1].b;
    return before >= frame(kFineSilence) && r.b - r.a >= kVoiced && secs(r.b - r.a) <= kFineLongest;
  };

  // the nearest voice that starts clearly within kFineMax of t (-1: none)
  auto nearest_clear = [&](double t) {
    int best = -1;
    double d = kFineMax + 1e-9;
    const int f = frame(t);
    auto it = std::upper_bound(runs.begin(), runs.end(), f, [](int x, const Run& r) { return x < r.a; });
    const int k = (int)(it - runs.begin());
    for (int c = std::max(0, k - 2); c < std::min((int)runs.size(), k + 2); ++c) {
      if (!clear_start((size_t)c)) continue;
      const double dc = std::fabs(secs(runs[(size_t)c].a) - t);
      if (dc < d) { d = dc; best = c; }
    }
    return best;
  };

  // the speech lines, in time order; a line that already overlaps a neighbour (two speakers shown
  // together) stays where it is, and so does anything that is not speech
  std::vector<size_t> idx;
  for (size_t i = 0; i < n; ++i)
    if (film.cues[i].speech && film.cues[i].end > film.cues[i].start) idx.push_back(i);
  std::stable_sort(idx.begin(), idx.end(), [&](size_t x, size_t y) { return film.cues[x].start < film.cues[y].start; });
  std::vector<bool> alone(idx.size(), true);
  for (size_t k = 0; k + 1 < idx.size(); ++k)
    if (film.cues[idx[k]].end > film.cues[idx[k + 1]].start + 1e-6) alone[k] = alone[k + 1] = false;

  // how long after its line a voice is heard in this film, as the detector hears it: the subtitle's
  // own habit (most lines show up a little before the voice) and the detector's (it hears a voice
  // a moment after it starts, more so under music). The middle of what the clear lines say, so
  // that a subtitle marked badly line by line, as often early as late, still gives its habit; a
  // line is put that long before its voice, and a right subtitle stays as it is
  double lead = 0;
  {
    std::vector<double> d;
    for (size_t k = 0; k < idx.size(); ++k) {
      if (!alone[k]) continue;
      const Cue& c = film.cues[idx[k]];
      if (busy(c.start - 2, c.end + 2) > kFineBusy) continue;
      const int o = nearest_clear(c.start);
      if (o >= 0) d.push_back(secs(runs[(size_t)o].a) - c.start);
    }
    if (d.size() >= kFineHabitLines) {
      std::nth_element(d.begin(), d.begin() + (long)(d.size() / 2), d.end());
      lead = std::clamp(d[d.size() / 2], -kFineHabit, kFineHabit);
      std::vector<double> dev;
      for (double x : d) dev.push_back(std::fabs(x - d[d.size() / 2]));
      std::nth_element(dev.begin(), dev.begin() + (long)(dev.size() / 2), dev.end());
      out.spread = dev[dev.size() / 2];
    }
  }
  out.lead = lead;
  // a subtitle whose clear lines keep to their voices (a right one: the middle distance well under
  // kFineMessy) keeps its starts as they are: what is left there is the subtitler's own choice and
  // the detector's noise, not lines marked badly. Only the ends may still wait for the voice
  const bool messy = out.spread >= kFineMessy;

  // twice from start to end: a line held back by its neighbour may go on once the neighbour moved
  for (int pass = 0; pass < 2; ++pass) {
    for (size_t k = 0; k < idx.size(); ++k) {
      if (!alone[k] || !messy || !starts) continue;
      FineLine& L = out.lines[idx[k]];
      const Cue& c = film.cues[idx[k]];
      const double len = c.end - c.start;
      const double lo = k > 0 ? out.lines[idx[k - 1]].end : 0;                  // not over the line before
      const double hi = k + 1 < idx.size() ? out.lines[idx[k + 1]].start : 1e18;  // nor the one after
      const double s = c.start + lead;  // where its voice should start
      // only where the voice is clear: the 4 s around the line have silences in them
      if (busy(c.start - 2, c.end + 2) > kFineBusy) continue;
      if (pass == 0) ++out.clear;

      // the voice this line belongs to: when the line shows up inside a voice that started a little
      // before (and not while the line before was still on), that voice; else the nearest voice
      // that starts after a silence, within kFineMax
      int best = -1;
      double best_d = 1e9;
      bool inside = false;  // (shown inside a voice that started a little before: the line is late)
      const int at = run_at(frame(s));
      // (unbroken from its start to the line: with any pause between, the voice at the line may be
      // a new one that started at that pause)
      auto unbroken = [&](int a, int b) {
        for (int f = std::max(0, a); f < b && f < (int)speech.size(); ++f) if (!speech[(size_t)f]) return false;
        return true;
      };
      if (at >= 0 && clear_start((size_t)at) && s - secs(runs[(size_t)at].a) <= kFineMax &&
          secs(runs[(size_t)at].a) >= lo - 1e-9 && unbroken(runs[(size_t)at].a, frame(s))) {
        best = at;
        best_d = std::fabs(s - secs(runs[(size_t)at].a));
        inside = true;
      } else if (at < 0 || !clear_start((size_t)at)) {
        // (inside a voice that is not clear, or that started too long ago: a line in the middle of
        // someone talking, left alone; in silence: the nearest start either way)
        if (at < 0) {
          const int f = frame(s);
          auto it = std::upper_bound(runs.begin(), runs.end(), f, [](int x, const Run& r) { return x < r.a; });
          const int next = it == runs.end() ? -1 : (int)(it - runs.begin());
          const int prev = it == runs.begin() ? -1 : (int)(it - runs.begin()) - 1;
          double other = 1e9;  // (the farther of two voices that could both be this line's)
          for (int cand : {next, prev}) {
            if (cand < 0 || !clear_start((size_t)cand)) continue;
            const double o = secs(runs[(size_t)cand].a);
            // a voice that ended before the line shows up is its voice only when the line before
            // was not on then (else it was that line's)
            if (cand == prev && o < lo - 1e-9) continue;
            const double d = std::fabs(o - s);
            // a voice nearer to where a neighbour starts is the neighbour's (a short line shown
            // late, after its own voice ended, must not take the next person's)
            if (k + 1 < idx.size() && std::fabs(film.cues[idx[k + 1]].start + lead - o) <= d) continue;
            // a neighbour shown over silence has lost its voice somewhere near: this one may be it
            if (cand == prev && k > 0 && busy(out.lines[idx[k - 1]].start, out.lines[idx[k - 1]].end) < 0.2) continue;
            if (cand == next && k + 1 < idx.size() && busy(film.cues[idx[k + 1]].start, film.cues[idx[k + 1]].end) < 0.2) continue;
            // nor a voice the next line has as its own nearest one
            if (cand == next && k + 1 < idx.size() && nearest_clear(film.cues[idx[k + 1]].start + lead) == cand) continue;
            if (k > 0 && std::fabs(out.lines[idx[k - 1]].start + lead - o) <= d) continue;
            if (d > kFineMax) continue;
            if (d < best_d) { other = best_d; best = cand; best_d = d; }
            else other = std::min(other, d);
          }
          // a voice that just ended and one about to start, both about as near: no way to tell
          // which one is this line's, so it stays
          if (best >= 0 && other < 3 * best_d) best = -1;
          // going later while a voice ended just before the line (one that did not start after a
          // silence, so it was no candidate): that voice may be this line's, said right after the
          // line before; it stays
          if (best == next && prev >= 0 && secs(runs[(size_t)prev].b) > std::min(std::max(lo, s - kFineMax), s - 0.5)) best = -1;
        }
      }
      if (best < 0 || best_d < kFineMin) continue;
      // a voice clearly longer than the line (by more than kFineLonger) is not this line's alone
      if (secs(runs[(size_t)best].b - runs[(size_t)best].a) > len + kFineLonger) continue;

      double shift = secs(runs[(size_t)best].a) - lead - c.start;
      // never over a neighbour: as far as the room goes
      if (shift < 0) shift = std::max(shift, lo - c.start);
      else shift = std::min(shift, hi - c.end);
      if (std::fabs(shift) < kFineMin) continue;
      // and only when the voice agrees: around the line, its frames on voice and its gaps on
      // silence clearly more often moved than where it was (a drum or a door that "starts" near
      // the line does not)
      const double on_new = busy(c.start + shift, c.end + shift), on_old = busy(c.start, c.end);
      if (inside) {
        // a late line, shown inside its own voice: moved back to where that voice started, when
        // the line there is mostly on voice (both places are, so they agree about as well)
        if (on_new < kFineInside) continue;
      } else {
        if (agree(c.start + shift, c.end + shift, c.start, c.end) - agree(c.start, c.end, c.start + shift, c.end + shift) < kFineAgree)
          continue;
        // and the line moved is mostly on voice, clearly more than where it was (a line the detector
        // does not hear, quiet or sung under music, is not moved to someone else's voice nearby)
        if (on_new < kFineCover || on_new < on_old + kFineCoverGain) continue;
      }
      L.start = c.start + shift;
      L.end = L.start + len;
      L.moved = true;
    }
  }

  // the end: a line that goes away while its voice goes on stays until the voice ends (within
  // kFineMax; a voice that goes on longer is someone else, or the music)
  for (size_t k = 0; k < idx.size(); ++k) {
    if (!alone[k]) continue;
    FineLine& L = out.lines[idx[k]];
    const Cue& c = film.cues[idx[k]];
    if (busy(c.start - 2, c.end + 2) > kFineBusy) continue;
    const double hi = k + 1 < idx.size() ? out.lines[idx[k + 1]].start : 1e18;
    const int at = run_at(frame(L.end) - 1);
    if (at < 0) continue;
    const Run& r = runs[(size_t)at];
    if (secs(r.b - r.a) > kFineLongest) continue;
    if (secs(r.a) < L.start - 0.3) continue;  // (a voice from before the line: not its own)
    const double voice_end = secs(r.b);
    if (voice_end - L.end > kFineMax) continue;
    // (a voice that goes on into the next line runs into the next person, or is one blur with
    // them: its end says nothing about this line)
    if (voice_end > hi - 0.05) continue;
    const double e = std::min({voice_end + kFineHang, L.end + kFineMax, hi});
    if (e - L.end < kFineMin * 0.5) continue;
    L.end = e;
    if (!L.moved) L.grew = true;
  }
  for (auto& l : out.lines) { out.moved += l.moved ? 1 : 0; out.grew += l.grew ? 1 : 0; }
  return out;
}

void jitter_lines(Subtitle& sub, int seed, double most) {
  if (seed <= 0) return;
  std::mt19937 rng((uint32_t)seed * 7919u + 1u);
  std::uniform_real_distribution<double> u(-most, most);
  // every speech line its own error; then lines that ended up over each other are pushed apart, half
  // each way (not all of it later), until none is: the subtitle stays right on average, as a badly
  // marked one is, and a push can take a line a little past `most`
  std::vector<Cue*> sp;
  for (auto& c : sub.cues) if (c.speech) sp.push_back(&c);
  for (Cue* c : sp) { const double e = u(rng); c->start += e; c->end += e; }
  for (int pass = 0; pass < 200; ++pass) {
    bool apart = true;
    for (size_t i = 0; i + 1 < sp.size(); ++i) {
      const double over = sp[i]->end + 0.04 - sp[i + 1]->start;
      if (over <= 1e-9) continue;
      apart = false;
      sp[i]->start -= over / 2; sp[i]->end -= over / 2;
      sp[i + 1]->start += over / 2; sp[i + 1]->end += over / 2;
    }
    if (apart) break;
  }
  // (none before the film starts)
  for (size_t i = 0; i < sp.size() && sp[i]->start < 0; ++i) {
    const double d = -sp[i]->start;
    sp[i]->start += d; sp[i]->end += d;
    if (i + 1 < sp.size() && sp[i]->end + 0.04 > sp[i + 1]->start) { const double o = sp[i]->end + 0.04 - sp[i + 1]->start; sp[i + 1]->start += o; sp[i + 1]->end += o; }
  }
}

FineScore fine_score(const Subtitle& right, const Subtitle& messed, const Fine& fine) {
  FineScore sc;
  const size_t n = std::min({right.cues.size(), messed.cues.size(), fine.lines.size()});
  for (size_t i = 0; i < n; ++i) {
    if (!right.cues[i].speech) continue;
    const double b = std::fabs(messed.cues[i].start - right.cues[i].start), a = std::fabs(fine.lines[i].start - right.cues[i].start);
    ++sc.lines;
    sc.before += b;
    sc.after += a;
    if (a < b - 0.05) ++sc.better;
    else if (a > b + 0.1) { ++sc.worse; if (a > b + 0.25) ++sc.worse_visible; }
    else ++sc.same;
    sc.worst = std::max(sc.worst, a - b);
    sc.cut_before += messed.cues[i].end < right.cues[i].end - 0.3 ? 1 : 0;
    sc.cut_after += fine.lines[i].end < right.cues[i].end - 0.3 ? 1 : 0;
  }
  if (sc.lines) { sc.before /= (double)sc.lines; sc.after /= (double)sc.lines; }
  return sc;
}

}  // namespace subsync
