#include "sub_sync_plan.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace subsync {

namespace {

using Clock = std::chrono::steady_clock;
double since(Clock::time_point t) { return std::chrono::duration<double>(Clock::now() - t).count(); }

// Each stretch of a cut on its own: its lines (at the ratio found) lined up again, alone. The cut
// is believed only when every stretch is sure of itself and lands where the cut put it.
bool stretches_sure(std::vector<Part>& parts, const Subtitle& sub, const Cuts& cuts, double ratio, double dur) {
  std::vector<size_t> idx;
  for (size_t i = 0; i < sub.cues.size(); ++i) if (sub.cues[i].speech) idx.push_back(i);
  for (auto& st : cuts.stretches) {
    Subtitle piece;
    for (size_t k = st.first; k <= st.last && k < idx.size(); ++k) {
      Cue c = sub.cues[idx[k]];
      c.start *= ratio;
      c.end *= ratio;
      piece.cues.push_back(c);
    }
    if (piece.cues.size() < kMinStretch) return false;
    const Fit f = fit_parts(parts, piece, dur, kRange, false);
    if (!(f.runner_up <= kSure) || std::fabs(f.delay - st.delay) > kRefMatch) return false;
  }
  return true;
}

}  // namespace

Verdict verdict_of(const Fit& fit, bool cuts) {
  if (cuts) return Verdict::Apply;  // (every stretch already sure of itself: stretches_sure)
  if (!(fit.runner_up <= kSure)) return Verdict::Unsure;
  if (!cuts && std::fabs(fit.ratio - 1.0) < 1e-9 && std::fabs(fit.delay) < kRight) return Verdict::Right;
  return Verdict::Apply;
}

Outcome analyse(const Subtitle& sub, const std::vector<subref::Track>& tracks, int own_track, SoundSource& sound,
                const Request& rq) {
  Outcome o;
  if (speech_cues(sub) < 2) return o;
  const double dur = rq.film_seconds > 0 ? rq.film_seconds : sound.duration();
  if (!(dur > 0)) return o;
  o.film_seconds = dur;

  // kParts stretches where `on` has the most starts and stops of speech, each with a detector of
  // its own (they are far apart: nothing to carry from one to the next)
  auto hear_parts = [&](const Subtitle& on, std::vector<Part>& out) {
    const size_t most = (size_t)std::lround(kPartSeconds * kFps);
    for (double s : pick_parts(on, dur, kParts, kPartSeconds, 0.02 * dur, 0.98 * dur, true)) {
      Part p;
      p.start = std::max(0.0, std::min(s, dur - 1));
      SpeechListener ear;
      if (!sound.listen(p.start, kPartSeconds, [&](const int16_t* pcm, size_t n) { ear.feed(pcm, n); })) continue;
      p.speech = std::move(ear.frames());
      if (p.speech.size() > most) p.speech.resize(most);
      if (p.speech.empty()) continue;
      o.heard_seconds += p.speech.size() / (double)kFps;
      out.push_back(std::move(p));
    }
  };
  // the whole film, in pieces one after the other: one detector all along, each piece's answer
  // put where the piece starts (a piece that could not be read stays silent: it weighs nothing)
  auto hear_whole = [&](std::vector<Part>& out) {
    Part p;
    const size_t total = (size_t)std::lround(dur * kFps);
    p.speech.assign(total, 0);
    SpeechListener ear;
    bool any = false;
    for (double t = 0; t < dur; t += kWholePiece) {
      ear.next_stretch();
      ear.frames().clear();
      const double len = std::min(kWholePiece, dur - t);
      if (!sound.listen(t, len, [&](const int16_t* pcm, size_t n) { ear.feed(pcm, n); })) continue;
      const size_t at = std::min(total, (size_t)std::lround(t * kFps));
      const size_t k = std::min({ear.frames().size(), total - at, (size_t)std::lround(len * kFps)});
      std::copy(ear.frames().begin(), ear.frames().begin() + (long)k, p.speech.begin() + (long)at);
      o.heard_seconds += k / (double)kFps;
      any = any || k > 0;
    }
    if (any) { o.speech = p.speech; out.push_back(std::move(p)); }
  };
  auto hear = [&](const Subtitle& on, std::vector<Part>& out) {
    const auto t0 = Clock::now();
    if (rq.whole) hear_whole(out); else hear_parts(on, out);
    o.t_sound += since(t0);
    o.parts = out.size();
    return !out.empty();
  };

  // the reference: a track of the film when there is a good one and the sound does not say
  // surely otherwise; else the sound
  std::vector<Part> parts;
  Subtitle ref;
  bool use_ref = false;
  const int r = rq.use_tracks ? subref::best_reference(tracks, own_track) : -1;
  if (r >= 0) {
    ref = subref::as_subtitle(tracks[(size_t)r]);
    if (speech_cues(ref) >= 2) {
      o.ref_track = r;
      std::vector<Part> heard;
      if (hear(ref, heard)) {
        const auto t1 = Clock::now();
        const Fit rf = fit_parts(heard, ref, dur, kRange, true);
        o.t_fit += since(t1);
        o.ref_delay = rf.delay;
        o.ref_runner_up = rf.runner_up;
        const bool sure = rf.runner_up <= kSure;
        const bool matches = sure && std::fabs(rf.delay) <= kRefMatch && std::fabs(rf.ratio - 1.0) < 1e-9;
        o.ref_check = matches ? RefCheck::Matches : sure ? RefCheck::Differs : RefCheck::Unsure;
      } else {
        o.ref_check = RefCheck::Unsure;  // (the sound could not be read: the track stays)
      }
      if (o.ref_check == RefCheck::Differs) parts = std::move(heard);  // (already heard: the subtitle goes by them)
      else use_ref = true;
    }
  }
  if (use_ref) {
    // the track's lines weighed like the sound's speech: each frame minus the 3 s around it, so
    // that long runs of near-continuous lines weigh nothing and the starts and stops carry the fit
    Part p;
    p.speech = line_frames(ref, 1.0, (size_t)std::lround(dur * kFps));
    p.evidence = speech_evidence(p.speech);
    parts.clear();
    parts.push_back(std::move(p));
    o.by_track = true;
  } else if (parts.empty() && !hear(sub, parts)) {
    return o;  // (Failed: the sound could not be read)
  }

  const auto t2 = Clock::now();
  o.fit = fit_parts(parts, sub, dur, kRange, true);
  // cuts: by a track (every line has its place) or by the whole film's sound; never from a few
  // stretches, where the lines outside them say nothing where they are and can be pulled to
  // wherever they happen to fit (a 25-minute made-up film: 21 lines moved 535 s, see the test).
  // Looked for even when one delay is not sure (a cut in the middle splits the film between two
  // delays), and believed only when every stretch is sure of itself (stretches_sure)
  if (rq.cuts && (o.by_track || rq.whole)) {
    Cuts c = find_cuts(parts, sub, o.fit.ratio, o.fit.delay, dur, kRange, kPenalty, o.by_track ? 0.f : kSoundCutZ);
    if (c.stretches.size() > 1 && stretches_sure(parts, sub, c, o.fit.ratio, dur)) o.cuts = std::move(c);
  }
  o.t_fit += since(t2);
  o.verdict = verdict_of(o.fit, o.has_cuts());
  return o;
}

Fine fine_pass(const Subtitle& sub, Outcome& o) {
  o.fine_moved = o.fine_grew = 0;
  if (o.speech.empty() || !(o.verdict == Verdict::Apply || o.verdict == Verdict::Right)) return {};
  // where the lines are once the subtitle is set: already right, as they are (the app sets no delay)
  const bool right = o.verdict == Verdict::Right;
  const Subtitle film = right ? sub : at_film_times(sub, o.fit.ratio, o.has_cuts() ? o.cuts : Cuts{}, o.fit.delay);
  Fine f = fine_tune(film, o.speech);
  o.fine_moved = f.moved;
  o.fine_grew = f.grew;
  return f;
}

Allowance allowance(const DeviceTier& device, Place place, bool saving_battery, bool asked, bool on_battery) {
  Allowance a;
  const bool able = device.sub_sync() && !saving_battery;
  a.whole = place == Place::ThisPc && able && device.sub_sync_whole() && !on_battery;
  // (24/11, Biel: the short stretches on their own on an external drive and in OneDrive too: they
  // read about a tenth of the file, which is being read to play it anyway; never over the network,
  // where it would share the line with the film)
  a.stretches = (able && place != Place::Network) || asked;
  return a;
}

const char* verdict_name(Verdict v) {
  switch (v) {
    case Verdict::Apply: return "apply";
    case Verdict::Right: return "right";
    case Verdict::Unsure: return "unsure";
    case Verdict::Failed: return "failed";
  }
  return "failed";
}

const char* ref_check_name(RefCheck c) {
  switch (c) {
    case RefCheck::None: return "none";
    case RefCheck::Matches: return "matches";
    case RefCheck::Differs: return "differs";
    case RefCheck::Unsure: return "unsure";
  }
  return "none";
}

std::string encode(const Outcome& o) {
  std::string s = "cue-sub-sync 1\n";
  char b[256];
  auto line = [&](const char* fmt, auto... v) { std::snprintf(b, sizeof b, fmt, v...); s += b; s += '\n'; };
  line("verdict=%s", verdict_name(o.verdict));
  line("by=%s", o.by_track ? "track" : "sound");
  line("ref_track=%d", o.ref_track);
  line("ref_check=%s", ref_check_name(o.ref_check));
  line("ref_delay=%.3f", o.ref_delay);
  line("ref_runner_up=%.4f", (double)o.ref_runner_up);
  line("delay=%.3f", o.fit.delay);
  line("ratio=%.9f", o.fit.ratio);
  line("ratio_name=%s", ratio_name(o.fit.ratio).c_str());
  line("z=%.2f", (double)o.fit.z);
  line("runner_up=%.4f", (double)o.fit.runner_up);
  line("speech_in_lines=%.4f", o.fit.speech_in_lines);
  line("lines_on_speech=%.4f", o.fit.lines_on_speech);
  line("film=%.3f", o.film_seconds);
  line("heard=%.1f", o.heard_seconds);
  line("parts=%zu", o.parts);
  line("t_sound=%.3f", o.t_sound);
  line("t_fit=%.3f", o.t_fit);
  if (o.has_fine()) line("fine=%zu,%zu", o.fine_moved, o.fine_grew);
  if (o.has_cuts())
    for (auto& st : o.cuts.stretches) line("stretch=%.3f,%.3f,%zu,%zu", st.film_from, st.delay, st.first, st.last);
  for (size_t i = 0; i < o.fit.part_delay.size() && i < o.fit.part_z.size(); ++i)
    line("part=%.3f,%.2f", o.fit.part_delay[i], (double)o.fit.part_z[i]);
  return s;
}

bool decode(const std::string& text, Outcome& o) {
  o = Outcome{};
  if (text.size() > (1u << 20) || text.rfind("cue-sub-sync 1\n", 0) != 0) return false;
  bool verdict = false, delay = false, ratio = false;
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    const std::string l = text.substr(at, end - at);
    at = end + 1;
    const size_t eq = l.find('=');
    if (eq == std::string::npos) continue;
    const std::string k = l.substr(0, eq), v = l.substr(eq + 1);
    // (strtod, the whole value: Windows' own C library reads "nan" or "1.#QNAN" as a number)
    char* stop = nullptr;
    double num = std::strtod(v.c_str(), &stop);
    const bool whole = !v.empty() && stop && *stop == 0 && std::isfinite(num);
    if (!whole) num = 0;
    if (k == "verdict") {
      for (Verdict x : {Verdict::Apply, Verdict::Right, Verdict::Unsure, Verdict::Failed})
        if (v == verdict_name(x)) { o.verdict = x; verdict = true; }
    } else if (k == "by") o.by_track = v == "track";
    else if (k == "ref_track") o.ref_track = std::atoi(v.c_str());
    else if (k == "ref_check") {
      for (RefCheck x : {RefCheck::None, RefCheck::Matches, RefCheck::Differs, RefCheck::Unsure})
        if (v == ref_check_name(x)) o.ref_check = x;
    } else if (k == "ref_delay") o.ref_delay = num;
    else if (k == "ref_runner_up") o.ref_runner_up = (float)num;
    else if (k == "delay") { o.fit.delay = num; delay = whole; }
    else if (k == "ratio") { o.fit.ratio = num; ratio = whole && num > 0.5 && num < 2; }
    else if (k == "z") o.fit.z = (float)num;
    else if (k == "runner_up") o.fit.runner_up = (float)num;
    else if (k == "speech_in_lines") o.fit.speech_in_lines = num;
    else if (k == "lines_on_speech") o.fit.lines_on_speech = num;
    else if (k == "film") o.film_seconds = num;
    else if (k == "heard") o.heard_seconds = num;
    else if (k == "parts") o.parts = (size_t)std::max(0.0, num);
    else if (k == "t_sound") o.t_sound = num;
    else if (k == "t_fit") o.t_fit = num;
    else if (k == "stretch" && o.cuts.stretches.size() < 10000) {
      Stretch st;
      unsigned long long a = 0, b = 0;
      if (std::sscanf(v.c_str(), "%lf,%lf,%llu,%llu", &st.film_from, &st.delay, &a, &b) == 4) {
        st.first = (size_t)a;
        st.last = (size_t)b;
        o.cuts.stretches.push_back(st);
      }
    } else if (k == "fine") {
      unsigned long long a = 0, b = 0;
      if (std::sscanf(v.c_str(), "%llu,%llu", &a, &b) == 2 && a < 1000000 && b < 1000000) { o.fine_moved = (size_t)a; o.fine_grew = (size_t)b; }
    } else if (k == "part" && o.fit.part_delay.size() < 10000) {
      double d = 0, z = 0;
      if (std::sscanf(v.c_str(), "%lf,%lf", &d, &z) == 2) { o.fit.part_delay.push_back(d); o.fit.part_z.push_back((float)z); }
    }
  }
  if (!verdict) return false;
  if (o.verdict == Verdict::Failed) return true;
  // (an answer that changes the film needs its numbers)
  return delay && ratio && std::fabs(o.fit.delay) <= kRange + 1;
}

}  // namespace subsync
