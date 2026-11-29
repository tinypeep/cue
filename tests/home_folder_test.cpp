// (1.4.2, "mostrar uma pasta") the folder on the home, read and put in order (home_folder.h):
//  * two levels down at most; hidden and system things, links to other places, samples and what
//    is not a video or a song are left out; a name that cannot be kept as it was (a broken
//    character) too; accents, emoji, very long names are kept
//  * the folder gone: nothing, "not found"; a subfolder that cannot be read: the rest still shows
//  * a huge folder: ceilings on the folders and the names looked at, little kept, fast
//  * newest first (when each came); a show's episodes in one entry, wherever they sit
//  * the episode a show opens (Biel, 25/11): the one left halfway, else the one after the last
//    watched, else the first
//  * with the recents: "continuar" first (from anywhere on the PC, Biel 25/11), then the folder's
//    three newest (six as a list of words, without "continuar"), never the same thing twice
//  * with the recents off nothing of the files is known (no picture, no place)
//  * the lister is the only thing the reading uses: no file is ever opened (OneDrive would bring
//    down a file kept in the cloud)
#include "../src/core/home_folder.h"

#include <cassert>
#include <chrono>
#include <cstdio>
#include <map>

using namespace home_folder;

namespace {
// a folder tree in memory: path -> its entries; listing counts what was asked
struct Tree {
  std::map<std::string, std::vector<Entry>> dirs;
  std::vector<std::string> listed;
  Lister lister() {
    return [this](const std::string& d, std::vector<Entry>& out) {
      listed.push_back(d);
      auto it = dirs.find(d);
      if (it == dirs.end()) return false;
      out = it->second;
      return true;
    };
  }
};
Entry file(const std::string& n, int64_t t, bool cloud = false) { Entry e; e.name = n; e.arrived = t; e.cloud = cloud; return e; }
Entry dir(const std::string& n) { Entry e; e.name = n; e.dir = true; return e; }
bool has(const Scan& s, const std::string& name) {
  for (auto& f : s.files) if (f.name == name) return true;
  return false;
}
}  // namespace

int main() {
  int n = 0;
  const int64_t day = 86400, now = 1795600000;

  // ── what is read, and how far down ──
  {
    Tree t;
    Entry hid = file("escondido.mkv", now); hid.hidden = true;
    Entry lnk = dir("Atalho"); lnk.link = true;
    Entry bad = file("quebrado.mkv", now); bad.bad_name = true;
    t.dirs["D:\\Filmes"] = {dir("."), dir(".."), file("Duna.mkv", now - 3 * day), file("capa.jpg", now), file("leia.txt", now), hid, lnk, bad,
                            file(".oculto.mp4", now), dir("Séries"), dir("Sample"), dir("$RECYCLE.BIN"), file("Ação 🎬 – São Paulo.mp4", now - day),
                            file("Duna-sample.mkv", now), file("sample.mkv", now), file("Samples are fun.mkv", now - 9 * day), file("song.flac", now - 2 * day)};
    t.dirs["D:\\Filmes\\$RECYCLE.BIN"] = {file("lixo.mkv", now)};
    t.dirs["D:\\Filmes\\Atalho"] = {file("longe.mkv", now)};
    t.dirs["D:\\Filmes\\Sample"] = {file("amostra.mkv", now)};
    t.dirs["D:\\Filmes\\Séries"] = {dir("Twin Peaks")};
    t.dirs["D:\\Filmes\\Séries\\Twin Peaks"] = {dir("Season 1"), file("Twin.Peaks.S01E01.mkv", now - 30 * day)};
    t.dirs["D:\\Filmes\\Séries\\Twin Peaks\\Season 1"] = {file("Twin.Peaks.S01E02.mkv", now - 30 * day)};  // (three levels down: not read)
    // ($RECYCLE.BIN is hidden and system on Windows: the lister says so)
    t.dirs["D:\\Filmes"][11].hidden = true;
    const Scan s = scan("D:\\Filmes", t.lister());
    assert(s.found && !s.truncated);
    assert(has(s, "Duna.mkv") && has(s, "song.flac") && has(s, "Ação 🎬 – São Paulo.mp4") && has(s, "Twin.Peaks.S01E01.mkv"));
    assert(has(s, "Samples are fun.mkv"));  // (a title that only starts with the word)
    for (const char* no : {"capa.jpg", "leia.txt", "escondido.mkv", "quebrado.mkv", ".oculto.mp4", "Duna-sample.mkv", "sample.mkv",
                           "lixo.mkv", "longe.mkv", "amostra.mkv", "Twin.Peaks.S01E02.mkv"})
      assert(!has(s, no));
    for (auto& d : t.listed) assert(d.find("Season 1") == std::string::npos && d.find("Atalho") == std::string::npos);
    for (auto& f : s.files) if (f.name == "Twin.Peaks.S01E01.mkv") assert(f.path == "D:\\Filmes\\Séries\\Twin Peaks\\Twin.Peaks.S01E01.mkv");
    ++n;
  }
  // a drive's root ("D:\"): no doubled separator
  {
    Tree t;
    t.dirs["D:\\"] = {dir("Filmes"), file("a.mkv", now)};
    t.dirs["D:\\Filmes"] = {file("b.mkv", now)};
    const Scan s = scan("D:\\", t.lister());
    assert(s.files.size() == 2);
    for (auto& f : s.files) assert(f.path == "D:\\a.mkv" || f.path == "D:\\Filmes\\b.mkv");
    ++n;
  }
  // ── gone, and a subfolder that cannot be read ──
  {
    Tree t;
    Scan s = scan("E:\\Séries", t.lister());
    assert(!s.found && s.files.empty());
    t.dirs["E:\\Séries"] = {dir("Trancada"), file("a.mkv", now)};
    s = scan("E:\\Séries", t.lister());
    assert(s.found && s.files.size() == 1);
    t.dirs["E:\\Séries"] = {};
    s = scan("E:\\Séries", t.lister());
    assert(s.found && s.files.empty());  // (empty, not gone)
    ++n;
  }
  // ── a huge folder: ceilings, little kept, quick ──
  {
    Tree t;
    std::vector<Entry> root;
    for (int i = 0; i < 600; ++i) root.push_back(dir("pasta " + std::to_string(i)));
    for (int i = 0; i < 30000; ++i) root.push_back(file("clipe " + std::to_string(i) + ".mp4", now - i));
    t.dirs["F:\\Tudo"] = root;
    for (int i = 0; i < 600; ++i) t.dirs["F:\\Tudo\\pasta " + std::to_string(i)] = {file("x" + std::to_string(i) + ".mkv", now + i)};
    const auto t0 = std::chrono::steady_clock::now();
    const Scan s = scan("F:\\Tudo", t.lister());
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    assert(s.found && s.truncated);
    assert((int)s.files.size() <= kMaxFiles);
    assert((int)t.listed.size() <= kMaxDirs);
    // the newest of what was looked at are kept
    bool newest = false;
    for (auto& f : s.files) if (f.name == "clipe 0.mp4") newest = true;
    assert(newest);
    std::printf("home_folder: a folder of 30600 names in %.1f ms\n", ms);
    assert(ms < 2000);
    ++n;
  }

  // ── order, shows, the episode to open ──
  {
    Tree t;
    t.dirs["D:\\V"] = {file("Velho.mkv", now - 40 * day), file("Novo.mkv", now - day), dir("TP"), dir("RuPaul"),
                       file("Twin.Peaks.S01E03.mkv", now - 20 * day)};
    t.dirs["D:\\V\\TP"] = {file("Twin.Peaks.S01E01.mkv", now - 20 * day), file("Twin.Peaks.S01E02.mkv", now - 20 * day),
                           file("Twin.Peaks.S01E10.mkv", now - 2 * day)};
    t.dirs["D:\\V\\RuPaul"] = {file("RuPauls.Drag.Race.S18E14.mkv", now - 9 * day), file("RuPauls.Drag.Race.S18E15.mkv", now)};
    const Scan s = scan("D:\\V", t.lister());
    std::vector<Item> v = items(s, nullptr, 10);
    assert(v.size() == 4);
    assert(v[0].title == "RuPauls Drag Race" && v[0].episodes == 2);  // (its newest episode came today)
    assert(v[1].title == "Novo");
    assert(v[2].title == "Twin Peaks" && v[2].episodes == 4 && v[2].arrived == now - 2 * day);
    assert(v[3].title == "Velho");
    // nothing watched: the first episode (in the show's order: 10 after 3)
    assert(v[2].episode == "S01E01" && v[0].episode == "S18E14");
    // watched: the one left halfway; the one after the last seen; the last one seen again
    std::map<std::string, Recall> r;
    auto recall = [&](const std::string& p) { auto it = r.find(p); return it == r.end() ? Recall{} : it->second; };
    r["D:\\V\\TP\\Twin.Peaks.S01E02.mkv"] = {true, 600, 2800, false, 100};
    assert(items(s, recall, 10)[2].episode == "S01E02");
    r["D:\\V\\TP\\Twin.Peaks.S01E02.mkv"] = {true, 0, 2800, true, 100};
    assert(items(s, recall, 10)[2].episode == "S01E03");
    assert(items(s, recall, 10)[2].open == "D:\\V\\Twin.Peaks.S01E03.mkv");  // (another folder: the same show)
    r["D:\\V\\TP\\Twin.Peaks.S01E10.mkv"] = {true, 0, 2800, true, 200};
    assert(items(s, recall, 10)[2].episode == "S01E10");
    // (the last opened decides: an older one opened before does not)
    r["D:\\V\\TP\\Twin.Peaks.S01E01.mkv"] = {true, 900, 2800, false, 50};
    assert(items(s, recall, 10)[2].episode == "S01E10");
    ++n;
  }

  // ── the home's list: "continuar", the folder's newest, never twice, the recents off ──
  {
    Tree t;
    t.dirs["D:\\Filmes"] = {file("Teenage Sex and Death at Camp Miasma.mkv", now), file("Mother Mary.mkv", now - 3 * day),
                            file("Todo Mundo em Panico 6.mkv", now - 7 * day), file("Duna.mkv", now - 30 * day),
                            file("Twin.Peaks.S01E05.mkv", now - day), file("Twin.Peaks.S01E06.mkv", now - day),
                            file("Antigo 1.mkv", now - 90 * day), file("Antigo 2.mkv", now - 91 * day), file("Antigo 3.mkv", now - 92 * day)};
    const Scan s = scan("D:\\Filmes", t.lister());
    // the recents: Twin Peaks left halfway (it is in the folder), a clip elsewhere seen to the end
    std::vector<RecentFile> recents = {{"C:\\Downloads\\clipe.mp4", 0, 30, now, "", 0, -1, true, true},
                                       {"D:\\Filmes\\Twin.Peaks.S01E05.mkv", 1200, 2800, now - day, "", 0, -1, false, true},
                                       {"D:\\Filmes\\Mother Mary.mkv", 3000, 6000, now - 2 * day, "", 0, -1, false, true}};
    auto recall = [&](const std::string& p) {
      Recall rc;
      for (auto& r : recents) if (normalize_path(r.path) == normalize_path(p)) { rc.known = true; rc.pos = r.pos; rc.dur = r.dur; rc.seen = r.seen; rc.last = r.last; }
      return rc;
    };
    bool cont = false;
    std::vector<Shown> v = home_list(recents, true, s, recall, cont);
    assert(cont && v.size() == 4);
    assert(v[0].e.title == "Twin Peaks" && v[0].e.episode == "S01E05" && v[0].arrived == 0);
    // the show is not listed again under it; the next three newest of the folder
    assert(v[1].e.title == "Teenage Sex and Death at Camp Miasma" && !v[1].recalled);
    assert(v[2].e.title == "Mother Mary" && v[2].recalled && v[2].e.pos == 3000);
    assert(v[3].e.title == "Todo Mundo em Panico 6");
    for (auto& x : v) assert(x.e.title != "Twin Peaks" || &x == &v[0]);
    // "continuar" from elsewhere on the PC (Biel, 25/11): the film left halfway outside the folder
    recents.insert(recents.begin(), RecentFile{"C:\\Downloads\\Outro.Filme.mkv", 500, 5000, now, "", 0, -1, false, true});
    v = home_list(recents, true, s, recall, cont);
    assert(cont && v[0].e.path == "C:\\Downloads\\Outro.Filme.mkv" && v.size() == 4);
    assert(v[1].e.title == "Teenage Sex and Death at Camp Miasma" && v[2].e.title == "Twin Peaks");
    // a list of words: the folder's six newest, no "continuar"
    v = home_list(recents, false, s, recall, cont);
    assert(!cont && v.size() == 6 && v[0].e.title == "Teenage Sex and Death at Camp Miasma");
    // "guardar recentes" off: no recents, nothing recalled (no picture, no rule), no "continuar"
    v = home_list({}, true, s, nullptr, cont);
    assert(!cont && v.size() == 3);
    for (auto& x : v) assert(!x.recalled && x.e.pos == 0);
    // nothing to continue (seen to the end): the folder's three
    std::vector<RecentFile> seen = {{"D:\\Filmes\\Duna.mkv", 0, 9000, now, "", 0, -1, true, true}};
    v = home_list(seen, true, s, recall, cont);
    assert(!cont && v.size() == 3);
    // an empty folder: only "continuar" (its title and its line stay on the home)
    Tree e; e.dirs["D:\\Vazia"] = {};
    v = home_list(recents, true, scan("D:\\Vazia", e.lister()), recall, cont);
    assert(cont && v.size() == 1);
    ++n;
  }

  // ── the folder's name ──
  {
    assert(display_name("D:\\Filmes") == "Filmes");
    assert(display_name("D:\\Filmes\\") == "Filmes");
    assert(display_name("D:\\") == "D:");
    assert(display_name("\\\\nas\\midia\\Séries") == "Séries");
    assert(display_name("C:\\Users\\gabcc\\OneDrive\\Vídeos 🎬") == "Vídeos 🎬");
    ++n;
  }
  std::printf("home_folder: %d checks passed\n", n);
  return 0;
}
