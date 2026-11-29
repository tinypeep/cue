// (1.4.2, "mostrar uma pasta") A folder of the person's own on the home, in place of the recent
// files: what is in it, newest first, a show's episodes as one entry.
//
// Read on a worker (never while the home is drawn), at most two levels down, with limits for a
// huge folder; nothing is opened to read it (a file kept in the cloud would be downloaded): only
// the folder's own listing, names, kinds and dates. What was watched comes from the recents, and
// only from them.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "recents_view.h"
#include "remote_proto.h"
#include "store.h"

namespace home_folder {

// limits: two levels under the folder (a show's folder, its seasons), and a ceiling on what is
// looked at, so a folder of a whole disk answers in a moment and keeps little in memory
constexpr int kDepth = 2;
constexpr int kMaxDirs = 400;        // folders listed
constexpr int kMaxEntries = 20000;   // names looked at
constexpr int kMaxFiles = 4000;      // playable files kept

// One name in a folder's listing, as the platform gives it.
struct Entry {
  std::string name;      // UTF-8
  bool dir = false;
  bool hidden = false;   // hidden or system (the recycle bin, "System Volume Information")
  bool link = false;     // a folder that is only a link to another place (a junction, a symlink)
  bool cloud = false;    // a file kept only in the cloud (OneDrive): never opened for a picture
  bool bad_name = false; // a name the platform cannot give back as it was (a broken character)
  int64_t arrived = 0;   // when it came to this disk (unix seconds; 0 unknown)
};
// Lists one folder; false when it cannot be read (gone, no access, the drive asleep and away).
using Lister = std::function<bool(const std::string& dir, std::vector<Entry>& out)>;

struct File {
  std::string path, name;
  int64_t arrived = 0;
  bool cloud = false;
};
struct Scan {
  bool found = false;      // the folder itself could be read
  bool truncated = false;  // a limit was reached (the newest of what was looked at)
  std::vector<File> files;
};

inline std::string lower(std::string_view v) {
  std::string o(v);
  for (auto& c : o) c = (char)std::tolower((unsigned char)c);
  return o;
}

// a release's sample ("Sample/", "film-sample.mkv"): not something to watch
inline bool sample_dir(std::string_view name) {
  const std::string l = lower(name);
  return l == "sample" || l == "samples";
}
inline bool sample_file(std::string_view name) {
  const size_t dot = name.rfind('.');
  const std::string stem = lower(name.substr(0, dot == std::string_view::npos ? name.size() : dot));
  if (stem == "sample") return true;
  if (stem.size() > 7 && stem.compare(stem.size() - 6, 6, "sample") == 0) {
    const char c = stem[stem.size() - 7];
    return c == '-' || c == '.' || c == '_' || c == ' ';
  }
  return false;
}

inline std::string join(const std::string& dir, const std::string& name, char sep) {
  if (dir.empty()) return name;
  const char last = dir.back();
  return last == '\\' || last == '/' ? dir + name : dir + sep + name;
}

inline Scan scan(const std::string& root, const Lister& list, char sep = '\\') {
  Scan out;
  struct Dir { std::string path; int depth; };
  std::vector<Dir> todo{{root, 0}};
  int dirs = 0, seen = 0;
  for (size_t at = 0; at < todo.size(); ++at) {
    if (dirs >= kMaxDirs || seen >= kMaxEntries) { out.truncated = true; break; }
    std::vector<Entry> entries;
    ++dirs;
    if (!list(todo[at].path, entries)) {
      if (at == 0) return out;  // the folder itself is not there
      continue;                 // a subfolder that cannot be read: the rest still shows
    }
    if (at == 0) out.found = true;
    for (const Entry& e : entries) {
      if (++seen > kMaxEntries) { out.truncated = true; break; }
      if (e.name.empty() || e.name == "." || e.name == ".." || e.hidden || e.bad_name || e.name[0] == '.') continue;
      if (e.dir) {
        if (e.link || todo[at].depth >= kDepth || sample_dir(e.name)) continue;
        todo.push_back({join(todo[at].path, e.name, sep), todo[at].depth + 1});
        continue;
      }
      if (!remote::is_playable_name(e.name) || sample_file(e.name)) continue;
      out.files.push_back({join(todo[at].path, e.name, sep), e.name, e.arrived, e.cloud});
    }
    // (only the newest are ever shown: past the ceiling, the oldest go)
    if ((int)out.files.size() > kMaxFiles) {
      std::nth_element(out.files.begin(), out.files.begin() + kMaxFiles, out.files.end(),
                       [](const File& a, const File& b) { return a.arrived > b.arrived; });
      out.files.resize(kMaxFiles);
      out.truncated = true;
    }
  }
  return out;
}

// What the recents know of a file : where it was left, its
// length, whether it was watched to its end, when it was last opened.
struct Recall {
  bool known = false;
  double pos = 0, dur = 0;
  bool seen = false;
  int64_t last = 0;
  std::string artist;
  int chapters = 0, chapter = -1;
};
using Recaller = std::function<Recall(const std::string& path)>;

// One entry of the folder on the home: a file, or a show (its episodes together).
struct Item {
  std::string open;      // the file it opens: the film, or the episode to watch next
  std::string title;     // the show's name, or the file name without its extension
  std::string episode;   // "S01E04" for a show (the one it opens), else ""
  std::string id;        // the show (remote::series_id), "" for a single file
  int episodes = 1;
  int64_t arrived = 0;   // the newest of its files
  bool audio = false;
  bool cloud = false;
};

// The episode a show's entry opens (Biel, 25/11: the next to watch): the one left halfway; else the
// one after the last watched (that one again when it is the last there is); nothing watched yet,
// the first. `eps` in the show's order.
inline size_t next_to_watch(const std::vector<const File*>& eps, const Recaller& recall) {
  int best = -1;
  int64_t last = -1;
  Recall br;
  for (size_t i = 0; i < eps.size(); ++i) {
    const Recall r = recall ? recall(eps[i]->path) : Recall{};
    if (!r.known) continue;
    if (r.last > last) { last = r.last; best = (int)i; br = r; }
  }
  if (best < 0) return 0;
  if (br.seen && best + 1 < (int)eps.size()) return (size_t)best + 1;
  return (size_t)best;
}

// in the show's order: by season and episode when both have them, else by the name, naturally
inline bool episode_before(const File* a, const File* b) {
  int sa = 0, ea = 0, sb = 0, eb = 0;
  const bool ka = remote::episode_of(a->name, sa, ea), kb = remote::episode_of(b->name, sb, eb);
  if (ka && kb && (sa != sb || ea != eb)) return sa != sb ? sa < sb : ea < eb;
  return remote::natural_less(a->name, b->name);
}

inline std::vector<Item> items(const Scan& s, const Recaller& recall, size_t max) {
  // the shows: their episodes together, wherever they sit in the folder
  std::map<std::string, std::vector<const File*>> shows;
  std::vector<const File*> singles;
  for (const File& f : s.files) {
    const std::string id = remote::series_id(f.name);
    if (id.empty()) singles.push_back(&f);
    else shows[id].push_back(&f);
  }
  std::vector<Item> out;
  auto title_of = [](const std::string& name) {
    const size_t dot = name.rfind('.');
    return dot != std::string::npos && dot > 0 ? name.substr(0, dot) : name;
  };
  for (const File* f : singles) {
    Item it;
    it.open = f->path;
    it.title = title_of(f->name);
    it.arrived = f->arrived;
    it.audio = remote::is_audio_name(f->name);
    it.cloud = f->cloud;
    out.push_back(std::move(it));
  }
  for (auto& [id, eps] : shows) {
    std::sort(eps.begin(), eps.end(), episode_before);
    const File* f = eps[next_to_watch(eps, recall)];
    Item it;
    it.open = f->path;
    it.id = id;
    it.title = remote::series_title(f->name);
    it.episode = remote::episode_label(f->name);
    if (it.title.empty()) { it.title = title_of(f->name); it.episode.clear(); }
    it.episodes = (int)eps.size();
    for (const File* e : eps) it.arrived = std::max(it.arrived, e->arrived);
    it.audio = remote::is_audio_name(f->name);
    it.cloud = f->cloud;
    out.push_back(std::move(it));
  }
  // newest first (the date each one came to the disk); the same moment: by name
  std::sort(out.begin(), out.end(), [](const Item& a, const Item& b) {
    if (a.arrived != b.arrived) return a.arrived > b.arrived;
    return remote::natural_less(a.title, b.title);
  });
  if (out.size() > max) out.resize(max);
  return out;
}

// What the home shows with a folder on (Biel, 25/11): with the recents kept and the pictures on,
// the recents' entry to continue first, apart ("continuar": the last thing left halfway, wherever
// it is on the PC), then the folder's newest (3 with pictures; a list of words: its 6 newest, no
// "continuar", as the recents' own list of words). The one to continue is not shown twice (the
// file, or its show). `recents` empty: nothing of the files is known
// then, and `recall` answers nothing.
struct Shown {
  LiveRecent e;
  bool recalled = false;  // the recents know it: its picture (when there is one), where it was left
  int64_t arrived = 0;    // a folder's entry: when it came (0 for the one to continue)
  bool cloud = false;
};
inline std::vector<Shown> home_list(const std::vector<RecentFile>& recents, bool covers, const Scan& scan,
                                    const Recaller& recall, bool& cont) {
  std::vector<Shown> out;
  cont = false;
  if (covers && !recents.empty()) {
    std::vector<LiveRecent> lr = live_recents(recents, 24);
    home_order(lr, 1);
    if (!lr.empty() && home_resumable(lr[0])) {
      Shown c;
      c.e = lr[0];
      c.recalled = true;
      out.push_back(std::move(c));
      cont = true;
    }
  }
  const size_t want = covers ? 3 : 6;
  const std::string cont_path = cont ? normalize_path(out[0].e.path) : std::string();
  const std::string cont_show = cont ? remote::series_id(file_name(out[0].e.path)) : std::string();
  for (const Item& it : items(scan, recall, want + 1)) {
    if (out.size() - (cont ? 1 : 0) >= want) break;
    if (cont && (normalize_path(it.open) == cont_path || (!it.id.empty() && it.id == cont_show))) continue;
    Shown sh;
    LiveRecent& r = sh.e;
    r.path = it.open;
    r.title = it.title;
    r.episode = it.episode;
    r.episodes = it.episodes;
    r.audio = it.audio;
    const Recall rc = recall ? recall(it.open) : Recall{};
    if (rc.known) {
      r.pos = rc.pos; r.dur = rc.dur; r.seen = rc.seen; r.last = rc.last;
      r.artist = rc.artist; r.chapters = rc.chapters; r.chapter = rc.chapter;
      sh.recalled = true;
    }
    r.kind = recent_kind(file_name(it.open), r.audio, !r.episode.empty(), r.dur, r.chapters);
    sh.arrived = it.arrived;
    sh.cloud = it.cloud;
    out.push_back(std::move(sh));
  }
  return out;
}

// The folder's name for the home's title and the menu ("D:\Filmes" -> "Filmes"; a drive's root
// keeps its letter, "D:").
inline std::string display_name(std::string path) {
  while (path.size() > 1 && (path.back() == '\\' || path.back() == '/') && !(path.size() == 3 && path[1] == ':')) path.pop_back();
  if (path.size() == 3 && path[1] == ':') return path.substr(0, 2);
  const size_t cut = path.find_last_of("\\/");
  std::string n = cut == std::string::npos ? path : path.substr(cut + 1);
  return n.empty() ? path : n;
}

}  // namespace home_folder
