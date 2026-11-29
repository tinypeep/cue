// Do a film's keyframes fall on its cuts? (27/11, for the room's light landing on the cut: the light can
// take a keyframe's colours ahead of time, cheaply, but that only helps where the encoder put a keyframe on
// the cut.) Windows-only diagnostic: reads nothing but the films, writes only the report.
//   make keyframe-cuts
//   cue-cortes.exe <folder with libmpv-2.dll> <report.txt> <film> [film...]
// For each film: the keyframes from its own index (the Cue's reader, keyframe_index.h), and the cuts in
// 10 minutes from 20% in, found by the engine itself (libavfilter's scdet on a tiny copy of each frame,
// decoded as fast as it goes). A cut "has a keyframe" when one is within a frame and a half of it.
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../src/core/keyframe_index.h"

extern "C" {
typedef struct mpv_handle mpv_handle;
typedef struct mpv_event { int event_id; int error; uint64_t reply_userdata; void* data; } mpv_event;
typedef struct mpv_event_log_message { const char* prefix; const char* level; const char* text; int log_level; } mpv_event_log_message;
}
enum { EV_SHUTDOWN = 1, EV_LOG = 2, EV_END_FILE = 7, EV_FILE_LOADED = 8 };
enum { FMT_DOUBLE = 5 };

struct Api {
  mpv_handle* (*create)();
  int (*initialize)(mpv_handle*);
  void (*terminate_destroy)(mpv_handle*);
  int (*set_option_string)(mpv_handle*, const char*, const char*);
  int (*command)(mpv_handle*, const char**);
  mpv_event* (*wait_event)(mpv_handle*, double);
  int (*request_log_messages)(mpv_handle*, const char*);
  int (*get_property)(mpv_handle*, const char*, int, void*);
  char* (*get_property_string)(mpv_handle*, const char*);
  void (*free)(void*);
};

template <class F>
static bool sym(HMODULE m, const char* name, F& out) {
  out = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name)));
  return out != nullptr;
}

static std::string utf8(const std::wstring& w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

// the file's own keyframe index, as the preview helper reads it (thumbhost.cpp)
static std::vector<double> read_keyframe_index(const std::wstring& path) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_RANDOM_ACCESS, nullptr);
  if (f == INVALID_HANDLE_VALUE) return {};
  std::vector<double> k;
  LARGE_INTEGER size{};
  if (GetFileSizeEx(f, &size) && size.QuadPart > 0) {
    auto read = [&](uint64_t at, size_t n, void* out) -> bool {
      if (at > (uint64_t)size.QuadPart || n > (uint64_t)size.QuadPart - at) return false;
      LARGE_INTEGER p; p.QuadPart = (LONGLONG)at;
      DWORD got = 0;
      return SetFilePointerEx(f, p, nullptr, FILE_BEGIN) && ReadFile(f, out, (DWORD)n, &got, nullptr) && got == n;
    };
    k = keyframes::read_index(read, (uint64_t)size.QuadPart);
  }
  CloseHandle(f);
  return k;
}

struct Pass { bool ok = false; std::string why, codec, size; double from = -1, to = -1, fps = 0, secs = 0; std::vector<double> cuts, score; };

// the cuts in [start, start + length] of the film, by the engine
static Pass find_cuts(const Api& api, const std::string& film, const char* graph, double length) {
  Pass r;
  mpv_handle* h = api.create();
  if (!h) { r.why = "o motor nao abriu"; return r; }
  auto o = [&](const char* k, const char* v) { api.set_option_string(h, k, v); };
  o("config", "no"); o("terminal", "no"); o("vo", "null"); o("ao", "null"); o("audio", "no"); o("sub", "no");
  o("untimed", "yes"); o("hwdec", "auto-copy"); o("vd-lavc-skiploopfilter", "all"); o("vd-lavc-fast", "yes");
  o("vd-lavc-threads", "0"); o("input-default-bindings", "no"); o("osc", "no"); o("keep-open", "no");
  o("start", "20%"); o("length", std::to_string((int)length).c_str()); o("vf", graph); o("idle", "yes");
  if (api.initialize(h) < 0) { api.terminate_destroy(h); r.why = "o motor nao iniciou"; return r; }
  api.request_log_messages(h, "v");
  const char* cmd[] = {"loadfile", film.c_str(), nullptr};
  api.command(h, cmd);
  const auto t0 = std::chrono::steady_clock::now();
  bool loaded = false, filter_failed = false;
  std::string line;
  double pending_t = -1;
  for (;;) {
    mpv_event* e = api.wait_event(h, 1.0);
    if (!e) continue;
    if (e->event_id == EV_LOG) {
      auto* m = static_cast<mpv_event_log_message*>(e->data);
      line += m->text ? m->text : "";
      size_t nl;
      while ((nl = line.find('\n')) != std::string::npos) {
        const std::string l = line.substr(0, nl);
        line.erase(0, nl + 1);
        // (each cut: its frame's time, then its strength)
        size_t at = l.find("pts_time:");
        if (at != std::string::npos) pending_t = atof(l.c_str() + at + 9);
        at = l.find("lavfi.scd.score=");
        if (at != std::string::npos && pending_t >= 0) { r.cuts.push_back(pending_t); r.score.push_back(atof(l.c_str() + at + 16)); pending_t = -1; }
        if (strstr(graph, "select=") && at == std::string::npos && pending_t >= 0) { r.cuts.push_back(pending_t); r.score.push_back(100); pending_t = -1; }
        if (l.find("No such filter") != std::string::npos || l.find("Disabling filter") != std::string::npos ||
            l.find("could not be added") != std::string::npos) filter_failed = true;
      }
    } else if (e->event_id == EV_FILE_LOADED) {
      loaded = true;
      if (char* s = api.get_property_string(h, "video-codec")) { r.codec = s; api.free(s); }
      double w = 0, hh = 0;
      api.get_property(h, "width", FMT_DOUBLE, &w); api.get_property(h, "height", FMT_DOUBLE, &hh);
      if (w > 0) r.size = std::to_string((int)w) + "x" + std::to_string((int)hh);
      api.get_property(h, "container-fps", FMT_DOUBLE, &r.fps);
      double d = 0;
      api.get_property(h, "duration", FMT_DOUBLE, &d);
      r.from = 0.2 * d; r.to = std::min(d, r.from + length);
    } else if (e->event_id == EV_END_FILE || e->event_id == EV_SHUTDOWN) {
      break;
    }
  }
  r.secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  api.terminate_destroy(h);
  if (!loaded) { r.why = "o filme nao abriu"; return r; }
  if (filter_failed) { r.why = "filtro"; return r; }
  r.ok = true;
  return r;
}

int wmain(int argc, wchar_t** argv) {
  if (argc < 4) { fwprintf(stderr, L"cue-cortes.exe <pasta com libmpv-2.dll> <relatorio.txt> <filme> [filme...]\n"); return 2; }
  std::wstring dll = std::wstring(argv[1]) + L"\\libmpv-2.dll";
  HMODULE m = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
  if (!m) { fwprintf(stderr, L"nao achei %ls\n", dll.c_str()); return 2; }
  Api api{};
  if (!(sym(m, "mpv_create", api.create) && sym(m, "mpv_initialize", api.initialize) && sym(m, "mpv_terminate_destroy", api.terminate_destroy) &&
        sym(m, "mpv_set_option_string", api.set_option_string) && sym(m, "mpv_command", api.command) && sym(m, "mpv_wait_event", api.wait_event) &&
        sym(m, "mpv_request_log_messages", api.request_log_messages) && sym(m, "mpv_get_property", api.get_property) &&
        sym(m, "mpv_get_property_string", api.get_property_string) && sym(m, "mpv_free", api.free))) {
    fwprintf(stderr, L"motor antigo demais\n"); return 2;
  }
  FILE* out = _wfopen(argv[2], L"ab");
  if (!out) return 2;
  const double kLength = 600;
  // scdet's strength of a cut (0..100): the clear ones are 10 and up (ffmpeg's own default); weaker ones
  // (4..10) are cuts between alike pictures, or a flash or a fast move: counted apart
  const char* graphs[] = {"lavfi=[scale=96:54:flags=fast_bilinear,scdet=threshold=4,metadata=mode=select:key=lavfi.scd.time,metadata=mode=print:key=lavfi.scd.score]",
                          "lavfi=[scale=96:54:flags=fast_bilinear,select=gt(scene\\,0.3),metadata=mode=print]"};
  for (int i = 3; i < argc; ++i) {
    const std::wstring path = argv[i];
    std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
    fwprintf(stdout, L"%ls\n", name.c_str());
    fflush(stdout);
    fprintf(out, "\r\n== %s\r\n", utf8(name).c_str());
    const std::vector<double> K = read_keyframe_index(path);
    Pass p;
    for (const char* g : graphs) { p = find_cuts(api, utf8(path), g, kLength); if (p.ok || p.why != "filtro") break; }
    if (!p.ok) { fprintf(out, "   nao deu: %s\r\n", p.why.c_str()); fflush(out); continue; }
    fprintf(out, "   %s %s, %.3f quadros/s | trecho %.0f a %.0f s, lido em %.0f s\r\n", p.codec.c_str(), p.size.c_str(), p.fps,
            p.from, p.to, p.secs);
    // the keyframes: how many, how far apart, and whether the spacing is fixed (an encoder that ignores cuts)
    if (K.size() < 2) {
      fprintf(out, "   keyframes: o arquivo nao tem indice que o Cue leia (o 4b nao funcionaria aqui)\r\n");
    } else {
      std::vector<double> gaps;
      for (size_t j = 1; j < K.size(); ++j) gaps.push_back(K[j] - K[j - 1]);
      std::vector<double> sg = gaps; std::sort(sg.begin(), sg.end());
      const double med = sg[sg.size() / 2];
      int same = 0; for (double g : gaps) same += std::fabs(g - med) < 0.06;
      fprintf(out, "   keyframes no indice: %zu, um a cada %.2f s (mediana; menor %.2f, maior %.2f); %d%% no mesmo espaco\r\n",
              K.size(), med, sg.front(), sg.back(), (int)std::lround(100.0 * same / gaps.size()));
    }
    const double frame = p.fps > 0 ? 1 / p.fps : 1 / 24.0, tol = 1.5 * frame;
    std::vector<double> all = p.cuts, clear;
    // (the engine starts decoding at the keyframe before the window: what comes before it is not counted)
    all.clear();
    for (size_t j = 0; j < p.cuts.size(); ++j) {
      if (p.cuts[j] < p.from - 0.01 || p.cuts[j] > p.to + 0.01) continue;
      all.push_back(p.cuts[j]);
      if (p.score[j] >= 10) clear.push_back(p.cuts[j]);
    }
    std::sort(all.begin(), all.end());
    p.cuts = clear;
    const size_t C = p.cuts.size();
    if (C == 0 || K.size() < 2) {
      fprintf(out, "   cortes no trecho: %zu\r\n", C);
      fflush(out);
      continue;
    }
    // the index's clock can be shifted from the engine's (an MP4 edit list): the shift most cuts agree on
    double offset = 0;
    {
      std::map<long, int> votes;
      for (double c : p.cuts) {
        auto it = std::lower_bound(K.begin(), K.end(), c - 1.0);
        for (; it != K.end() && *it <= c + 1.0; ++it) ++votes[std::lround((*it - c) * 100)];
      }
      int best = 0; long at = 0;
      for (auto& [k, v] : votes) { int s = v + (votes.count(k - 1) ? votes[k - 1] : 0) + (votes.count(k + 1) ? votes[k + 1] : 0); if (s > best) { best = s; at = k; } }
      if (best >= 3 && best >= (int)(0.2 * C) && at != 0) offset = at / 100.0;
    }
    auto has_keyframe = [&](double c) {
      auto it = std::lower_bound(K.begin(), K.end(), c + offset - tol);
      return it != K.end() && *it <= c + offset + tol;
    };
    size_t hit = 0;
    for (double c : p.cuts) hit += has_keyframe(c);
    size_t kin = 0, kcut = 0;
    for (double k : K) {
      const double t = k - offset;
      if (t < p.from || t > p.to) continue;
      ++kin;
      auto it = std::lower_bound(p.cuts.begin(), p.cuts.end(), t - tol);
      kcut += it != p.cuts.end() && *it <= t + tol;
    }
    size_t hit_all = 0;
    for (double c : all) hit_all += has_keyframe(c);
    const int pct = (int)std::lround(100.0 * hit / C);
    fprintf(out, "   cortes claros no trecho: %zu (um a cada %.1f s); com keyframe no corte: %zu (%d%%)%s\r\n", C, (p.to - p.from) / C, hit, pct,
            offset != 0 ? (" [relogio do indice deslocado " + std::to_string(offset) + " s]").c_str() : "");
    fprintf(out, "   contando tambem os cortes fracos (parecidos, ou flash): %zu, com keyframe %zu (%d%%)\r\n", all.size(), hit_all,
            all.empty() ? 0 : (int)std::lround(100.0 * hit_all / all.size()));
    fprintf(out, "   keyframes no trecho: %zu, dos quais %zu num corte claro\r\n", kin, kcut);
    fprintf(out, "   => %s\r\n", pct >= 70 ? "o 4b funciona bem neste filme" : pct >= 30 ? "o 4b funciona em parte (o resto fica como o 4)"
                                                                               : "o 4b quase nao ajuda aqui (fica como o 4)");
    fflush(out);
  }
  fclose(out);
  return 0;
}
