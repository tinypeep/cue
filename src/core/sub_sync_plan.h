// One subtitle sync, from start to answer (Cue 1.4.2, "sincronia"), as the helper runs it: what to
// line the subtitle up with, where to listen, how sure is sure enough, and the answer written for
// the app to read. Portable: the platform only gives the sound (subsync::SoundSource) and the
// film's own tracks (sub_ref.h).
//
// The decisions measured in the study (MEDICAO-SINCRONIA.md, sections 11 and after, and the
// rhythm measurement of 23/11 on four real films):
//  * a text track inside the film first (text before pictures, never a "forced" one), its lines
//    weighed by where speech starts and stops; checked once against the sound: it is used when
//    its own delay against the sound is at most kRefMatch, its ratio 1 and its runner-up at most
//    kSure; when the sound says surely otherwise, the track is left and the subtitle goes by the
//    sound; when the sound is not sure, the track stays
//  * without a track: kParts stretches of kPartSeconds, chosen where speech starts and stops the
//    most (1.6 to 3.4 s on a 16-thread PC); the whole film only in the background
//  * applied only with a runner-up of at most kSure; otherwise nothing changes ("sem certeza")
//  * cuts (one delay per stretch of lines) only by a track or by the whole film's sound: from a
//    few stretches the lines that were not heard can be pulled to wherever they happen to fit
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "device_tier.h"
#include "sub_fine.h"
#include "sub_ref.h"
#include "sub_sync.h"

namespace subsync {

inline constexpr int kParts = 8;
inline constexpr double kPartSeconds = 90;
inline constexpr double kRange = 600;          // delays looked for: -10..+10 min
inline constexpr float kSure = 0.50f;          // the highest runner-up that is applied
inline constexpr double kRight = 0.15;         // a delay this small, ratio 1, no cut: already right
inline constexpr double kRefMatch = 0.3;       // a track this close to the sound matches it
inline constexpr double kWholePiece = 300;     // the whole film is heard in pieces this long
inline constexpr float kPenalty = 200;         // the price of a cut (10 ms frames of agreement)
inline constexpr float kSoundCutZ = 6;         // by the sound, each side of a cut a clear peak
inline constexpr size_t kMinStretch = 12;      // lines a stretch between cuts needs to be believed

struct Request {
  bool whole = false;        // false: kParts stretches; true: the whole film (in the background)
  bool use_tracks = true;    // a track of the film as the reference, when one is good
  bool cuts = true;          // look for cuts (by a track, or with `whole`)
  double film_seconds = 0;   // the film's length when the caller knows it (else the sound's)
};

enum class Verdict { Apply, Right, Unsure, Failed };
enum class RefCheck { None, Matches, Differs, Unsure };

struct Outcome {
  Verdict verdict = Verdict::Failed;
  bool by_track = false;          // lined up with a track of the film (else with its sound)
  int ref_track = -1;             // that track (index into the film's subtitle tracks), -1 none
  RefCheck ref_check = RefCheck::None;
  double ref_delay = 0;           // the track against the sound
  float ref_runner_up = 1;
  Fit fit;
  Cuts cuts;                      // one stretch (or none): no cut
  double film_seconds = 0, heard_seconds = 0;
  size_t parts = 0;               // stretches heard
  double t_sound = 0, t_fit = 0;  // seconds spent hearing (and detecting), and lining up
  // the whole film (Request::whole): the detector's answer per 10 ms, kept for the fine pass
  // (fine_pass; not written in the answer)
  std::vector<uint8_t> speech;
  size_t fine_moved = 0, fine_grew = 0;  // the fine pass: lines moved to their voice, lines that grew
  bool has_cuts() const { return cuts.stretches.size() > 1; }
  bool has_fine() const { return fine_moved + fine_grew > 0; }
};

// The subtitle `sub` (already read; for a track of the film itself, `own_track` is its index in
// `tracks`, else -1) lined up with the best reference there is. `tracks`: the film's subtitle
// tracks (empty: none, or not looked at).
Outcome analyse(const Subtitle& sub, const std::vector<subref::Track>& tracks, int own_track, SoundSource& sound,
                const Request& rq);

// The fine pass (sub_fine.h, 1.4.2 section 21): after the whole film was heard and the subtitle is
// sure (set, or already right), each line on its own. `sub`: the same subtitle analyse() had (for
// one of the film's own tracks it may be read again with its words, the same lines). Fills
// o.fine_moved and o.fine_grew; the lines at their film times (none when nothing was heard).
Fine fine_pass(const Subtitle& sub, Outcome& o);

// The verdict for a fit (shared with the tests): sure enough, and whether it changes anything.
// `cuts`: cuts were found and each of their stretches was sure of itself.
Verdict verdict_of(const Fit& fit, bool cuts);

// The answer as the helper writes it (a few "key=value" lines, read back by the app), and back.
std::string encode(const Outcome& o);
bool decode(const std::string& text, Outcome& o);
const char* verdict_name(Verdict v);
const char* ref_check_name(RefCheck c);

// Where the film is, as the platform sees it.
enum class Place { ThisPc, External, Network, CloudOnly };

// Whether a sync may run (study, section 5 and its risks). On its own (a subtitle came in): the
// short stretches on this PC's disk, an external drive or OneDrive, never over the network (1.4.2,
// 24/11: the study had this PC's disk only); the whole film (in the background, reading all of it)
// only on this PC's disk, and only with 6 threads or more (1.4.2, 26/11: a weaker PC checks the
// short stretches alone). Never on software rendering, 2 threads or fewer, or while Windows saves
// battery. Asked by the person (the `a` key, the switch turned on): the stretches run anywhere.
struct Allowance { bool stretches = false, whole = false; };
// The whole film (all of it read and heard, in the background) also waits for the charger on a
// laptop (1.4.2, 24/11: performance first); the short stretches run on battery too.
Allowance allowance(const DeviceTier& device, Place place, bool saving_battery, bool asked, bool on_battery = false);

}  // namespace subsync
