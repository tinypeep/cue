// Subtitle sync, the fine pass (1.4.2, "ajuste fino por fala"). A made-up film with a voice-like
// sound where its lines are spoken; the right subtitle, then the same one marked line by line badly
// (every line off by up to 1 s). In the app a line that goes while its voice goes on waits for it
// (up to 1 s, never over the next line, only with a clear voice, never shorter); the starts are
// moved only when asked (measured here, not in the app: ANDAMENTO.md section 22). Also: loud music (nothing moves), two speakers at once and [music] lines left
// alone, the end that waits for the voice, the copy with the lines moved, and the whole analysis
// (fine_pass after the whole film; nothing from a few stretches).
#include "../src/core/sub_fine.h"
#include "../src/core/sub_sync_plan.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

using namespace subsync;

static constexpr double kPi = 3.14159265358979323846;

struct Voice { double a, b; };

// A voice-like buzz (harmonics of a pitch weighed by three formants) in syllables, where `voices`
// are, over a hum and soft noise; `music` > 0 adds a loud voice-band chord all along.
static std::vector<int16_t> made_up_sound(const std::vector<Voice>& voices, double seconds, double music, uint32_t seed) {
  std::vector<int16_t> pcm((size_t)(seconds * kRate));
  std::mt19937 rng(seed);
  std::uniform_real_distribution<double> noise(-150, 150);
  std::vector<double> m(pcm.size(), 0);
  for (size_t i = 0; i < pcm.size(); ++i) {
    const double t = (double)i / kRate;
    m[i] = 250 * std::sin(2 * kPi * 60 * t) + noise(rng);
    if (music > 0)
      for (double f : {220.0, 277.0, 330.0, 440.0, 660.0, 880.0})
        m[i] += music * std::sin(2 * kPi * f * t) * (0.6 + 0.4 * std::sin(2 * kPi * t * 3.1 + f));
  }
  std::uniform_real_distribution<double> pitch(110, 230);
  for (const Voice& v : voices) {
    const double f0 = pitch(rng);
    for (size_t i = (size_t)(v.a * kRate); i < pcm.size() && i < v.b * kRate; ++i) {
      const double t = (double)i / kRate;
      double x = 0;
      for (int h = 1; h * f0 < 3800; ++h) {
        const double f = h * f0;
        const double w = std::exp(-std::pow((f - 700) / 250, 2)) + 0.6 * std::exp(-std::pow((f - 1200) / 300, 2)) +
                         0.3 * std::exp(-std::pow((f - 2500) / 400, 2)) + 0.05;
        x += w * std::sin(2 * kPi * f * t);
      }
      m[i] += 3500 * (0.55 + 0.45 * std::sin(2 * kPi * 4.3 * (t - v.a) - kPi / 2)) * x;
    }
  }
  for (size_t i = 0; i < pcm.size(); ++i) pcm[i] = (int16_t)std::clamp(m[i], -32767.0, 32767.0);
  return pcm;
}

// A talkative scene: lines of 0.4 to 3.5 s of voice, the next one 0.15 to 6 s later (one person
// answering the other right away, or a pause); now and then one sentence over two lines (the
// voice goes on). The subtitle as a subtitler marks it: 0.1 s before the voice, 0.25 s after.
static void made_up_scene(uint32_t seed, double seconds, std::vector<Voice>& voices, Subtitle& sub) {
  std::mt19937 rng(seed);
  std::uniform_real_distribution<double> u(0, 1);
  double t = 3;
  voices.clear();
  sub = {};
  sub.format = SubFormat::Srt;
  while (t < seconds - 8) {
    const double len = 0.4 + 3.1 * u(rng) * u(rng) + 0.3 * u(rng);
    voices.push_back({t, t + len});
    if (u(rng) < 0.12) {  // (the same sentence goes on in the next line, after a short breath)
      const double b = t + len + 0.06;
      voices.back().b = b + 0.8 + 1.5 * u(rng);  // (one voice, said as one)
      Cue c1, c2;
      c1.start = t - 0.1; c1.end = b; c1.text = "first half,";
      c2.start = b + 0.04; c2.end = voices.back().b + 0.25; c2.text = "second half.";
      for (Cue* c : {&c1, &c2}) { c->raw_index = sub.cues.size(); sub.cues.push_back(*c); }
      t = voices.back().b;
    } else {
      Cue c;
      c.start = t - 0.1;
      c.end = t + len + 0.25;
      c.text = "line";
      c.raw_index = sub.cues.size();
      sub.cues.push_back(c);
      t += len;
    }
    const double r = u(rng);
    t += r < 0.35 ? 0.15 + 0.45 * u(rng) : r < 0.85 ? 0.6 + 2.4 * u(rng) : 3 + 6 * u(rng);
  }
  // (no line over the next one: the 0.25 s after a voice stops where the next line starts)
  for (size_t i = 0; i + 1 < sub.cues.size(); ++i)
    sub.cues[i].end = std::min(sub.cues[i].end, sub.cues[i + 1].start - 0.04);
}

static std::vector<uint8_t> heard(const std::vector<int16_t>& pcm) {
  SpeechListener ear;
  for (size_t at = 0; at < pcm.size(); at += 4093) ear.feed(pcm.data() + at, std::min<size_t>(4093, pcm.size() - at));
  return ear.frames();
}

// The rules, checked on every line of a pass.
static void rules_hold(const Subtitle& before, const Fine& f) {
  assert(f.lines.size() == before.cues.size());
  for (size_t i = 0; i < before.cues.size(); ++i) {
    const Cue& c = before.cues[i];
    const FineLine& l = f.lines[i];
    assert(l.end - l.start >= c.end - c.start - 1e-9);           // never shorter
    assert(std::fabs(l.start - c.start) <= kFineMax + 1e-9);      // at most 1 s
    assert(l.end - c.end <= 2 * kFineMax + kFineHang + 1e-9);     // (moved 1 s, then grew up to 1 s more)
    if (!c.speech) assert(l.start == c.start && l.end == c.end);  // not speech: as it was
    if (i + 1 < before.cues.size() && !(c.end > before.cues[i + 1].start))
      assert(l.end <= f.lines[i + 1].start + 1e-9);               // never over the next line
  }
}

int main() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);

  // ── marked line by line badly: in the app only the ends wait for the voice (no start moves, so
  // none can get worse); the starts, measured only (fine_tune(..., true)), for the record ──
  size_t all_lines = 0, all_grew = 0, cut_before = 0, cut_after = 0;
  size_t r_lines = 0, r_better = 0, r_moved = 0;
  double r_before = 0, r_after = 0, r_worst = -1;
  for (uint32_t film = 1; film <= 3; ++film) {
    std::vector<Voice> voices;
    Subtitle right;
    made_up_scene(film * 101, 360, voices, right);
    const auto speech = heard(made_up_sound(voices, 360, 0, film));
    // the right subtitle: starts as they are, even when asked (its lines keep to their voices)
    for (bool starts : {false, true}) {
      const Fine f = fine_tune(right, speech, starts);
      rules_hold(right, f);
      assert(f.moved == 0 && f.spread < kFineMessy);
      for (size_t i = 0; i < right.cues.size(); ++i) assert(f.lines[i].start == right.cues[i].start);
    }
    for (int seed = 1; seed <= 6; ++seed) {
      Subtitle messed = right;
      jitter_lines(messed, seed, kFineMax);
      for (size_t i = 1; i < messed.cues.size(); ++i) assert(messed.cues[i].start >= messed.cues[i - 1].end);
      // the app's: every start as it was, only ends that grew
      const Fine f = fine_tune(messed, speech);
      rules_hold(messed, f);
      assert(f.moved == 0);
      for (size_t i = 0; i < messed.cues.size(); ++i) {
        assert(f.lines[i].start == messed.cues[i].start);
        if (f.lines[i].grew) assert(f.lines[i].end > messed.cues[i].end && f.lines[i].end - messed.cues[i].end <= kFineMax + 1e-9);
      }
      const FineScore sc = fine_score(right, messed, f);
      assert(sc.worse == 0 && sc.better == 0);
      all_lines += sc.lines; all_grew += f.grew; cut_before += sc.cut_before; cut_after += sc.cut_after;
      // the starts, measured
      const Fine g = fine_tune(messed, speech, true);
      rules_hold(messed, g);
      const FineScore sg = fine_score(right, messed, g);
      r_lines += sg.lines; r_better += sg.better; r_moved += g.moved;
      r_before += sg.before * sg.lines; r_after += sg.after * sg.lines;
      r_worst = std::max(r_worst, sg.worst);
    }
  }
  std::printf("ajuste fino (o fim), %zu falas bagunçadas: %zu esticadas, cortando a voz %zu -> %zu\n", all_lines, all_grew,
              cut_before, cut_after);
  std::printf("  (só medido, os começos: %zu movidas, %zu melhores, piora máxima %.2f s, erro médio %.2f -> %.2f s)\n", r_moved,
              r_better, r_worst, r_before / r_lines, r_after / r_lines);
  assert(cut_after * 2 <= cut_before);  // (the end that waits for the voice)
  assert(r_after < r_before);

  // ── loud music all along: the voice is not clear, nothing moves ──
  {
    std::vector<Voice> voices;
    Subtitle right;
    made_up_scene(77, 240, voices, right);
    std::vector<Voice> wall = {{0, 240}};  // (the detector hears "speech" everywhere)
    const auto speech = heard(made_up_sound(wall, 240, 0, 7));
    Subtitle messed = right;
    jitter_lines(messed, 3, kFineMax);
    const Fine f = fine_tune(messed, speech);
    rules_hold(messed, f);
    std::printf("música alta o tempo todo: %zu movidas, %zu esticadas\n", f.moved, f.grew);
    assert(f.moved == 0 && f.grew == 0 && f.clear == 0);
  }

  // ── one line, by hand: late inside its voice, early before it, the end waiting ──
  {
    Subtitle s;
    s.format = SubFormat::Srt;
    auto add = [&](double a, double b, const char* t, bool speech = true) {
      Cue c; c.start = a; c.end = b; c.text = t; c.speech = speech; c.raw_index = s.cues.size(); s.cues.push_back(c);
    };
    // voices: 10-12, 20-21, 30-31.5, 40-42.5, 50-51 and 51.2-53 (two speakers at once), 60-61
    const std::vector<Voice> v = {{10, 12}, {20, 21}, {30, 31.5}, {40, 42.5}, {50, 51}, {51.1, 53}, {60, 61}};
    const auto speech = heard(made_up_sound(v, 80, 0, 9));
    add(10.5, 12.5, "late by 0.5 s, shown while the person already talks");
    add(19.4, 20.5, "early by 0.6 s, in silence: waits for the voice (and grows to its end)");
    add(29.95, 31.0, "on time, gone while the person talks: stays until the voice ends");
    add(41.5, 43.0, "late by 1.5 s: too far, left alone");
    add(49.9, 52.0, "two speakers shown together:");
    add(51.0, 53.2, "both left alone");
    add(60.2, 60.7, "[music]", false);
    const Fine f = fine_tune(s, speech);
    rules_hold(s, f);
    for (size_t i = 0; i < s.cues.size(); ++i)
      std::printf("  %5.2f-%5.2f -> %5.2f-%5.2f %s\n", s.cues[i].start, s.cues[i].end, f.lines[i].start, f.lines[i].end, s.cues[i].text.c_str());
    // starts as they are (and asked for: too few lines to tell the film's habit from a bad line)
    for (size_t i = 0; i < s.cues.size(); ++i) assert(!f.lines[i].moved && f.lines[i].start == s.cues[i].start);
    assert(fine_tune(s, speech, true).moved == 0);
    // the end that waits: gone while the voice goes on to 31.5, stays until it ends
    assert(f.lines[2].grew && f.lines[2].end >= 31.5 && f.lines[2].end <= 31.5 + kFineHang + 0.1);
    // the late one shown inside its voice: that voice ends before the line does, nothing to wait for
    assert(!f.lines[0].grew);
    assert(!f.lines[3].grew);
    assert(f.lines[4].end == 52.0 && f.lines[5].end == 53.2);  // (two speakers at once: as they are)
    assert(f.lines[6].start == 60.2 && f.lines[6].end == 60.7);  // ([music])
    // never over the next line: the voice going on to 12, the next line at 12.1 (the voice runs
    // into it: no wait at all), and at 12.6 (it waits, up to the voice's end and a little)
    Subtitle t = s;
    t.cues.resize(2);
    t.cues[0].start = 10.0; t.cues[0].end = 11.5;
    t.cues[1].start = 12.1; t.cues[1].end = 12.4;
    const Fine h = fine_tune(t, speech);
    rules_hold(t, h);
    assert(h.lines[0].end <= h.lines[1].start + 1e-9);
    t.cues[1].start = 12.6; t.cues[1].end = 13.4;
    const Fine k = fine_tune(t, speech);
    rules_hold(t, k);
    assert(k.lines[0].grew && k.lines[0].end >= 12.0 && k.lines[0].end <= 12.6);
  }

  // ── the copy with the lines moved: SRT keeps its words, ASS its header, styles and fields ──
  {
    Subtitle srt;
    assert(parse_subtitle("1\r\n00:00:01,000 --> 00:00:02,000\r\nOne,\r\ntwo\r\n\r\n2\r\n00:00:03,000 --> 00:00:04,500\r\nThree\r\n", srt));
    const std::string c = retimed_copy(srt, {1.25, 3.0}, {2.5, 4.5});
    assert(c == "1\r\n00:00:01,250 --> 00:00:02,500\r\nOne,\r\ntwo\r\n\r\n2\r\n00:00:03,000 --> 00:00:04,500\r\nThree\r\n\r\n");
    // corrected_copy is retimed_copy at a*t + b (as before 1.4.2 section 21)
    Cuts one;
    one.stretches.push_back({0, 1, 2.0, 0});
    assert(corrected_copy(srt, 1.0, one) == retimed_copy(srt, {3.0, 5.0}, {4.0, 6.5}));
    Subtitle ass;
    const std::string doc =
        "[Script Info]\r\nScriptType: v4.00+\r\n\r\n[V4+ Styles]\r\nFormat: Name, Fontname\r\nStyle: Default,Arial\r\n\r\n"
        "[Events]\r\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\r\n"
        "Dialogue: 0,0:00:01.00,0:00:02.00,Default,Ann,0,0,0,,Hello, {\\i1}you{\\i0}\r\n";
    assert(parse_subtitle(doc, ass) && ass.cues.size() == 1);
    const std::string a = retimed_copy(ass, {0.5}, {2.25});
    assert(a.find("Style: Default,Arial") != std::string::npos);
    assert(a.find("Dialogue: 0,0:00:00.50,0:00:02.25,Default,Ann,0,0,0,,Hello, {\\i1}you{\\i0}") != std::string::npos);
  }

  // ── in the analysis: after the whole film only, at film time, written in the answer ──
  {
    std::vector<Voice> voices;
    Subtitle right;
    made_up_scene(5, 600, voices, right);
    const auto pcm = made_up_sound(voices, 600, 0, 5);
    class Sound final : public SoundSource {
     public:
      explicit Sound(const std::vector<int16_t>& p) : p_(p) {}
      double duration() override { return p_.size() / (double)kRate; }
      bool listen(double start, double seconds, const std::function<void(const int16_t*, size_t)>& hear) override {
        const size_t a = (size_t)(start * kRate), b = std::min(p_.size(), (size_t)((start + seconds) * kRate));
        if (a >= b) return false;
        for (size_t at = a; at < b; at += 4093) hear(p_.data() + at, std::min<size_t>(4093, b - at));
        return true;
      }
     private:
      const std::vector<int16_t>& p_;
    } sound(pcm);
    Subtitle messed = right;
    jitter_lines(messed, 2, kFineMax);
    // 2 s late as a whole on top: set by the delay, then each line on its voice
    for (auto& c : messed.cues) { c.start += 2; c.end += 2; }
    Request rq;
    rq.whole = true;
    Outcome o = analyse(messed, {}, -1, sound, rq);
    std::printf("  (%s %+.2f, segundo lugar %.2f)\n", verdict_name(o.verdict), o.fit.delay, o.fit.runner_up);
    assert(o.verdict == Verdict::Apply && std::fabs(o.fit.delay + 2) < 0.4);  // (the lines are off one by one: the best single delay is near -2)
    assert(o.speech.size() == (size_t)std::lround(600 * kFps));
    const Fine f = fine_pass(messed, o);
    std::printf("filme inteiro, atrasada 2 s e bagunçada: atraso %+.2f, %zu falas esticadas\n", o.fit.delay, o.fine_grew);
    assert(o.has_fine() && o.fine_moved == 0 && o.fine_grew == f.grew && f.lines.size() == messed.cues.size());
    Subtitle back = messed;  // (at film time, to score)
    for (auto& c : back.cues) { c.start += o.fit.delay; c.end += o.fit.delay; }
    for (size_t i = 0; i < back.cues.size(); ++i) assert(std::fabs(f.lines[i].start - back.cues[i].start) < 1e-9);
    const FineScore sc = fine_score(right, back, f);
    assert(sc.worse == 0 && sc.cut_after < sc.cut_before);
    // the answer carries the counts, and reads back
    Outcome r;
    assert(decode(encode(o), r) && r.fine_moved == o.fine_moved && r.fine_grew == o.fine_grew && r.speech.empty());
    // a few stretches: nothing heard of most lines, no fine pass
    Outcome q = analyse(messed, {}, -1, sound, Request{});
    assert(q.speech.empty());
    const Fine none = fine_pass(messed, q);
    assert(none.lines.empty() && !q.has_fine());
    // not sure: no fine pass either
    Outcome u = o;
    u.verdict = Verdict::Unsure;
    assert(fine_pass(messed, u).lines.empty() && !u.has_fine());
    // a broken count is not read
    Outcome z;
    assert(decode("cue-sub-sync 1\nverdict=right\ndelay=0\nratio=1\nfine=x,2\n", z) && z.fine_moved == 0 && z.fine_grew == 0);
  }

  // ── the jitter for measuring: the same seed, the same errors; 0 leaves it as it is ──
  {
    std::vector<Voice> voices;
    Subtitle s;
    made_up_scene(3, 120, voices, s);
    Subtitle a = s, b = s, c = s;
    jitter_lines(a, 4, 1.0);
    jitter_lines(b, 4, 1.0);
    jitter_lines(c, 0, 1.0);
    for (size_t i = 0; i < s.cues.size(); ++i) {
      assert(a.cues[i].start == b.cues[i].start && c.cues[i].start == s.cues[i].start);
      assert(std::fabs((a.cues[i].end - a.cues[i].start) - (s.cues[i].end - s.cues[i].start)) < 1e-9);
    }
  }
  std::puts("sub_fine_test: ok");
  return 0;
}
