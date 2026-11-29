// subsync_proto: the subtitle sync prototype on the command line, outside Cue (study step 2).
//
//   subsync_proto FILM SUBTITLE [options]
//
// The film's sound comes from libmpv-2.dll exactly the way Cue's sound helper reads it
// (win/sound_parts.cpp: no video, ao=pcm, 8 kHz mono s16, untimed, as fast as it decodes), one
// engine per stretch listened to. On Linux (for running the corpus quickly) the same samples
// come from a file saved by the Windows build (--pcm) or from ffmpeg.
//
// Options:
//   --parts K --len S   listen to K stretches of S seconds (default: the whole film), where the
//                       subtitle has the most lines (--pick dense), where speech starts and stops
//                       the most (--pick rhythm) or evenly (--pick even)
//   --warm S            start the detector S seconds before each stretch and drop those S (it
//                       learns the noise around it first); 0: it starts cold on each stretch
//   --near T            the stretches are chosen in the 10 minutes from T (where the viewer is)
//   --at T1,T2,...      stretches at these times
//   --tail              one more stretch in the film's last fifth (to catch a slow drift)
//   --dur S             the film's length (Cue knows it from the playing engine; else asked here)
//   --range S           delays looked for: -S..+S (600)
//   --vad N             WebRTC detector mode 0..3 (3), or -1: all four together
//   --no-ratios         only a = 1
//   --cuts              look for steps (one delay per stretch of lines)
//   --penalty P         the price of one cut, in 10 ms frames of agreement (default 200)
//   --out FILE          write the corrected copy there (only when there are cuts)
//   --ref FILE|track:N|auto  line the subtitle up with another subtitle (a file, a track inside the
//                       film, or the film's best track) instead of the sound
//   --tracks            list the film's own subtitle tracks and their lines (no sound read)
//   --extract FILE      write the film's best embedded subtitle track to FILE and stop
//   --shift S           move the subtitle S seconds first (a known error, for testing)
//   --ref-shift S       move the reference S seconds first (a bad embedded track, for testing)
//   --check-ref         with --ref: first line the reference up with the sound (the same stretches,
//                       --parts/--len, chosen on the reference); when it does not match the sound,
//                       leave it and line the subtitle up with the sound instead
//   --shuffle N         the subtitle's line lengths and gaps put in another order (seed N): a wrong
//                       subtitle with the right rhythm, which has to be refused (for testing)
//   --ref-local         the reference's lines weighed like the sound's speech (each frame minus
//                       the 3 s around it) instead of +1/-1
//   --ref-text          with --tracks / --ref track:N: also read each line's words (one seek per line)
//   --pcm FILE          the whole film's samples from FILE (s16 8 kHz mono) instead of decoding
//   --save-pcm FILE     after decoding the whole film, keep its samples there
//   --save-vad FILE     the speech frames (1 byte per 10 ms)
//   --json              one JSON line at the end (for the corpus runner)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "subref.h"
#include "subsync.h"

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#include <shellapi.h>
#else
#include <sys/resource.h>
#endif

using namespace subsync;

namespace {

std::string read_all(const std::string& path) {
#ifdef _WIN32
  std::ifstream f(std::filesystem::u8path(path), std::ios::binary);
#else
  std::ifstream f(path, std::ios::binary);
#endif
  if (!f) return {};
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

double now() {
  using namespace std::chrono;
  return duration<double>(steady_clock::now().time_since_epoch()).count();
}

struct Usage { double cpu = 0; double peak_mb = 0; };
Usage usage() {
  Usage u;
#ifdef _WIN32
  FILETIME c, e, k, us;
  if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &us)) {
    auto t = [](FILETIME f) { return (((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime) / 1e7; };
    u.cpu = t(k) + t(us);
  }
  PROCESS_MEMORY_COUNTERS pm{};
  pm.cb = sizeof pm;
  if (GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm)) u.peak_mb = pm.PeakWorkingSetSize / 1048576.0;
#else
  rusage r{};
  getrusage(RUSAGE_SELF, &r);
  u.cpu = r.ru_utime.tv_sec + r.ru_utime.tv_usec / 1e6 + r.ru_stime.tv_sec + r.ru_stime.tv_usec / 1e6;
  rusage ch{};
  getrusage(RUSAGE_CHILDREN, &ch);  // (ffmpeg, when it decodes on Linux)
  u.cpu += ch.ru_utime.tv_sec + ch.ru_utime.tv_usec / 1e6 + ch.ru_stime.tv_sec + ch.ru_stime.tv_usec / 1e6;
  u.peak_mb = r.ru_maxrss / 1024.0;
#endif
  return u;
}

// ── the sound ────────────────────────────────────────────────────────
#ifdef _WIN32
// Only the libmpv calls the helper uses, loaded at run time like Cue does.
struct MpvDll {
  HMODULE dll = nullptr;
  void* (*create)() = nullptr;
  int (*initialize)(void*) = nullptr;
  void (*terminate_destroy)(void*) = nullptr;
  int (*set_option_string)(void*, const char*, const char*) = nullptr;
  int (*command)(void*, const char**) = nullptr;
  struct Event { int id; int error; uint64_t reply; void* data; };
  Event* (*wait_event)(void*, double) = nullptr;
  int (*get_property)(void*, const char*, int, void*) = nullptr;
  bool load() {
    if (dll) return true;
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir(exe);
    dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    dll = LoadLibraryW((dir + L"libmpv-2.dll").c_str());
    if (!dll) return false;
    auto get = [&](const char* n) { return (void*)GetProcAddress(dll, n); };
    create = (decltype(create))get("mpv_create");
    initialize = (decltype(initialize))get("mpv_initialize");
    terminate_destroy = (decltype(terminate_destroy))get("mpv_terminate_destroy");
    set_option_string = (decltype(set_option_string))get("mpv_set_option_string");
    command = (decltype(command))get("mpv_command");
    wait_event = (decltype(wait_event))get("mpv_wait_event");
    get_property = (decltype(get_property))get("mpv_get_property");
    return create && initialize && terminate_destroy && set_option_string && command && wait_event && get_property;
  }
};
MpvDll g_mpv;

// The helper's read_sound, option for option. seconds <= 0: to the end. dur: the film's length.
bool read_sound(const std::string& path, double start, double seconds, std::vector<int16_t>& out, double* dur) {
  out.clear();
  if (!g_mpv.load()) { std::fprintf(stderr, "libmpv-2.dll not found next to the program\n"); return false; }
  char tmp[MAX_PATH], name[MAX_PATH];
  GetTempPathA(MAX_PATH, tmp);
  GetTempFileNameA(tmp, "sync", 0, name);
  const std::string pcm_path = name;
  void* h = g_mpv.create();
  if (!h) return false;
  auto o = [&](const char* k, const std::string& v) { g_mpv.set_option_string(h, k, v.c_str()); };
  o("config", "no"); o("terminal", "no"); o("msg-level", "all=no"); o("idle", "yes");
  o("vid", "no"); o("sid", "no"); o("sub-auto", "no"); o("audio-file-auto", "no"); o("cover-art-auto", "no");
  o("load-scripts", "no"); o("ytdl", "no"); o("osd-level", "0"); o("input-default-bindings", "no");
  o("cache", "no"); o("demuxer-readahead-secs", "1"); o("hr-seek", "yes"); o("replaygain", "no");
  o("ao", "pcm"); o("ao-pcm-file", pcm_path); o("ao-pcm-waveheader", "no");
  o("audio-format", "s16"); o("audio-samplerate", std::to_string(kRate)); o("audio-channels", "mono");
  o("untimed", "yes"); o("volume", "100"); o("volume-max", "100");
  char num[64];
  std::snprintf(num, sizeof num, "%.3f", std::max(0.0, start));
  o("start", num);
  if (seconds > 0) { std::snprintf(num, sizeof num, "%.3f", std::max(1.0, seconds)); o("length", num); }
  if (g_mpv.initialize(h) < 0) { g_mpv.terminate_destroy(h); return false; }
  const char* cmd[] = {"loadfile", path.c_str(), nullptr};
  bool ended = false, failed = g_mpv.command(h, cmd) < 0;
  const ULONGLONG until = GetTickCount64() + 30 * 60 * 1000;
  while (!failed && !ended && GetTickCount64() < until) {
    auto* e = g_mpv.wait_event(h, 1.0);
    if (!e || e->id == 0) continue;
    if (e->id == 8 && dur) { double d = 0; if (g_mpv.get_property(h, "duration", 5, &d) >= 0) *dur = d; }  // FILE_LOADED
    else if (e->id == 7) {  // END_FILE
      ended = true;
      const int* ef = (const int*)e->data;
      failed = ef && ef[0] == 4;
    } else if (e->id == 1) failed = true;  // SHUTDOWN
  }
  g_mpv.terminate_destroy(h);
  const std::string bytes = read_all(pcm_path);
  DeleteFileA(pcm_path.c_str());
  if (failed || !ended || bytes.size() < 2) return false;
  out.resize(bytes.size() / 2);
  std::memcpy(out.data(), bytes.data(), out.size() * 2);
  return true;
}
#else
// Linux: ffmpeg gives the same 8 kHz mono samples (the corpus runner mostly uses --pcm instead)
bool read_sound(const std::string& path, double start, double seconds, std::vector<int16_t>& out, double* dur) {
  out.clear();
  std::string cmd = "ffmpeg -nostdin -hide_banner -loglevel error -ss " + std::to_string(std::max(0.0, start));
  if (seconds > 0) cmd += " -t " + std::to_string(seconds);
  cmd += " -i '" + path + "' -vn -sn -ac 1 -ar 8000 -f s16le -";
  FILE* p = popen(cmd.c_str(), "r");
  if (!p) return false;
  int16_t buf[8192];
  size_t n;
  while ((n = fread(buf, 2, 8192, p)) > 0) out.insert(out.end(), buf, buf + n);
  pclose(p);
  if (dur && *dur <= 0) {
    FILE* q = popen(("ffprobe -v error -show_entries format=duration -of csv=p=0 '" + path + "'").c_str(), "r");
    if (q) { if (fscanf(q, "%lf", dur) != 1) *dur = 0; pclose(q); }
  }
  return !out.empty();
}
#endif

std::vector<double> parse_list(const std::string& s) {
  std::vector<double> v;
  std::stringstream ss(s);
  std::string x;
  while (std::getline(ss, x, ',')) if (!x.empty()) v.push_back(std::atof(x.c_str()));
  return v;
}

std::string json_escape(const std::string& s) {
  std::string o;
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\', o += c;
    else if ((unsigned char)c < 0x20) o += ' ';
    else o += c;
  }
  return o;
}

}  // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
  // the arguments as Windows has them (wide), in UTF-8: a name like "Pânico" arrives intact
  std::vector<std::string> wide_args;
  std::vector<char*> wide_argv;
  {
    int n = 0;
    LPWSTR* w = CommandLineToArgvW(GetCommandLineW(), &n);
    for (int i = 0; w && i < n; ++i) {
      const int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
      std::string u(len > 0 ? len - 1 : 0, '\0');
      if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, u.data(), len, nullptr, nullptr);
      wide_args.push_back(u);
    }
    if (w) LocalFree(w);
    for (auto& a : wide_args) wide_argv.push_back(a.data());
    if (!wide_argv.empty()) { argc = (int)wide_argv.size(); argv = wide_argv.data(); }
  }
#endif
  if (argc < 3) {
    std::fprintf(stderr, "usage: subsync_proto FILM SUBTITLE [options] (see the source's first lines)\n");
    return 1;
  }
  const double t_begin = now();
  const std::string film = argv[1], subpath = argv[2];
  int parts_k = 0, vad_mode = 3;
  double len = 60, near_at = -1, dur = 0, range = 600, penalty = 200;
  bool tail = false, ref_text = false, ratios = true, cuts = false, json = false, list_tracks = false;
  std::vector<double> at;
  std::string out_path, ref, pcm_path, save_pcm, save_vad, pick = "dense", extract_path;
  double shift = 0, ref_shift = 0, warm = 0;
  bool check_ref = false, ref_local = false;
  int shuffle_seed = 0;
  for (int i = 3; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
    if (a == "--parts") parts_k = std::atoi(next().c_str());
    else if (a == "--len") len = std::atof(next().c_str());
    else if (a == "--near") near_at = std::atof(next().c_str());
    else if (a == "--at") at = parse_list(next());
    else if (a == "--tail") tail = true;
    else if (a == "--pick") pick = next();
    else if (a == "--dur") dur = std::atof(next().c_str());
    else if (a == "--range") range = std::atof(next().c_str());
    else if (a == "--vad") vad_mode = std::atoi(next().c_str());
    else if (a == "--no-ratios") ratios = false;
    else if (a == "--cuts") cuts = true;
    else if (a == "--penalty") penalty = std::atof(next().c_str());
    else if (a == "--out") out_path = next();
    else if (a == "--ref") ref = next();
    else if (a == "--tracks") list_tracks = true;
    else if (a == "--extract") extract_path = next();
    else if (a == "--shift") shift = std::atof(next().c_str());
    else if (a == "--ref-shift") ref_shift = std::atof(next().c_str());
    else if (a == "--check-ref") check_ref = true;
    else if (a == "--ref-local") ref_local = true;
    else if (a == "--shuffle") shuffle_seed = std::atoi(next().c_str());
    else if (a == "--warm") warm = std::atof(next().c_str());
    else if (a == "--ref-text") ref_text = true;
    else if (a == "--pcm") pcm_path = next();
    else if (a == "--save-pcm") save_pcm = next();
    else if (a == "--save-vad") save_vad = next();
    else if (a == "--json") json = true;
  }

  // the film's own subtitle tracks (no sound decoded: only the container's blocks are read)
  // the film's best embedded track written out as a file (to measure a film that only has its
  // subtitle inside), then nothing else
  if (!extract_path.empty()) {
    std::vector<subref::Track> tracks;
    subref::read_tracks(film, tracks, nullptr, true);
    const int b = subref::best_reference(tracks);
    if (b < 0) { std::fprintf(stderr, "o filme nao tem faixa de legenda que sirva\n"); return 2; }
    const Subtitle t = subref::as_subtitle(tracks[b]);
    Cuts none;
    none.stretches.push_back(Stretch{0, speech_cues(t) ? speech_cues(t) - 1 : 0, 0, 0});
    std::ofstream f(std::filesystem::u8path(extract_path), std::ios::binary);
    const std::string c = corrected_copy(t, 1.0, none);
    f.write(c.data(), (std::streamsize)c.size());
    std::printf("legenda tirada do filme: track:%d (%s, %s), %zu linhas\n", b, tracks[b].codec.c_str(), tracks[b].language.c_str(), t.cues.size());
    return 0;
  }

  if (list_tracks) {
    const double t0 = now();
    std::vector<subref::Track> tracks;
    subref::ReadStats st;
    const bool ok = subref::read_tracks(film, tracks, &st, ref_text);
    const double t1 = now();
    std::printf("faixas de legenda: %s, %.3f s para ler, %.1f MB lidos de %.1f MB (%s)\n", ok ? "lidas" : "nenhuma / arquivo nao lido",
                t1 - t0, st.bytes_read / 1048576.0, st.file_size / 1048576.0, st.from_index ? "pelo indice" : "percorrendo o arquivo");
    std::printf("linhas abertas no arquivo: %zu\n", st.blocks_read);
    const int best = subref::best_reference(tracks);
    std::printf("melhor referencia: %s\n", best >= 0 ? ("track:" + std::to_string(best)).c_str() : "nenhuma");
    for (size_t i = 0; i < tracks.size(); ++i) {
      auto& t = tracks[i];
      std::printf("  track:%zu  numero %d  %-14s  lingua %-4s  %s%s  %zu linhas  %s\n", i, t.number, t.codec.c_str(),
                  t.language.c_str(), t.forced ? "forced " : "", t.is_text ? "texto" : "imagem", t.cues.size(), t.name.c_str());
    }
    const Usage u = usage();
    std::printf("processador %.2f s, memoria (pico) %.1f MB\n", u.cpu, u.peak_mb);
    return ok ? 0 : 2;
  }

  Subtitle sub;
  if (!parse_subtitle(read_all(subpath), sub)) { std::fprintf(stderr, "legenda nao lida: %s\n", subpath.c_str()); return 2; }
  if (shift != 0) for (auto& c : sub.cues) { c.start += shift; c.end += shift; }  // (a known error, for testing)
  if (shuffle_seed > 0 && sub.cues.size() > 1) {
    // a wrong subtitle with the same rhythm ("another episode"): the same line lengths and gaps,
    // in another order; it has to be refused
    std::vector<double> lens, gaps;
    for (size_t i = 0; i < sub.cues.size(); ++i) {
      lens.push_back(sub.cues[i].end - sub.cues[i].start);
      if (i + 1 < sub.cues.size()) gaps.push_back(std::max(0.0, sub.cues[i + 1].start - sub.cues[i].end));
    }
    uint32_t x = (uint32_t)shuffle_seed * 2654435761u + 1;
    auto rnd = [&](size_t n) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return (size_t)(x % n); };
    for (size_t i = lens.size(); i > 1; --i) std::swap(lens[i - 1], lens[rnd(i)]);
    for (size_t i = gaps.size(); i > 1; --i) std::swap(gaps[i - 1], gaps[rnd(i)]);
    double t = sub.cues[0].start;
    for (size_t i = 0; i < sub.cues.size(); ++i) {
      sub.cues[i].start = t;
      sub.cues[i].end = t + lens[i];
      t += lens[i] + (i < gaps.size() ? gaps[i] : 0);
    }
  }

  // where to listen: --at as given; --parts K where the subtitle has most lines (--pick dense) or
  // evenly (--pick even), from --near onward when given (the next 10 minutes first); --tail: one
  // more in the last fifth of the film
  const bool rhythm = pick == "rhythm";
  auto choose_on = [&](const Subtitle& on, double d) {
    std::vector<double> s = at;
    if (parts_k > 0) {
      const double from = near_at >= 0 ? near_at : 0.02 * d;
      const double to = near_at >= 0 ? near_at + 600 : 0.98 * d;
      std::vector<double> got;
      if (pick == "even") {
        for (int k = 0; k < parts_k; ++k) got.push_back(parts_k == 1 ? from : from + (std::min(to, d - len) - from) * k / (parts_k - 1));
      } else {
        got = pick_parts(on, d, parts_k, len, from, to, rhythm);
      }
      s.insert(s.end(), got.begin(), got.end());
    }
    if (tail) {
      auto t = pick == "even" ? std::vector<double>{std::max(0.0, d - len - 30)} : pick_parts(on, d, 1, len, 0.8 * d, d, rhythm);
      s.insert(s.end(), t.begin(), t.end());
    }
    return s;
  };
  auto choose = [&](double d) { return choose_on(sub, d); };

  // ── the reference: the sound (speech frames) or another subtitle ──
  std::vector<Part> parts;
  double t_decode = 0, t_vad = 0, read_seconds = 0, t_check = 0;
  int engines = 0;
  std::vector<int16_t> whole_pcm;  // --pcm: the whole film's samples, saved before
  if (!pcm_path.empty()) {
    const std::string bytes = read_all(pcm_path);
    whole_pcm.resize(bytes.size() / 2);
    std::memcpy(whole_pcm.data(), bytes.data(), whole_pcm.size() * 2);
    if (dur <= 0) dur = whole_pcm.size() / (double)kRate;
  }
  // the film's length, before choosing stretches (in Cue the playing engine already knows it)
  auto ensure_dur = [&]() {
    if (dur > 0) return;
    std::vector<int16_t> probe;
    const double t0 = now();
    read_sound(film, 0, 1, probe, &dur);
    t_decode += now() - t0;
    ++engines;
  };
  // hears `starts` (empty: the whole film) into `out`; every stretch gets its own detector, as in
  // the helper (one engine per stretch), started `warm` seconds early when asked
  auto listen = [&](const std::vector<double>& starts, std::vector<Part>& out) -> bool {
    if (starts.empty()) {
      std::vector<int16_t> pcm;
      const double t0 = now();
      if (!whole_pcm.empty()) pcm = whole_pcm;
      else if (!read_sound(film, 0, 0, pcm, &dur)) return false;
      t_decode += now() - t0;
      if (whole_pcm.empty()) ++engines;
      if (!save_pcm.empty() && whole_pcm.empty()) {
        std::ofstream f(save_pcm, std::ios::binary);
        f.write((const char*)pcm.data(), (std::streamsize)(pcm.size() * 2));
      }
      if (dur <= 0) dur = pcm.size() / (double)kRate;
      read_seconds += pcm.size() / (double)kRate;
      const double t1 = now();
      Part p;
      p.speech = detect_speech(pcm.data(), pcm.size(), vad_mode);
      t_vad += now() - t1;
      out.push_back(std::move(p));
      return true;
    }
    for (double s : starts) {
      Part p;
      p.start = std::max(0.0, dur > 0 ? std::min(s, dur - 1) : s);
      const double w0 = std::max(0.0, p.start - std::max(0.0, warm)), lead = p.start - w0;
      std::vector<int16_t> pcm;
      const double t0 = now();
      bool ok;
      if (!whole_pcm.empty()) {
        const size_t a = std::min(whole_pcm.size(), (size_t)(w0 * kRate));
        const size_t b = std::min(whole_pcm.size(), (size_t)((p.start + len) * kRate));
        pcm.assign(whole_pcm.begin() + a, whole_pcm.begin() + b);
        ok = !pcm.empty();
      } else {
        ok = read_sound(film, w0, len + lead, pcm, nullptr);
        ++engines;
      }
      t_decode += now() - t0;
      if (!ok) continue;
      if (!save_pcm.empty() && starts.size() == 1 && whole_pcm.empty()) {  // (one stretch: its samples, to check where the engine landed)
        std::ofstream f(save_pcm, std::ios::binary);
        f.write((const char*)pcm.data(), (std::streamsize)(pcm.size() * 2));
      }
      const double t1 = now();
      auto speech = detect_speech(pcm.data(), pcm.size(), vad_mode);
      t_vad += now() - t1;
      const size_t drop = std::min(speech.size(), (size_t)std::lround(lead * kFps));
      p.speech.assign(speech.begin() + (long)drop, speech.end());
      read_seconds += pcm.size() / (double)kRate;
      out.push_back(std::move(p));
    }
    return !out.empty();
  };

  bool use_ref = !ref.empty();
  if (use_ref) {
    const double t0 = now();
    Subtitle r;
    bool ok = false;
    if (ref.rfind("track:", 0) == 0 || ref == "auto") {
      std::vector<subref::Track> tracks;
      size_t n = (size_t)std::atoi(ref.c_str() + 6);
      if (ref == "auto") {  // (the film's own best track, decision 5 of the study)
        subref::read_tracks(film, tracks, nullptr, ref_text);
        const int b = subref::best_reference(tracks);
        if (b < 0) { std::fprintf(stderr, "o filme nao tem faixa que sirva de referencia\n"); return 2; }
        n = (size_t)b;
        std::printf("referencia: track:%zu (%s, %s)\n", n, tracks[n].codec.c_str(), tracks[n].language.c_str());
      }
      if (subref::read_tracks(film, tracks, nullptr, ref_text) && n < tracks.size()) { r = subref::as_subtitle(tracks[n]); ok = !r.cues.empty(); }
    } else {
      ok = parse_subtitle(read_all(ref), r);
    }
    if (!ok) { std::fprintf(stderr, "referencia nao lida: %s\n", ref.c_str()); return 2; }
    if (ref_shift != 0) for (auto& c : r.cues) { c.start += ref_shift; c.end += ref_shift; }  // (a bad track, for testing)
    t_decode = now() - t0;
    if (check_ref) {
      // the reference itself checked against the sound, on stretches chosen on it
      const double t1 = now();
      ensure_dur();
      std::vector<Part> heard;
      const bool heard_ok = listen(parts_k > 0 ? choose_on(r, dur) : std::vector<double>{}, heard);
      const Fit rf = heard_ok ? fit_parts(heard, r, dur, range, ratios) : Fit{};
      t_check = now() - t1;
      const bool sure = heard_ok && rf.runner_up <= 0.5f;
      const bool matches = sure && std::fabs(rf.delay) <= 0.3 && std::fabs(rf.ratio - 1.0) < 1e-9;
      std::printf("referencia contra o som: atraso %+.2f s, razao %s, segundo lugar %.2f, %.2f s -> %s\n", rf.delay,
                  ratio_name(rf.ratio).c_str(), rf.runner_up, t_check,
                  matches ? "confere, fica a faixa" : sure ? "NAO confere, a legenda vai pelo som" : "sem certeza pelo som, fica a faixa");
      if (sure && !matches) { use_ref = false; parts = std::move(heard); }
    }
    if (use_ref) {
      double end = 0;
      for (auto& c : r.cues) end = std::max(end, c.end);
      if (dur <= 0) dur = end + 5;
      Part p;
      p.start = 0;
      p.speech = line_frames(r, 1.0, (size_t)(dur * kFps));
      // (another subtitle's lines are already clean: +1 in a line, -1 between lines; --ref-local:
      // like the sound, each frame minus the 3 s around it, so that long runs of near-continuous
      // lines weigh nothing and the starts and stops carry the fit)
      if (ref_local) p.evidence = speech_evidence(p.speech);
      else {
        p.evidence.resize(p.speech.size());
        for (size_t i = 0; i < p.speech.size(); ++i) p.evidence[i] = p.speech[i] ? 1.f : -1.f;
      }
      parts.clear();
      parts.push_back(std::move(p));
      read_seconds = dur;
    }
  } else {
    if (parts_k > 0 || tail) ensure_dur();
    if (!listen(choose(dur), parts)) { std::fprintf(stderr, "som nao lido: %s\n", film.c_str()); return 3; }
  }
  if (!save_vad.empty() && parts.size() == 1) {
    std::ofstream f(save_vad, std::ios::binary);
    f.write((const char*)parts[0].speech.data(), (std::streamsize)parts[0].speech.size());
  }

  // ── the fit ──
  const double t2 = now();
  const Fit fit = fit_parts(parts, sub, dur, range, ratios);
  const double t_fit = now() - t2;
  Cuts found;
  double t_cuts = 0;
  if (cuts) {
    const double t3 = now();
    found = find_cuts(parts, sub, fit.ratio, fit.delay, dur, range, (float)penalty, use_ref ? 0.f : 6.f);
    t_cuts = now() - t3;
  }
  if (!out_path.empty()) {  // (without cuts: the whole subtitle moved by the one fit, for checking)
    Cuts one = found;
    if (one.stretches.empty()) one.stretches.push_back(Stretch{0, speech_cues(sub) ? speech_cues(sub) - 1 : 0, fit.delay, 0});
    std::ofstream f(std::filesystem::u8path(out_path), std::ios::binary);
    const std::string c = corrected_copy(sub, fit.ratio, one);
    f.write(c.data(), (std::streamsize)c.size());
  }
  const Usage u = usage();
  const double total = now() - t_begin;

  // ── what was found ──
  std::printf("legenda: %zu linhas (%zu de fala)\n", sub.cues.size(), speech_cues(sub));
  std::printf("ouvido: %zu trecho(s), %.0f s de som (%d motor(es)), filme de %.0f s\n", parts.size(), read_seconds, engines, dur);
  if (!use_ref && parts.size() > 1) {
    std::printf("trechos (%s%s): ", pick.c_str(), warm > 0 ? (", aquecendo " + std::to_string((int)warm) + " s").c_str() : "");
    for (size_t i = 0; i < parts.size(); ++i)
      std::printf("%s%d:%02d (%d)", i ? ", " : "", (int)parts[i].start / 60, (int)parts[i].start % 60, rhythm_edges(sub, parts[i].start, len));
    std::printf("   [entre parenteses: comecos e fins de fala no trecho]\n");
  }
  std::printf("atraso: %+.2f s   razao: %s   nota: z %.1f, segundo lugar %.2f\n", fit.delay, ratio_name(fit.ratio).c_str(), fit.z, fit.runner_up);
  std::printf("fala dentro das linhas: %.0f%%   linhas com fala: %.0f%%   trechos: ", fit.speech_in_lines * 100, fit.lines_on_speech * 100);
  for (size_t i = 0; i < fit.part_delay.size(); ++i) std::printf("%s%+.2f (z %.1f)", i ? ", " : "", fit.part_delay[i], fit.part_z[i]);
  std::printf("\n");
  if (cuts) {
    std::printf("cortes: %zu\n", found.stretches.size() ? found.stretches.size() - 1 : 0);
    for (auto& s : found.stretches) std::printf("  a partir de %.1f s do filme: %+.2f s (linhas %zu a %zu)\n", s.film_from, s.delay, s.first, s.last);
  }
  std::printf("tempo: %.2f s (som %.2f, detector %.3f, encaixe %.3f, cortes %.3f)   processador: %.2f s   memoria (pico): %.1f MB\n",
              total, t_decode, t_vad, t_fit, t_cuts, u.cpu, u.peak_mb);
  if (json) {
    std::printf("JSON {\"delay\":%.3f,\"ratio\":%.9f,\"z\":%.3f,\"runner_up\":%.4f,\"score\":%.1f,\"speech_in_lines\":%.4f,"
                "\"lines_on_speech\":%.4f,\"spread\":%.3f,\"parts\":%zu,\"read_seconds\":%.1f,\"engines\":%d,\"dur\":%.2f,"
                "\"t_total\":%.3f,\"t_decode\":%.3f,\"t_vad\":%.4f,\"t_fit\":%.4f,\"t_cuts\":%.4f,\"cpu\":%.3f,\"peak_mb\":%.1f,"
                "\"speech_cues\":%zu,\"part_delay\":[",
                fit.delay, fit.ratio, fit.z, fit.runner_up, fit.score, fit.speech_in_lines, fit.lines_on_speech, fit.spread,
                parts.size(), read_seconds, engines, dur, total, t_decode, t_vad, t_fit, t_cuts, u.cpu, u.peak_mb, speech_cues(sub));
    for (size_t i = 0; i < fit.part_delay.size(); ++i) std::printf("%s%.3f", i ? "," : "", fit.part_delay[i]);
    std::printf("],\"part_z\":[");
    for (size_t i = 0; i < fit.part_z.size(); ++i) std::printf("%s%.2f", i ? "," : "", fit.part_z[i]);
    std::printf("],\"stretches\":[");
    for (size_t i = 0; i < found.stretches.size(); ++i)
      std::printf("%s{\"from\":%.2f,\"delay\":%.3f,\"first\":%zu,\"last\":%zu}", i ? "," : "", found.stretches[i].film_from,
                  found.stretches[i].delay, found.stretches[i].first, found.stretches[i].last);
    std::printf("],\"candidates\":[");
    for (size_t i = 0; i < found.candidates.size(); ++i) std::printf("%s%.3f", i ? "," : "", found.candidates[i]);
    std::printf("],\"tried\":[");
    for (size_t i = 0; i < fit.tried.size(); ++i)
      std::printf("%s{\"ratio\":%.9f,\"delay\":%.3f,\"score\":%.1f,\"z\":%.3f,\"runner_up\":%.4f}", i ? "," : "", fit.tried[i].ratio,
                  fit.tried[i].delay, fit.tried[i].score, fit.tried[i].z, fit.tried[i].runner_up);
    std::printf("],\"sub\":\"%s\"}\n", json_escape(subpath).c_str());
  }
  return 0;
}
