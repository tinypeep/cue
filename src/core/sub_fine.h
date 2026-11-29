// Subtitle sync, the fine pass (Cue 1.4.2, "ajuste fino por fala"): after the whole subtitle was
// put in place (one delay, a frame-rate ratio, cuts), each line on its own. Some files have every
// line marked a little off, some early and some late (24/11, Biel's Twin Peaks: up to 1 s either
// way), which no delay can fix. Here a line that disappears while the person is still talking
// stays until the voice ends; and, only when asked (`starts`, not in the app), each line's start
// goes to the nearest voice that starts.
//
// Starts are off in the app (1.4.2, ANDAMENTO.md section 22, Biel's choice): on Biel's own films,
// lines marked badly on purpose came out about 7 better for 1 visibly worse, and Twin Peaks hardly
// moved, the WebRTC detector hearing two people talking over music as one voice. They stay here,
// measured, for a better detector (the study's decision 7: Silero, rewritten in Cue).
//
// The rules (approved by Biel, 24/11, ANDAMENTO.md section 20):
//  * at most kFineMax (1 s) either way;
//  * never over the next line (nor the one before): a line that moves stops where its neighbour is;
//  * only where the voice is clear: a voice that starts after a silence, in a stretch of sound
//    that has silences (with loud music the detector hears "speech" all along: nothing moves);
//  * never shorter: a line is moved whole and may only grow at its end.
// Lines that are not speech ([music], signs...) and lines already shown together with another one
// (two speakers at once) are left as they are.
//
// Portable, plain arithmetic on the detector's answer per 10 ms (subsync::SpeechListener, mode 3)
// for the whole film, the way the whole-film pass hears it.
#pragma once
#include <cstdint>
#include <vector>

#include "sub_sync.h"

namespace subsync {

// the end (in the app)
inline constexpr double kFineMax = 1.0;       // the furthest a line moves, or grows past its end (s)
inline constexpr double kFineHang = 0.20;     // a line that grows stays this long after its voice ends
inline constexpr double kFineMin = 0.35;      // closer than this to its voice: left as it is (a grow: half)
inline constexpr double kFineBusy = 0.85;     // speech in more of the 4 s around a line than this: not clear
inline constexpr double kFineLongest = 10;    // a run of "speech" longer than this is not a clear voice
// the start (measured only, see above)
inline constexpr double kFineSilence = 0.25;  // a voice "starts" after at least this much silence
inline constexpr double kFineHabit = 0.5;     // the film's own lead of voices after lines (measured), at most
inline constexpr size_t kFineHabitLines = 20; // clear lines needed to measure it (fewer: 0)
inline constexpr double kFineMessy = 0.25;    // starts move only in a subtitle whose lines stray this much (middle distance)
inline constexpr double kFineLonger = 0.5;    // a voice longer than its line by more than this is not its own
inline constexpr double kFineCover = 0.4;     // a line moved has voice under at least this much of it
inline constexpr double kFineCoverGain = 0.2; // and this much more than where it was
inline constexpr double kFineInside = 0.6;    // a late line moved back inside its voice: voice under this much of it
inline constexpr double kFineAgree = 0.08;    // the line moved has to agree with the voice this much better

struct FineLine {
  double start = 0, end = 0;   // film seconds, after the fine pass
  bool moved = false;          // the start moved
  bool grew = false;           // the end was taken to the voice's end
};

struct Fine {
  std::vector<FineLine> lines; // one per cue of the subtitle given (in its order)
  size_t moved = 0, grew = 0;  // lines whose start moved; lines that only grew
  size_t clear = 0;            // speech lines where the voice was clear enough to look at
  double spread = 0;           // how far the clear lines are from that, as a rule (middle of the distances)
  double lead = 0;             // how long after its line a voice starts in this film (the middle of the clear lines)
  bool changed() const { return moved + grew > 0; }
};

// `film`: the subtitle with its lines already at their film times (cue.start/end); `speech`: the
// detector's answer for the whole film, frame 0 = time 0.
Fine fine_tune(const Subtitle& film, const std::vector<uint8_t>& speech, bool starts = false);

// For tests and measurements only: every speech line moved by its own error in [-most, most] s
// (seed > 0; the same seed, the same errors), never over the line before: a subtitle "marked line
// by line badly", made from a right one, so the fine pass can be scored against where each line was.
void jitter_lines(Subtitle& sub, int seed, double most);

// The score of a fine pass against the right subtitle (same lines): per line, how far its start
// was from the right one before and after. Better: closer by more than 0.05 s; worse: further by
// more than 0.1 s ("visible": by more than 0.25 s).
struct FineScore {
  size_t lines = 0, better = 0, same = 0, worse = 0, worse_visible = 0;
  double before = 0, after = 0;      // average start error (s)
  double worst = 0;                  // the most a line got worse (s)
  size_t cut_before = 0, cut_after = 0;  // lines that go away before the right line's end (by more than 0.3 s)
};
FineScore fine_score(const Subtitle& right, const Subtitle& messed, const Fine& fine);

}  // namespace subsync
