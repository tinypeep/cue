// The home with a folder of the person's own (1.4.2, "mostrar uma pasta", previa-home-menu.png 4,
// Biel 25/11):
//  * the ··· (Biel 25/11, previa-menu-pasta.png): what the column shows first, one or the other
//    with a ✓ as the languages: "recentes", the folder ("Filmes", once one is chosen), then
//    "escolher pasta…" (Windows' picker; it took the place of "abrir pasta"); a hairline; idioma,
//    controle remoto; a hairline; "guardar recentes", "limpar recentes". A choice closes the menu;
//    the folder's × (pointer on its line, or its own Tab stop) lets the folder go, the menu open
//  * shown: its name is the list's title (cut short before the ···), its files the entries;
//    "continuar" apart only when the App put the recents' entry first (a file of the folder left
//    halfway is one of its entries, with its rule)
//  * gone: its name quiet and "a pasta não está aqui"; empty: "nenhum vídeo ou música aqui";
//    slow: "lendo a pasta…"; never the recents in its place
//  * "guardar recentes" off with a folder shown: a list again, so "abra um arquivo" and
//    "configurações" go back under the eyes and Settings rises from them (section 28 only for no
//    list at all); "limpar recentes" while the recents have something, even under a folder
//  * the ··· menu over the survey's card: the menu stays open while the list under it changes, and
//    a shorter list moved the card into the bottom-right corner, under the menu (found in Wine, 25/11)
//  * 8 languages, every interface size, windows of every shape, a long name with accents and
//    emoji: the switch clear of its words, the menu whole in the window, the title clear of the ···
#define private public
#include "../src/ui/home.h"
#include "../src/ui/play.h"
#undef private
#include "../src/core/i18n.h"
#include <cassert>
#include <cstdio>

static bool inside(const Rect& in, const Rect& out) { return in.x >= out.x && in.y >= out.y && in.r() <= out.r() && in.b() <= out.b(); }
static bool ov(const Rect& a, const Rect& b) { return a.w > 0 && b.w > 0 && a.x < b.r() && b.x < a.r() && a.y < b.b() && b.y < a.b(); }

static std::vector<HomeRow> folder_rows(bool with_cont) {
  std::vector<HomeRow> v;
  if (with_cont) v.push_back({"Twin Peaks", "", 0.62, "S01E05 · faltam 12 min", false, HomeKind::Episode, "C:\\v\\tp.mkv"});
  v.push_back({"Teenage Sex and Death at Camp Miasma", "", -1, "chegou hoje", false, HomeKind::Video, "D:\\Filmes\\ts.mkv"});
  v.push_back({"Mother Mary", "", 0.3, "há 3 dias", false, HomeKind::Video, "D:\\Filmes\\mm.mkv"});
  v.push_back({"Todo Mundo em Pânico 6", "", -1, "há 1 semana", false, HomeKind::Video, "D:\\Filmes\\tm.mkv"});
  return v;
}

static int index_of(const HomeView& h, int id) {
  for (size_t i = 0; i < h.menu_ids_.size(); ++i) if (h.menu_ids_[i] == id) return (int)i;
  return -1;
}

// any ink of the words' colours inside a rect (the line under the title)
static bool ink(const Canvas& c, const Rect& r) {
  const Rgb bg = P().bg;
  for (int y = std::max(0, r.y); y < std::min(c.h, r.b()); ++y)
    for (int x = std::max(0, r.x); x < std::min(c.w, r.r()); ++x) {
      const uint32_t v = c.px[(size_t)y * c.w + x];
      if (((v >> 16) & 255) != bg.r || ((v >> 8) & 255) != bg.g || (v & 255) != bg.b) return true;
    }
  return false;
}

int main() {
  int n = 0;
  i18n::set_language(i18n::Lang::PtBR);
  using H = HomeView;

  // ── no folder yet: "✓ recentes" and "escolher pasta…" (the picker; the menu goes) ──
  {
    HomeView h; h.set_size(1280, 720, 2); h.set_rows(folder_rows(false)); h.set_size(1280, 720, 2);
    h.open_menu(false);
    assert((h.menu_ids_ == std::vector<int>{H::kMenuSrcRecents, H::kMenuFolder, H::kMenuLang, H::kMenuRemote, H::kMenuKeep, H::kMenuClear}));
    assert(h.menu_label(H::kMenuSrcRecents) == "recentes" && h.menu_label(H::kMenuFolder) == "escolher pasta…");
    // the hairlines: above "idioma" and above "guardar recentes"
    const int l = index_of(h, H::kMenuLang), k = index_of(h, H::kMenuKeep);
    assert(h.r_menu_items_[l].y - h.r_menu_items_[l - 1].b() == 10 * 2 && h.r_menu_items_[k].y - h.r_menu_items_[k - 1].b() == 10 * 2);
    assert(h.r_menu_items_[1].y == h.r_menu_items_[0].b());
    assert(h.r_forget_.w == 0);  // (no folder: no ×)
    // "recentes" is already what shows: the menu closes, nothing to do
    HomeAction a = h.mouse_down(h.r_menu_items_[0].x + 30, h.r_menu_items_[0].cy(), 1.0);
    assert(a.a == HomeAct::None && !h.menu_);
    h.open_menu(false);
    const Rect it = h.r_menu_items_[1];
    a = h.mouse_down(it.x + 30, it.cy(), 1.0);
    assert(a.a == HomeAct::ShowFolder && a.index == -1 && !h.menu_);
    // the keyboard: Tab to the ···, Enter, Tab to "escolher pasta…", Enter
    h.key("tab", false, 1.0);
    for (int i = 0; i < 30 && h.focus_ != H::kDots; ++i) h.key("tab", false, 1.0);
    h.key("enter", false, 1.0);
    assert(h.menu_ && h.focus_ == H::kMenuSrcRecents);
    h.key("tab", false, 1.0);
    assert(h.focus_ == H::kMenuFolder);
    a = h.key("enter", false, 1.0);
    assert(a.a == HomeAct::ShowFolder && a.index == -1 && !h.menu_);
    ++n;
  }

  // ── a folder chosen: "recentes" or "Filmes", one or the other, its × lets it go ──
  {
    HomeView h; h.folder_name = "Filmes"; h.folder_on = true; h.has_recents = true;
    h.set_size(1280, 720, 2); h.set_rows(folder_rows(false)); h.set_size(1280, 720, 2);
    assert(h.rows.size() == 3 && !h.cont_ && h.recent_title_);
    h.open_menu(false);
    assert((h.menu_ids_ == std::vector<int>{H::kMenuSrcRecents, H::kMenuSrcFolder, H::kMenuFolder, H::kMenuLang, H::kMenuRemote, H::kMenuKeep, H::kMenuClear}));
    assert(h.menu_label(H::kMenuSrcFolder) == "Filmes");
    const Rect it = h.r_menu_items_[1];
    // the × at the line's end, clear of the name
    assert(h.r_forget_.w > 0 && inside(h.r_forget_, it) && h.r_forget_.r() == it.r());
    assert(it.x + 23 * 2 + text_w("Filmes", 2) < h.r_forget_.x);
    // "Filmes" is already what shows: the menu closes; "recentes": the recents (the menu closes)
    HomeAction a = h.mouse_down(it.x + 30, it.cy(), 1.0);
    assert(a.a == HomeAct::None && !h.menu_);
    h.open_menu(false);
    a = h.mouse_down(h.r_menu_items_[0].x + 30, h.r_menu_items_[0].cy(), 1.0);
    assert(a.a == HomeAct::ShowFolder && a.index == 0 && !h.menu_);
    // the App answers: the recents back, the folder still chosen; "Filmes" shows it again
    h.folder_on = false; h.set_rows(folder_rows(true)); h.set_size(1280, 720, 2);
    assert(h.cont_);
    h.open_menu(false);
    a = h.mouse_down(h.r_menu_items_[1].x + 30, h.r_menu_items_[1].cy(), 1.0);
    assert(a.a == HomeAct::ShowFolder && a.index == 1 && !h.menu_);
    // the ×: the folder goes, the menu stays open (its line gone once the App answers)
    h.open_menu(false);
    a = h.mouse_down(h.r_forget_.cx(), h.r_forget_.cy(), 1.0);
    assert(a.a == HomeAct::ForgetFolder && h.menu_);
    h.swap_animated(1.0, nullptr, true);
    h.folder_name.clear(); h.folder_on = false; h.set_size(1280, 720, 2);
    assert(h.menu_ && index_of(h, H::kMenuSrcFolder) < 0 && h.r_forget_.w == 0);
    // the keyboard: the × is a stop right after the folder's line; Enter lets the folder go
    HomeView q; q.folder_name = "Filmes"; q.folder_on = false; q.has_recents = false;
    q.set_size(1280, 720, 2); q.set_rows({}); q.set_size(1280, 720, 2);
    q.kb_ = true; q.focus_ = H::kDots; q.key("enter", false, 1.0);
    assert(q.menu_ && q.focus_ == H::kMenuSrcRecents);
    q.key("tab", false, 1.0); assert(q.focus_ == H::kMenuSrcFolder);
    q.key("tab", false, 1.0); assert(q.focus_ == H::kMenuForget);
    a = q.key("enter", false, 1.0);
    assert(a.a == HomeAct::ForgetFolder && q.menu_);
    // no recents to clear: no "limpar recentes" under a folder
    HomeView r; r.folder_name = "Filmes"; r.folder_on = true; r.has_recents = false;
    r.set_size(1280, 720, 2); r.set_rows(folder_rows(false)); r.set_size(1280, 720, 2); r.open_menu(false);
    assert(index_of(r, H::kMenuClear) < 0);
    Canvas c1;
    r.render(c1, 5.0);
    ++n;
  }

  // ── "continuar" only for the recents' entry the App put first ──
  {
    HomeView h; h.folder_name = "Filmes"; h.folder_on = true;
    std::vector<HomeRow> r = folder_rows(false);
    r[0].progress = 0.4;  // (a file of the folder left halfway: still one of its entries)
    h.set_size(1280, 720, 2); h.set_rows(r); h.set_size(1280, 720, 2);
    assert(!h.cont_ && h.rows.size() == 3);
    h.folder_cont = true; h.set_rows(folder_rows(true));
    assert(h.cont_ && h.rows.size() == 4 && h.recent_title_);
    assert(h.r_cont_label_.y < h.r_title_.y && h.r_rows_[1].y > h.r_title_.y);
    // the list of words: no "continuar" (the App gives only the folder's files then)
    h.covers = false; h.folder_cont = false; h.set_rows(folder_rows(false)); h.set_size(1280, 720, 2);
    assert(!h.cont_);
    ++n;
  }

  // ── gone, empty, slow: the name stays, a quiet line says why; never the recents ──
  for (auto st : {H::Folder::Missing, H::Folder::Empty, H::Folder::Reading}) for (bool cont : {false, true}) {
    HomeView h; h.folder_name = "Filmes"; h.folder_on = true; h.folder_state = st; h.folder_cont = cont;
    std::vector<HomeRow> r;
    if (cont) r.push_back(folder_rows(true)[0]);
    h.set_size(1280, 720, 2); h.set_rows(r); h.set_size(1280, 720, 2);
    assert(h.recent_title_ && (int)h.rows.size() == (cont ? 1 : 0));
    Canvas c; h.render(c, 5.0);
    const Rect line{h.r_title_.x, h.r_title_.y + 21 * 2, 200 * 2, 12 * 2};
    assert(ink(c, line));
    // its title and its line inside the window, clear of the eyes
    assert(inside(line, Rect{0, 0, 1280, 720}) && !ov(line, h.face.bounds()));
    ++n;
  }
  // a folder that answered with entries: no line
  {
    HomeView h; h.folder_name = "Filmes"; h.folder_on = true; h.folder_state = H::Folder::List;
    h.set_size(1280, 720, 2); h.set_rows({}); h.set_size(1280, 720, 2);
    Canvas c; h.render(c, 5.0);
    assert(!ink(c, Rect{h.r_title_.x, h.r_title_.y + 21 * 2, 200 * 2, 12 * 2}));  // (List: still waiting, nothing to say yet)
    ++n;
  }

  // ── "guardar recentes" off with a folder: a list, the two lines under the eyes ──
  {
    HomeView off; off.show_recents = false; off.set_size(1280, 720, 2); off.set_rows({}); off.set_size(1280, 720, 2);
    assert(off.settings_beside() && !off.has_list());
    HomeView h; h.show_recents = false; h.folder_name = "Filmes"; h.folder_on = true;
    h.set_size(1280, 720, 2); h.set_rows(folder_rows(false)); h.set_size(1280, 720, 2);
    assert(h.has_list() && !h.settings_beside() && h.rows.size() == 3);
    assert(h.r_open_.r() < h.r_title_.x && h.r_settings_.r() < h.r_title_.x);  // (the eyes' column)
    assert(h.r_open_.y > h.face.bounds().y);
    h.open_menu(false);
    assert(index_of(h, H::kMenuClear) < 0 && index_of(h, H::kMenuKeep) >= 0);
    // the folder turned off: back to section 27's look (the lines beside "recentes", quiet)
    h.folder_on = false; h.set_rows({}); h.set_size(1280, 720, 2);
    assert(h.settings_beside() && h.r_open_.x >= h.r_title_.x - 5 * 2);
    // the eyes-only key changes with the folder (a frame is drawn whole)
    const uint64_t k0 = h.eyes_only_key(30.0);
    h.folder_on = true; h.set_size(1280, 720, 2);
    assert(h.eyes_only_key(30.0) != k0);
    ++n;
  }

  // ── the menu over the survey's card ──
  {
    int overlapped = 0;
    for (double sc : {1.0, 1.5, 2.0}) for (int Hh0 = 380; Hh0 <= 700; Hh0 += 20) for (int W0 : {700, 715, 800, 900, 1100}) {
      const int W = (int)(W0 * sc), Hh = (int)(Hh0 * sc);
      auto frame = [&](bool survey) {
        HomeView h; h.folder_name = "Filmes"; h.folder_on = false; h.has_recents = true; h.survey = survey;
        h.set_size(W, Hh, sc); h.set_rows({folder_rows(true)[0], folder_rows(false)[1]}); h.set_size(W, Hh, sc);
        double t = 1;
        h.open_menu(false);
        for (int i = 0; i < 120; ++i) { t += 1 / 60.0; h.tick(t, 1 / 60.0); }
        Canvas c; h.render(c, t);
        return std::make_pair(c, h);
      };
      auto [with, hw] = frame(true);
      const Rect m = hw.r_menu_.grow(-4 * (int)sc);
      if (!hw.survey_shown() || !ov(hw.r_survey_.grow(-4 * (int)sc), m)) continue;  // (the case: the card under the menu)
      auto [without, ho] = frame(false);
      for (int y = m.y; y < m.b(); ++y)
        for (int x = m.x; x < m.r(); ++x) assert(with.px[(size_t)y * with.w + x] == without.px[(size_t)y * without.w + x]);
      ++overlapped;
    }
    assert(overlapped > 0);
    ++n;
  }

  // ── 8 languages, every size, every window, a long name ──
  struct Win { int w, h; };
  const Win wins[] = {{1280, 720}, {1920, 1080}, {3840, 2160}, {800, 450}, {720, 720}, {640, 640}, {560, 760}, {480, 270}, {900, 300}, {1366, 400}};
  const std::string names[] = {"Filmes", "Séries e Filmes Baixados em 2024 🎬 com um nome bem comprido", "D:"};
  int checked = 0;
  for (int lang = 0; lang < i18n::kLangCount; ++lang) {
    i18n::set_language((i18n::Lang)lang);
    for (double s : {1.0, 1.25, 1.5, 1.75, 2.0, 2.5, 3.5}) for (const Win& wn : wins) for (const std::string& nm : names)
      for (bool on : {true, false}) for (bool keep : {true, false}) for (bool cont : {false, true}) {
      if (cont && (!keep || !on)) continue;
      const int W = (int)(wn.w * s / 2), Hh = (int)(wn.h * s / 2);
      if (W / s < 300 || Hh / s < 160) continue;  // (smaller than Cue's smallest window)
      HomeView h; h.show_recents = keep; h.folder_name = nm; h.folder_on = on; h.folder_cont = cont; h.has_recents = keep;
      h.set_size(W, Hh, s); h.set_rows(on ? folder_rows(cont) : std::vector<HomeRow>{}); h.set_size(W, Hh, s);
      h.open_menu(false);
      const Rect win{0, 0, W, Hh};
      assert(inside(h.r_menu_, win));
      for (size_t i = 0; i < h.r_menu_items_.size(); ++i) assert(inside(h.r_menu_items_[i], h.r_menu_));
      // ("recentes" a choice only while shown on the home, 25/11)
      const int f0 = keep ? 1 : 0;
      assert(index_of(h, H::kMenuSrcRecents) == (keep ? 0 : -1) && index_of(h, H::kMenuSrcFolder) == f0 && index_of(h, H::kMenuFolder) == f0 + 1);
      // the folder's name clear of its ×, the × inside its line
      const Rect ir = h.r_menu_items_[f0];
      assert(ir.x + 23 * s + text_w(h.menu_label(H::kMenuSrcFolder), s) <= h.r_forget_.x);
      assert(inside(h.r_forget_, ir));
      const Rect kr = h.r_menu_items_[index_of(h, H::kMenuKeep)];
      assert(kr.x + 23 * s + text_w(tr(str::home_show_recents), s) <= kr.r() - (kSwitchW + 4) * (int)s);
      // the menu stays a menu: a long name ends in "…" (never wider than about 280 px of art)
      assert(h.r_menu_.w <= 300 * s);
      if (on) {
        // the title, cut before the ···
        const std::string t = fit_end(nm, h.r_dots_.x - h.r_title_.x - 6 * (int)s, s);
        assert(h.r_title_.x + text_w(t, s) <= h.r_dots_.x);
        assert(inside(h.r_title_, win));
        // the two lines under the eyes, clear of them and of the list
        assert(!ov(h.r_open_, h.face.bounds()) && !ov(h.r_open_, h.r_title_));
        for (const Rect& r : h.r_rows_) assert(!ov(r, h.r_open_) && !ov(r, h.r_settings_));
      }
      Canvas c; h.render(c, 2.0);
      ++checked;
    }
  }
  i18n::set_language(i18n::Lang::PtBR);
  std::printf("home_folder_view: %d checks passed, %d screens\n", n, checked);
  return 0;
}
