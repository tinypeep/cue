#pragma once
// The room's light (the halo's 26 zones), 27/11: one engine for every change, in the manner of a spring.
// The colours are sampled a little over a second apart (more on a heavy file), never more often, and each
// sample arrives just before its frame. Two kinds of change:
//  - a moving shot (the sample is about where the light was heading): a follower that keeps the pace of
//    the change. It carries on in the direction the colours were going until the next sample, so a pan is
//    tracked with the film (measured on a panning film: 0.17 s behind, where the flow of 17/11 was a whole
//    sample, 1.6 s, behind);
//  - a new shot (the sample is far from where the light was heading, kCutMiss): a critically damped spring,
//    no bounce, that starts with the momentum the light had (a cut in the middle of another never stops or
//    starts over) and blooms from the two places of the edge that changed most, meeting between them in
//    kBloom. With reduced motion the whole halo changes at once.
// Between two colours the hue turns along the arc while they are near (up to 60 degrees), keeping their
// colourfulness; far apart (90 degrees and more) the light goes straight in OKLab, as WebKit's color-mix:
// it is neutral for a moment but never shows a colour that is in neither shot (the arc took green to pink
// by orange and red, and orange to blue by a pale pink). The bloom keeps that moment short.
// No sample more than before; a tick costs ~3 us for the 26 zones (the four-stage breath of 17/11: ~8 us).
#include <algorithm>
#include <cmath>

#include "../ui/atmosphere.h"

class LightFlow {
 public:
  static constexpr int kZones = FrameColors::kZones;
  static constexpr double kCutMiss = 0.22;   // OKLab, mean of the zones: this far from where the light was heading, a new shot
  static constexpr double kFollow = 2.6;     // the follower (rad/s): a change in a moving shot, 10 to 90% in ~1.3 s
  static constexpr double kResponse = 1.5;   // a new shot's spring, its period (s): half way in ~0.4 s, 90% in ~0.9 s
  static constexpr double kBloom = 0.35;     // s: from where the picture changed most to the farthest stretch
  static constexpr double kLook = 0.2;       // film s: a new shot starts this much before its frame (LightTiming::kPreroll)
  static constexpr double kEase = 0.1;       // s: what the springs chase comes in over this, never at once: a change
                                             // starts with no jolt (a spring let go toward a jump starts at its
                                             // hardest pull: 4 then 8 levels in the first two frames, 27/11)
  static constexpr double kHandOver = 0.92;  // a new shot's spring hands the light to the follower this far on
  static constexpr double kCarry = 1.0;      // the pace is carried on for at most this many sample intervals
  static constexpr double kCarryShare = 0.75;  // ... at three quarters of it: when a pan stops, the light goes on
                                               // until the next sample says so (measured: 10 levels past the stop at
                                               // the full pace, ~7 at 3/4; and ~3 levels behind while it pans)

  void reset() { n_ = 0; cut_ = false; last_now_ = -1; }
  bool ready() const { return n_ > 0; }
  // true when the last sample started it over (a new file, a seek, a step while paused)
  bool jumped() const { return jumped_; }
  // false: reduced motion (the halo changes all at once, no bloom)
  void set_motion(bool on) { motion_ = on; }

  // a sample for film time `t` arrived while the film is at `now`; `every`: film seconds until the next one
  void add(const Rgb* zone, const double* light, double t, double now, bool paused, double every) {
    V4 nw[kZones];
    for (int z = 0; z < kZones; ++z) { const Lab l = to_oklab(zone[z]); nw[z] = {l.L, l.a, l.b, light[z]}; }
    every_ = std::max(0.3, every);
    if (n_ == 0) {
      for (int z = 0; z < kZones; ++z) { s_[z] = sp_[z] = x_[z] = pf_[z] = nw[z]; g_[z] = v_[z] = raw_[z] = {}; }
      ts_ = tsp_ = t; n_ = 1; jumped_ = true; cut_ = false;
      return;
    }
    // the film moved away from the flow (a seek, a step while paused): a new start from what is shown
    const bool jump = paused || t < ts_ - 0.01 || t < now - 1.0 || t > now + 30;
    double miss = 0;
    for (int z = 0; z < kZones; ++z) {
      const V4 p = predict(z, t);
      miss += std::hypot(nw[z].L - p.L, nw[z].a - p.a, nw[z].b - p.b);
    }
    miss /= kZones;
    for (int z = 0; z < kZones; ++z) { sp_[z] = jump ? nw[z] : s_[z]; s_[z] = nw[z]; }
    tsp_ = jump ? t : ts_; ts_ = t;
    jumped_ = jump;
    // a new shot; or any sample while the light is still on its way to one: it turns from where it is, with
    // its momentum (no bloom again: it is already moving)
    if (jump || miss >= kCutMiss || cut_) {
      for (int z = 0; z < kZones; ++z) g_[z] = raw_[z] = {};
      const bool turning = cut_ && !jump;
      begin_cut(nw, jump || turning ? now : std::max(now, t - kLook), !turning);
      return;
    }
    // the pace: only as far as the last two steps agree (a change after a still shot is a step, not the start
    // of a pan; a pan that slows is followed down), and never carried further than the last step
    const double span = std::max(0.3, ts_ - tsp_);
    carry_ = std::min(kCarry * every_, span);
    for (int z = 0; z < kZones; ++z) {
      const V4 gn{(s_[z].L - sp_[z].L) / span, (s_[z].a - sp_[z].a) / span, (s_[z].b - sp_[z].b) / span, (s_[z].k - sp_[z].k) / span};
      // (the same way within ~45 degrees counts in full, a pan bending as it goes; up to twice as fast too. A
      // change after a still shot, or turning back, is not carried)
      const double n1 = std::sqrt(gn.L * gn.L + gn.a * gn.a + gn.b * gn.b + gn.k * gn.k);
      const double n0 = std::sqrt(raw_[z].L * raw_[z].L + raw_[z].a * raw_[z].a + raw_[z].b * raw_[z].b + raw_[z].k * raw_[z].k);
      const double cosine = n1 < 1e-4 || n0 < 1e-4 ? 0.0 : (gn.L * raw_[z].L + gn.a * raw_[z].a + gn.b * raw_[z].b + gn.k * raw_[z].k) / (n1 * n0);
      const double agree = n1 < 1e-4 ? 0.0 : std::clamp(cosine / 0.7, 0.0, 1.0) * std::min(1.0, 2 * n0 / n1);
      g_[z] = {gn.L * agree, gn.a * agree, gn.b * agree, gn.k * agree};
      raw_[z] = gn;
    }
  }

  // the light while the film is at `now`, `dt` seconds after the last step; true while it still moves
  bool step(double now, double dt, Rgb* zone, double* light) {
    if (n_ == 0) {
      for (int z = 0; z < kZones; ++z) { zone[z] = {}; light[z] = 0; }
      return false;
    }
    dt = std::clamp(dt, 0.0, 0.25);
    // the film's pace against the clock (paused 0, faster at 2x): the follower is fed the change per second shown
    const double rate = dt > 0 && last_now_ >= 0 ? std::clamp((now - last_now_) / dt, 0.0, 4.0) : 1.0;
    last_now_ = now;
    if (cut_ && !begun_ && (now >= begin_ - 1e-9 || now < begin_ - 2.0)) begun_ = true;
    if (cut_ && begun_) elapsed_ += dt;
    const int sub = std::max(1, (int)std::ceil(dt * 60));  // (a long tick in steps of 1/60 s at most)
    const double h = dt / sub, ease = 1 - std::exp(-h / kEase);
    bool moving = false, still_cut = false;
    for (int z = 0; z < kZones; ++z) {
      const V4 p = predict(z, now), pace = carried(z, now, rate);
      const V4 before = x_[z];
      if (cut_) {
        if (begun_ && elapsed_ > delay_[z]) {
          const double w = 2 * kPi / kResponse;
          for (int i = 0; i < sub; ++i) {
            goal_[z] += (1 - goal_[z]) * ease;
            pv_[z] += (w * w * (goal_[z] - p_[z]) - 2 * w * pv_[z]) * h;
            p_[z] += pv_[z] * h;
          }
        }
        if (p_[z] < kHandOver) still_cut = true;
        x_[z] = mix(from_[z], p, std::clamp(p_[z], 0.0, 1.0));
        if (dt > 0) v_[z] = {(x_[z].L - before.L) / dt, (x_[z].a - before.a) / dt, (x_[z].b - before.b) / dt, (x_[z].k - before.k) / dt};
        pf_[z] = x_[z];  // (the follower takes it from here, at the hand-over)
        moving = true;
      } else {
        // critically damped, with the pace fed forward (a pan is tracked, not chased)
        double* xs[4] = {&x_[z].L, &x_[z].a, &x_[z].b, &x_[z].k};
        double* vs[4] = {&v_[z].L, &v_[z].a, &v_[z].b, &v_[z].k};
        double* fs[4] = {&pf_[z].L, &pf_[z].a, &pf_[z].b, &pf_[z].k};
        const double ps[4] = {p.L, p.a, p.b, p.k}, pv[4] = {pace.L, pace.a, pace.b, pace.k};
        bool rest = true;
        for (int c = 0; c < 4; ++c) {
          for (int i = 0; i < sub; ++i) {
            *fs[c] += (ps[c] - *fs[c]) * ease;  // (what it chases comes in softly: no jolt when a sample lands)
            *vs[c] += (kFollow * kFollow * (*fs[c] - *xs[c]) + 2 * kFollow * (pv[c] - *vs[c])) * h;
            *xs[c] += *vs[c] * h;
          }
          if (std::fabs(ps[c] - *xs[c]) > 0.0004 || std::fabs(*vs[c]) > 0.002 || pv[c] != 0) rest = false;
        }
        if (rest) { x_[z] = pf_[z] = p; v_[z] = {}; }  // landed (under a tenth of an 8-bit step): exactly on it
        moving |= !rest;
      }
      zone[z] = from_oklab({std::clamp(x_[z].L, 0.0, 1.0), x_[z].a, x_[z].b});
      light[z] = std::clamp(x_[z].k, 0.0, 1.0);
    }
    // (nearly there: the follower lands it, from where it is and with its momentum, so the next sample finds
    // the light free to follow, not still in this change)
    if (cut_ && !still_cut) cut_ = false;
    return moving;
  }

 private:
  struct V4 { double L = 0, a = 0, b = 0, k = 0; };
  static constexpr double kPi = 3.14159265358979323846;
  // where the light heads at film time t: the last sample, carried on at its pace for a while
  V4 predict(int z, double t) const {
    const double u = std::clamp(t - ts_, -0.5, carry_) * kCarryShare;
    const V4& s = s_[z]; const V4& g = g_[z];
    return {s.L + g.L * u, s.a + g.a * u, s.b + g.b * u, std::clamp(s.k + g.k * u, 0.0, 1.0)};
  }
  V4 carried(int z, double t, double rate) const {
    const double u = t - ts_;
    if (u < -0.5 || u > carry_) return {};
    const double r = rate * kCarryShare;
    return {g_[z].L * r, g_[z].a * r, g_[z].b * r, g_[z].k * r};
  }
  void begin_cut(const V4* to, double begin, bool bloom) {
    double ch[kZones];
    for (int z = 0; z < kZones; ++z) {
      from_[z] = x_[z];
      ch[z] = std::hypot(to[z].L - from_[z].L, to[z].a - from_[z].a, to[z].b - from_[z].b);
    }
    // two seeds: the stretch that changed most (with its neighbours), and the most changed one 6 or more
    // stretches away when it changed at least half as much
    int s1 = 0; double b1 = -1;
    for (int z = 0; z < kZones; ++z) {
      const double d = ch[z] + 0.5 * (ch[(z + 1) % kZones] + ch[(z + kZones - 1) % kZones]);
      if (d > b1) { b1 = d; s1 = z; }
    }
    int s2 = -1; double b2 = -1;
    for (int z = 0; z < kZones; ++z) {
      int d = std::abs(z - s1); d = std::min(d, kZones - d);
      if (d >= 6 && ch[z] > b2) { b2 = ch[z]; s2 = z; }
    }
    if (s2 >= 0 && b2 < 0.5 * ch[s1]) s2 = -1;
    for (int z = 0; z < kZones; ++z) {
      int d = std::abs(z - s1); d = std::min(d, kZones - d);
      if (s2 >= 0) { const int d2 = std::abs(z - s2); d = std::min(d, std::min(d2, kZones - d2)); }
      delay_[z] = motion_ && bloom ? kBloom * std::min(1.0, d / 6.5) : 0.0;
      // the momentum the light had, along the new way (it never starts over from rest)
      const double dl = to[z].L - from_[z].L, da = to[z].a - from_[z].a, db = to[z].b - from_[z].b, dd = dl * dl + da * da + db * db;
      pv_[z] = dd > 1e-6 ? std::clamp((v_[z].L * dl + v_[z].a * da + v_[z].b * db) / dd, 0.0, 3.0) : 0.0;
      p_[z] = goal_[z] = 0;
    }
    cut_ = true; begun_ = false; begin_ = begin; elapsed_ = 0;
  }
  // can the screen show it (sRGB)? (outside it the light darkened)
  static bool shown(double L, double a, double b) {
    const double l = L + 0.3963377774 * a + 0.2158037573 * b, m = L - 0.1055613458 * a - 0.0638541728 * b,
                 s = L - 0.0894841775 * a - 1.2914855480 * b;
    const double l3 = l * l * l, m3 = m * m * m, s3 = s * s * s;
    const double r = 4.0767416621 * l3 - 3.3077115913 * m3 + 0.2309699292 * s3;
    const double g = -1.2684380046 * l3 + 2.6097574011 * m3 - 0.3413193965 * s3;
    const double bb = -0.0041960863 * l3 - 0.7034186147 * m3 + 1.7076147010 * s3;
    constexpr double e = 0.002;
    return r > -e && r < 1 + e && g > -e && g < 1 + e && bb > -e && bb < 1 + e;
  }
  // between two colours: near hues along the arc (colourfulness kept, on screen), far ones straight in OKLab
  static V4 mix(const V4& A, const V4& B, double u) {
    if (u <= 0) return A;
    if (u >= 1) return B;
    const double L = A.L + (B.L - A.L) * u, k = A.k + (B.k - A.k) * u;
    const double la = A.a + (B.a - A.a) * u, lb = A.b + (B.b - A.b) * u;
    const double ca = std::hypot(A.a, A.b), cb = std::hypot(B.a, B.b);
    if (ca < 0.02 || cb < 0.02) {  // (one nearly grey: its hue means nothing, the other's is taken)
      const double hh = ca < 0.02 ? std::atan2(B.b, B.a) : std::atan2(A.b, A.a), C = ca + (cb - ca) * u;
      return {L, C * std::cos(hh), C * std::sin(hh), k};
    }
    const double ha = std::atan2(A.b, A.a);
    double dh = std::atan2(B.b, B.a) - ha;
    while (dh > kPi) dh -= 2 * kPi;
    while (dh < -kPi) dh += 2 * kPi;
    const double w = std::clamp((std::fabs(dh) - kPi / 3) / (kPi / 6), 0.0, 1.0);  // 0 up to 60 degrees, 1 from 90
    if (w >= 1) return {L, la, lb, k};
    const double hh = ha + dh * u;
    double C = ca + (cb - ca) * u;
    if (!shown(L, C * std::cos(hh), C * std::sin(hh))) {  // (the ends are on screen; between them, a few halvings)
      double lo = 0, hi = C;
      for (int i = 0; i < 7; ++i) { const double mid = (lo + hi) / 2; (shown(L, mid * std::cos(hh), mid * std::sin(hh)) ? lo : hi) = mid; }
      C = lo;
    }
    const double ra = C * std::cos(hh), rb = C * std::sin(hh);
    return {L, ra + (la - ra) * w, rb + (lb - rb) * w, k};
  }

  V4 s_[kZones], sp_[kZones], g_[kZones];  // the last sample, the one before, the pace (per film second)
  V4 raw_[kZones];                         // the last step's pace, before the agreement
  V4 x_[kZones], v_[kZones];               // what is shown, and how fast it moves (per second)
  V4 from_[kZones];                        // a new shot: where it started from
  V4 pf_[kZones];                          // what the follower chases (eased in, kEase)
  double p_[kZones]{}, pv_[kZones]{}, goal_[kZones]{}, delay_[kZones]{};
  double ts_ = 0, tsp_ = 0, every_ = 1.5, carry_ = 1.5, begin_ = 0, elapsed_ = 0, last_now_ = -1;
  int n_ = 0;
  bool jumped_ = true, cut_ = false, begun_ = false, motion_ = true;
};
