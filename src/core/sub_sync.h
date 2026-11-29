// Subtitle sync (Cue 1.4.2, "sincronia"): finds where a subtitle belongs in a film by lining its
// lines up with the speech heard in the film's sound (or with another subtitle track of the same
// release). Everything here is plain arithmetic, portable (the Linux port reuses it as is): the
// sound comes in as 8 kHz mono 16-bit samples, what Cue's helpers ask the engine for
// (win/sub_sync.cpp, win/sound_parts.cpp). Measured first as tools/subsync_proto; the numbers and
// the decisions are in the 1.4.2 study (ESTUDO-SINCRONIA.md, MEDICAO-SINCRONIA.md).
//
// The model: a line the subtitle shows at time t belongs at film time a*t + b(t), where `a` is a
// frame-rate ratio taken from a short known list (mpv's sub-speed) and `b` is the delay
// (sub-delay), constant over the film or changing in steps where the two versions were cut
// differently (cuts: a corrected copy of the subtitle, one delay per stretch).
//
// Signals are 10 ms frames: +1 where there is speech (or a subtitle line), -1 where there is not.
// The score of a delay is the sum over the audio frames of speech x line (agreements minus
// disagreements), computed for every delay at once by FFT. Written from the ideas published by
// ffsubsync (MIT) and alass (the penalty per cut); no code from either.
#pragma once
#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace subsync {

inline constexpr int kRate = 8000;      // samples a second (the helper's)
inline constexpr int kFrame = 80;       // 10 ms
inline constexpr int kFps = 100;        // frames a second

// ── subtitles ────────────────────────────────────────────────────────
struct Cue {
  double start = 0, end = 0;  // seconds, in the subtitle's own times
  std::string text;           // as written (tags kept, for the corrected copy)
  bool speech = true;         // false: [music], (laughs), ♪ ... ♪, credits, overlong signs
  size_t raw_index = 0;       // position in the file (for writing the corrected copy back)
  std::string style;          // ASS/SSA: the line's style ("Default", "Sign", "OP"...); else empty
};

enum class SubFormat { Unknown, Srt, Ass, Vtt };

struct Subtitle {
  SubFormat format = SubFormat::Unknown;
  std::vector<Cue> cues;     // in time order
  std::string raw;           // the file as read (the corrected copy rewrites its times)
};

// Reads SRT (also the "->" some files use), ASS/SSA and WebVTT. false: nothing usable.
bool parse_subtitle(const std::string& bytes, Subtitle& out);
// Marks the lines that are not speech (see Cue::speech).
void mark_non_speech(Subtitle& sub);
size_t speech_cues(const Subtitle& sub);

// ── signals ──────────────────────────────────────────────────────────
// Speech per 10 ms frame from the WebRTC detector (libfvad): mode 0..3 (3 the strictest) gives 1/0;
// mode -1 runs all four and gives how many said speech (0..4).
std::vector<uint8_t> detect_speech(const int16_t* pcm, size_t n, int mode);

// What the detector's answers are worth for lining up: each frame minus the average of the
// 3 s around it. In a film the detector takes much of the music and noise for speech, but
// slowly; speech comes and goes line by line. (On Tears of Steel, mode 3: the peak stands 3
// times above the noise as is, 14 times with this.)
inline constexpr int kLocalFrames = 301;
std::vector<float> speech_evidence(const std::vector<uint8_t>& speech);

// The subtitle's lines as frames (1 inside a speech line), its times multiplied by `ratio`,
// `frames` long (from time 0).
std::vector<uint8_t> line_frames(const Subtitle& sub, double ratio, size_t frames);

// ── alignment ────────────────────────────────────────────────────────
struct Curve {
  int range = 0;                 // delays -range..+range frames
  std::vector<float> score;      // score[d + range]
  int best = 0;                  // the best delay (frames)
  float best_score = 0;
  float mean = 0, spread = 0;    // the curve away from its peak (its noise): average, standard deviation
  float second = 0;              // best score at least kSeparation frames away from `best`
  // how far the peak stands out of the noise, in standard deviations
  float z() const { return spread > 0 ? (best_score - mean) / spread : 0; }
  // the runner-up relative to the peak, both above the noise's average: 0 alone, 1 a tie
  float runner_up() const { return best_score > mean ? std::max(0.f, (second - mean) / (best_score - mean)) : 1; }
};
inline constexpr int kSeparation = 150;  // 1.5 s: a different answer, not the same peak's shoulder

// The score of every delay b in [-range, range] frames for the audio frames [t0, t0 + speech.size())
// (speech: the evidence for those frames, see speech_evidence) against `lines` (1/0, film-time frames from 0; beyond its end:
// no line). Delay b means a line at subtitle frame j shows at film frame j + b.
Curve score_curve(const std::vector<float>& speech, size_t t0, const std::vector<uint8_t>& lines, int range);
// Adds b's curve into a (same range); the summary fields are recomputed.
void add_curve(Curve& into, const Curve& c);
void summarize(Curve& c, int separation = kSeparation);

// The known frame-rate ratios (a = sub-speed): 1, 25/23.976, 23.976/25, 24/23.976, 23.976/24,
// 25/24, 24/25 (30/29.97 equals 24/23.976).
const std::vector<double>& known_ratios();
std::string ratio_name(double a);

// Where to listen: k stretches of `len` seconds within [from, to], where the subtitle has the
// most line time (a stretch without dialogue says nothing), at least `len` apart. The
// subtitle's own times stand for the film's: a delay of a few seconds moves nothing, and a
// big one is still found, because each stretch is compared with the whole subtitle.
//
// rhythm: instead of line time, count where speech starts and stops (the subtitle's lines with
// the gaps shorter than kRhythmGap closed up: a detector cannot hear a 0.2 s breath). In a very
// talkative film the windows with the most line time are near-continuous speech, a flat shape
// with nothing to line up; the windows with the most starts and stops have the most shape.
inline constexpr double kRhythmGap = 0.5;
std::vector<double> pick_parts(const Subtitle& sub, double film_seconds, int k, double len, double from, double to,
                               bool rhythm = false);
// The rhythm of [s, s + len): starts and stops of speech inside it (see pick_parts).
int rhythm_edges(const Subtitle& sub, double s, double len);

// One stretch of the film's sound that was listened to.
struct Part {
  double start = 0;                 // film seconds
  std::vector<uint8_t> speech;      // the detector's answer per frame
  std::vector<float> evidence;      // speech_evidence(speech), filled when first needed
};

struct Fit {
  double ratio = 1;      // a
  double delay = 0;      // b (s), at film time 0
  float z = 0, runner_up = 1;
  float score = 0;
  // agreement checks
  double speech_in_lines = 0;   // of the speech frames heard, the share inside a line
  double lines_on_speech = 0;   // of the line frames (in the parts heard), the share with speech
  // parts: each part's own best delay for the chosen ratio and how sure it was
  std::vector<double> part_delay;
  std::vector<float> part_z;
  double spread = 0;            // max - min of the confident parts' delays (s)
  // every ratio tried: its best delay and how good it was (the chosen one among them)
  struct Tried { double ratio, delay; float score, z, runner_up; };
  std::vector<Tried> tried;
};

// The best (a, b) over the parts heard (one part = the whole film). range: seconds either way.
Fit fit_parts(std::vector<Part>& parts, const Subtitle& sub, double film_seconds, double range,
              bool try_ratios);

// ── cuts ─────────────────────────────────────────────────────────────
struct Stretch {
  size_t first = 0, last = 0;   // speech cue indexes (into the subtitle's speech lines, in order)
  double delay = 0;             // b for these lines (s)
  double film_from = 0;         // where it starts in the film (s)
};
struct Cuts {
  std::vector<Stretch> stretches;   // one: no cut
  std::vector<double> candidates;   // delays considered (s)
};
// Delays that change in steps (a fixed): the lines split in two where two delays explain the
// sound (or the reference) better than one by more than twice `penalty` and both are clear peaks
// (z >= min_z, runner-up <= 0.8), then each side again; then one delay per line among those
// found, paying a quarter of `penalty` (frames of agreement) for every change.
Cuts find_cuts(std::vector<Part>& parts, const Subtitle& sub, double ratio, double base_delay,
               double film_seconds, double range, float penalty, float min_z);

// The subtitle with each line moved to a*t + b of its stretch, in its own format (SRT stays SRT,
// ASS keeps its header and styles).
std::string corrected_copy(const Subtitle& sub, double ratio, const Cuts& cuts);
// The same with each line at the times given (film seconds, one pair per cue: the fine pass,
// sub_fine.h), and the lines at film time as a*t + b (b per stretch when there are cuts, else `delay`).
std::string retimed_copy(const Subtitle& sub, const std::vector<double>& start, const std::vector<double>& end);
Subtitle at_film_times(const Subtitle& sub, double ratio, const Cuts& cuts, double delay);

// For tests and measurements only: the subtitle's line lengths and gaps put in another order
// (seed > 0): a wrong subtitle with the right rhythm ("another episode"), which has to be refused.
void shuffle_rhythm(Subtitle& sub, int seed);

// ── listening ────────────────────────────────────────────────────────
// The detector fed as the sound comes in: the samples are heard and dropped, only its answer per
// 10 ms is kept (1 byte: 720 kB for a 2 h film, where its samples are 115 MB).
class SpeechListener {
 public:
  explicit SpeechListener(int mode = 3);
  ~SpeechListener();
  SpeechListener(const SpeechListener&) = delete;
  SpeechListener& operator=(const SpeechListener&) = delete;
  void feed(const int16_t* pcm, size_t n);
  // a new stretch of sound follows (not joined to the last one's half frame); the detector keeps
  // what it learned of the noise
  void next_stretch() { carried_ = 0; }
  std::vector<uint8_t>& frames() { return frames_; }

 private:
  void* vad_ = nullptr;  // (Fvad, kept out of this header)
  int16_t carry_[kFrame]{};
  size_t carried_ = 0;
  std::vector<uint8_t> frames_;
};

// The film's sound, however the platform reads it (Windows: one engine in Cue's helper, going
// from stretch to stretch).
class SoundSource {
 public:
  virtual ~SoundSource() = default;
  // the film's length (s); 0: unknown
  virtual double duration() = 0;
  // [start, start + seconds) of the sound, handed to `hear` as it comes (8 kHz mono s16, in
  // pieces); false: that stretch could not be read
  virtual bool listen(double start, double seconds, const std::function<void(const int16_t*, size_t)>& hear) = 0;
};

}  // namespace subsync
