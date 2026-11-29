// The home's ··· "mostrar na tela inicial" and "apagar histórico" (1.4.2; Biel, 25/11):
//  * the menu: recentes, escolher pasta…, a hairline, idioma ›, controle remoto, a hairline,
//    "mostrar na tela inicial" with the settings' switch where the language's chevron sits, and
//    "apagar histórico" while there is anything to erase (shown on the home or not)
//  * a click, Enter or space turns the switch without closing the menu; the column rises or drops
//    (the list going or coming) and the menu goes with it, hanging from the ··· all the while
//    (Biel, 25/11 22:12: it used to keep the switch under the pointer and was left behind, away
//    from its ···), and "recentes" closes up in the menu (0.16 s; at once with "reduzir movimento")
//  * "apagar histórico" erases at once, no box: the menu stays and the same line says "histórico
//    apagado" with "desfazer" at its end (the whole line is its button) until the menu closes
//  * off: no list; "recentes" stays, quiet, and "abra um arquivo" and "configurações" go under it,
//    level with the eyes; its ··· with the pointer near, as before
//  * in all 8 languages, at every interface size, in short, square and narrow windows: the switch
//    and "desfazer" clear of their words, the menu whole in the window
#define private public
#include "../src/ui/home.h"
#undef private
#include "../src/core/i18n.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>

static bool inside(const Rect& in, const Rect& out) { return in.x >= out.x && in.y >= out.y && in.r() <= out.r() && in.b() <= out.b(); }
static bool ov(const Rect& a, const Rect& b) { return a.w > 0 && b.w > 0 && a.x < b.r() && b.x < a.r() && a.y < b.b() && b.y < a.b(); }

static std::vector<HomeRow> some_rows() {
  return {{"Twin Peaks", "", 0.62, "S01E05 · ontem", false, HomeKind::Episode, "C:\\v\\tp.mkv"},
          {"RuPaul's Drag Race", "", 0.4, "S18E15", false, HomeKind::Episode, "C:\\v\\rp.mkv"},
          {"Mother Mary", "", -1, "há 3 dias", false, HomeKind::Video, "C:\\v\\mm.mkv"},
          {"Todo Mundo em Pânico", "", -1, "há 1 semana", false, HomeKind::Video, "C:\\v\\tm.mkv"}};
}

static int index_of(const HomeView& h, int id) {
  for (size_t i = 0; i < h.menu_ids_.size(); ++i) if (h.menu_ids_[i] == id) return (int)i;
  return -1;
}
static Rect item(const HomeView& h, int id) { const int i = index_of(h, id); assert(i >= 0); return h.r_menu_items_[i]; }
static void run(HomeView& h, double& t, double secs) { for (double d = 0; d < secs; d += 1 / 60.0) { t += 1 / 60.0; h.tick(t, 1 / 60.0); } }
// the menu hangs from the ··· (its right edge under the ···'s, its top as far under it as when it
// opened): wherever the column has gone
struct Hang { int dy, dr; };
static Hang hang_of(const HomeView& h) { return {h.r_menu_.y - h.dots_rect().y, h.r_menu_.r() - h.dots_rect().r()}; }
// (to the pixel; at 125% and 175% the menu's top is placed in the art's pixels, as when it opens,
// so it may round to the next device pixel)
static bool hangs(const HomeView& h, Hang g) { const Hang n = hang_of(h); return std::abs(n.dy - g.dy) <= 1 && std::abs(n.dr - g.dr) <= 1; }

// what the App does with the switch's action (App::set_show_recents): the old list fades, the
// menu stays; the history is still there (has_recents); a folder chosen takes the column when off
static void app_answers(HomeView& h, const HomeAction& a, std::vector<HomeRow>& list, bool folder_on = false) {
  assert(a.a == HomeAct::ShowRecents);
  h.swap_animated(3.0, nullptr, true);
  assert(h.menu_);
  h.show_recents = a.index == 1;
  h.has_recents = true;
  h.folder_on = !h.folder_name.empty() && (folder_on || !h.show_recents);
  h.set_rows(h.show_recents || h.folder_on ? list : std::vector<HomeRow>{});
  h.set_size(h.w, h.h, h.s);
}
// App::erase_history and App::undo_erase
static void app_erases(HomeView& h, const HomeAction& a, std::vector<HomeRow>& list) {
  if (a.a == HomeAct::ClearRecents) { h.clear_animated(3.0, nullptr, true); h.has_recents = false; h.set_rows({}); }
  else { assert(a.a == HomeAct::UndoErase); h.swap_animated(3.0, nullptr, true); h.has_recents = true; h.set_rows(list); }
  assert(h.menu_);
  h.set_size(h.w, h.h, h.s);
}

// "apagar histórico" fits its line
static bool cr_words_fit(const HomeView& h, double s) {
  const int i = index_of(h, HomeView::kMenuClear);
  if (i < 0) return true;
  const Rect cr = h.r_menu_items_[i];
  return cr.x + 23 * s + text_w(tr(str::home_erase_history), s) <= cr.r() - 4 * s;
}

int main() {
  int n = 0;
  std::vector<HomeRow> list = some_rows();
  using H = HomeView;
  i18n::set_language(i18n::Lang::PtBR);

  // ── the menu, its order and its hairline ──
  {
    HomeView h; h.has_recents = true; h.set_size(1280, 720, 2); h.set_rows(list); h.set_size(1280, 720, 2);
    h.open_menu(false);
    assert((h.menu_ids_ == std::vector<int>{H::kMenuSrcRecents, H::kMenuFolder, H::kMenuLang, H::kMenuRemote, H::kMenuKeep, H::kMenuClear}));
    const int k = index_of(h, H::kMenuKeep);
    assert(h.r_menu_items_[k].y - h.r_menu_items_[k - 1].b() == 10 * 2);  // (kMenuRule, 10 px of art)
    assert(h.r_menu_items_[k + 1].y == h.r_menu_items_[k].b());
    assert(h.menu_label(H::kMenuKeep) == "mostrar na tela inicial" && h.menu_label(H::kMenuClear) == "apagar histórico");
    HomeView q; q.remote_available = false; q.set_size(1280, 720, 2); q.set_rows(list); q.set_size(1280, 720, 2); q.open_menu(false);
    assert((q.menu_ids_ == std::vector<int>{H::kMenuSrcRecents, H::kMenuFolder, H::kMenuLang, H::kMenuKeep, H::kMenuClear}));
    // nothing kept at all: nothing to erase
    HomeView e; e.set_size(1280, 720, 2); e.set_rows({}); e.set_size(1280, 720, 2); e.open_menu(false);
    assert(index_of(e, H::kMenuClear) < 0);
    // the list hidden, the history still there: "apagar histórico" stays
    HomeView hid; hid.show_recents = false; hid.has_recents = true; hid.set_size(1280, 720, 2); hid.set_rows({}); hid.set_size(1280, 720, 2); hid.open_menu(false);
    assert(index_of(hid, H::kMenuClear) >= 0 && index_of(hid, H::kMenuSrcRecents) < 0);
    ++n;
  }

  // ── turning it off with the mouse: the menu stays open and rises with its column, "recentes" closes up ──
  for (double s : {1.0, 1.25, 1.5, 1.75, 2.0, 3.5}) {
    const int W = (int)(1280 * s / 2), Hh = (int)(720 * s / 2);
    HomeView h; h.has_recents = true; h.set_size(W, Hh, s); h.set_rows(list); h.set_size(W, Hh, s);
    double t = 1;
    h.open_menu(false);
    const Rect open_on = h.r_open_, title_on = h.r_title_, menu_on = h.r_menu_, dots_on = h.dots_rect();
    const Hang hang = hang_of(h);
    const Rect sw = item(h, H::kMenuKeep);
    HomeAction a = h.mouse_down(sw.x + sw.w - 6 * (int)s, sw.cy(), t);
    assert(a.a == HomeAct::ShowRecents && a.index == 0 && h.menu_);
    app_answers(h, a, list);
    // at once: the list gone, the column risen, and the menu with it, under its ···
    assert(h.dots_rect().y < dots_on.y && hangs(h, hang) && h.r_menu_.y < menu_on.y);
    assert(h.menu_ && h.rows.empty() && !h.cont_ && h.recent_title_);
    assert(index_of(h, H::kMenuClear) >= 0);  // (the history is still kept: it can be erased)
    // "recentes" closes up in 0.16 s; the menu hangs from the ··· meanwhile
    bool between = false;
    for (int f = 0; f < 15; ++f) {
      run(h, t, 1 / 60.0);
      assert(hangs(h, hang));
      if (index_of(h, H::kMenuSrcRecents) >= 0) { const Rect r = item(h, H::kMenuSrcRecents); between |= r.h > 0 && r.h < sw.h; Canvas c; h.render(c, t); }
    }
    assert(between && index_of(h, H::kMenuSrcRecents) < 0);
    assert(hangs(h, hang) && inside(h.r_menu_, Rect{0, 0, W, Hh}));
    // "abra um arquivo" and "configurações" left the eyes for the list's column, under "recentes"
    assert(h.r_open_.x != open_on.x && h.r_open_.x < h.r_title_.x && h.r_title_.x - h.r_open_.x <= 5 * s + 1);
    assert(h.r_title_.b() <= h.r_open_.y && h.r_open_.b() <= h.r_settings_.y);
    assert(h.r_title_.x == title_on.x);
    assert(std::abs((h.r_open_.y + h.r_settings_.b()) / 2 - (int)h.face.cy) <= 12 * s);
    assert(h.r_list_.contains(h.r_title_.x + 4, h.r_title_.y + 4) && h.hit(h.r_dots_.cx(), h.r_dots_.cy()) == H::kDots);
    assert(h.hit(h.r_open_.cx(), h.r_open_.cy()) == H::kOpen && h.hit(h.r_settings_.cx(), h.r_settings_.cy()) == H::kSettings);
    Canvas c; h.render(c, t);
    // turned on again where the switch is now: "recentes" opens again, the list back, the column
    // and its menu back where they were
    const Rect sw_off = item(h, H::kMenuKeep);
    a = h.mouse_down(sw_off.cx(), sw_off.cy(), t);
    assert(a.a == HomeAct::ShowRecents && a.index == 1 && h.menu_);
    app_answers(h, a, list);
    assert(hangs(h, hang) && h.dots_rect().y == dots_on.y);
    run(h, t, 0.3);
    assert(index_of(h, H::kMenuSrcRecents) == 0 && item(h, H::kMenuSrcRecents).h == sw.h && item(h, H::kMenuKeep).y == sw.y);
    assert(h.r_menu_.y == menu_on.y && h.r_menu_.h == menu_on.h);
    assert(!h.rows.empty() && h.r_open_.x == open_on.x && h.r_title_.y == title_on.y);
    // closed and opened again: it hangs from the ··· as always
    a = h.mouse_down(sw.cx(), sw.cy(), t);
    app_answers(h, a, list);
    run(h, t, 0.3);
    h.mouse_down(5, h.h - 5, t);  // (a click outside closes it)
    assert(!h.menu_);
    run(h, t, 0.3);
    h.open_menu(false);
    assert(!h.pin_ && index_of(h, H::kMenuSrcRecents) < 0);
    h.mouse_down(5, h.h - 5, t);
    h.show_recents = true; h.set_rows(list); h.set_size(W, Hh, s);
    run(h, t, 0.3);
    h.open_menu(false);
    assert(h.r_menu_.x == menu_on.x && h.r_menu_.y == menu_on.y && h.r_menu_.w == menu_on.w && h.r_menu_.h == menu_on.h);
    ++n;
  }

  // ── with "reduzir movimento": "recentes" leaves the menu at once ──
  {
    reduce_motion() = true;
    HomeView h; h.has_recents = true; h.set_size(1280, 720, 2); h.set_rows(list); h.set_size(1280, 720, 2);
    double t = 1;
    h.open_menu(false);
    const Hang hang = hang_of(h);
    const Rect sw = item(h, H::kMenuKeep);
    HomeAction a = h.mouse_down(sw.cx(), sw.cy(), t);
    app_answers(h, a, list);
    run(h, t, 1 / 60.0);
    assert(index_of(h, H::kMenuSrcRecents) < 0 && hangs(h, hang));
    reduce_motion() = false;
    ++n;
  }

  // ── a folder chosen: turned off, the folder takes the column (✓ on it) ──
  {
    HomeView h; h.has_recents = true; h.folder_name = "Filmes"; h.set_size(1280, 720, 2); h.set_rows(list); h.set_size(1280, 720, 2);
    double t = 1;
    h.open_menu(false);
    assert(index_of(h, H::kMenuSrcRecents) == 0 && index_of(h, H::kMenuSrcFolder) == 1);
    const Hang hang = hang_of(h);
    const Rect sw = item(h, H::kMenuKeep);
    app_answers(h, h.mouse_down(sw.cx(), sw.cy(), t), list);
    run(h, t, 0.3);
    assert(h.folder_on && index_of(h, H::kMenuSrcFolder) == 0 && index_of(h, H::kMenuSrcRecents) < 0 && h.has_list());
    assert(hangs(h, hang));
    Canvas c; h.render(c, t);
    ++n;
  }

  // ── "apagar histórico": at once, no box; "desfazer" in the same line until the menu closes ──
  for (double s : {1.0, 1.5, 2.0, 3.5}) {
    const int W = (int)(1280 * s / 2), Hh = (int)(720 * s / 2);
    HomeView h; h.has_recents = true; h.set_size(W, Hh, s); h.set_rows(list); h.set_size(W, Hh, s);
    double t = 1;
    h.open_menu(false);
    const Rect cl = item(h, H::kMenuClear), sw = item(h, H::kMenuKeep);
    HomeAction a = h.mouse_down(cl.x + 30 * (int)s, cl.cy(), t);
    assert(a.a == HomeAct::ClearRecents && h.menu_ && h.erased());
    app_erases(h, a, list);
    assert(h.menu_ && h.rows.empty() && h.erased());
    // the same line, where it was: "histórico apagado", "desfazer" at its end
    const Rect cl2 = item(h, H::kMenuClear);
    assert(cl2.y == cl.y && item(h, H::kMenuKeep).y == sw.y);
    assert(h.menu_label(H::kMenuClear) == "histórico apagado");
    assert(inside(h.r_undo_, cl2) && h.r_undo_.x >= cl2.x + 23 * s + text_w("histórico apagado", s) + 4 * s);
    assert(inside(h.r_menu_, Rect{0, 0, W, Hh}));
    run(h, t, 0.6);
    Canvas c; h.render(c, t);
    // "desfazer" (anywhere on the line): everything back
    a = h.mouse_down(h.r_undo_.cx(), h.r_undo_.cy(), t);
    assert(a.a == HomeAct::UndoErase && h.menu_ && !h.erased());
    app_erases(h, a, list);
    assert(!h.rows.empty() && h.menu_label(H::kMenuClear) == "apagar histórico" && item(h, H::kMenuClear).y == cl.y);
    run(h, t, 0.6);
    // erased again, the menu closed: for good; opened again, nothing to erase
    a = h.mouse_down(cl.cx(), cl.cy(), t);
    app_erases(h, a, list);
    h.mouse_down(5, h.h - 5, t);
    assert(!h.menu_open());
    run(h, t, 0.6);
    h.open_menu(false);
    assert(!h.erased() && index_of(h, H::kMenuClear) < 0);
    ++n;
  }

  // ── the keyboard: Tab reaches the switch and the line, Enter and space use them, the menu stays ──
  {
    HomeView h; h.has_recents = true; h.set_size(1280, 720, 2); h.set_rows(list); h.set_size(1280, 720, 2);
    double t = 1;
    h.key("tab", false, t);
    for (int i = 0; i < 30 && h.focus_ != H::kDots; ++i) h.key("tab", false, t);
    assert(h.focus_ == H::kDots);
    h.key("enter", false, t);
    assert(h.menu_);
    for (int i = 0; i < 10 && h.focus_ != H::kMenuKeep; ++i) h.key("tab", false, t);
    assert(h.focus_ == H::kMenuKeep);
    HomeAction a = h.key("enter", false, t);
    assert(a.a == HomeAct::ShowRecents && a.index == 0 && h.menu_);
    app_answers(h, a, list);
    assert(h.focus_ == H::kMenuKeep && h.menu_);
    a = h.key("space", false, t);
    assert(a.a == HomeAct::ShowRecents && a.index == 1 && h.menu_);
    app_answers(h, a, list);
    run(h, t, 0.3);
    h.key("tab", false, t);
    assert(h.focus_ == H::kMenuClear);
    a = h.key("enter", false, t);
    assert(a.a == HomeAct::ClearRecents && h.focus_ == H::kMenuClear && h.menu_ && h.erased());
    app_erases(h, a, list);
    a = h.key("space", false, t);
    assert(a.a == HomeAct::UndoErase && h.focus_ == H::kMenuClear && h.menu_ && !h.erased());
    app_erases(h, a, list);
    // (1.4.2, found in Wine) erased, then into "idioma ›" and back with Esc: the same menu, so
    // "histórico apagado · desfazer" is still offered (it went, with no way back)
    a = h.key("enter", false, t);
    assert(a.a == HomeAct::ClearRecents && h.erased());
    app_erases(h, a, list);
    h.focus_ = H::kMenuLang;
    h.key("enter", false, t);
    assert(h.menu_ && h.menu_lang_);
    h.key("esc", false, t);
    assert(h.menu_ && !h.menu_lang_ && h.focus_ == H::kMenuLang && h.erased() && index_of(h, H::kMenuClear) >= 0);
    h.focus_ = H::kMenuClear;
    a = h.key("enter", false, t);
    assert(a.a == HomeAct::UndoErase && !h.erased());
    app_erases(h, a, list);
    h.key("esc", false, t);
    assert(!h.menu_);
    // closed and opened again: a fresh menu, nothing erased
    h.focus_ = H::kDots; h.key("enter", false, t);
    assert(h.menu_ && !h.erased());
    h.key("esc", false, t);
    // with the list off, Tab goes from "abra um arquivo" to "configurações" to the ···
    h.show_recents = false; h.set_rows({}); h.set_size(1280, 720, 2);
    h.focus_ = -1;
    h.key("tab", false, t); assert(h.focus_ == H::kOpen);
    h.key("tab", false, t); assert(h.focus_ == H::kSettings);
    h.key("tab", false, t); assert(h.focus_ == H::kDots);
    ++n;
  }

  // ── 8 languages, every interface size, windows of every shape ──
  struct Win { int w, h; };
  const Win wins[] = {{1280, 720}, {1920, 1080}, {3840, 2160}, {800, 450}, {720, 720}, {640, 640}, {560, 760}, {480, 270}, {900, 300}, {1366, 400}};
  int checked = 0;
  for (int lang = 0; lang < i18n::kLangCount; ++lang) {
    i18n::set_language((i18n::Lang)lang);
    for (double s : {1.0, 1.25, 1.5, 1.75, 2.0, 2.5, 3.5}) for (const Win& wn : wins) for (bool on : {true, false}) for (bool erased : {false, true}) {
      const int W = (int)(wn.w * s / 2 * 2 / 2), H = (int)(wn.h * s / 2 * 2 / 2);
      if (W / s < 300 || H / s < 160) continue;  // (smaller than Cue's smallest window)
      HomeView h; h.show_recents = on; h.has_recents = true; h.set_size(W, H, s); h.set_rows(on ? list : std::vector<HomeRow>{}); h.set_size(W, H, s);
      h.open_menu(false);
      if (erased) { h.erased_ = true; h.layout_menu(); }
      const Rect win{0, 0, W, H};
      assert(inside(h.r_menu_, win));
      const int k = index_of(h, HomeView::kMenuKeep);
      assert(k >= 0);
      const Rect ir = h.r_menu_items_[k];
      assert(ir.h >= 14 * s);
      // the switch clear of its words
      const int sw_x = ir.r() - (kSwitchW + 4) * (int)s;
      assert(ir.x + 23 * s + text_w(tr(str::home_show_recents), s) <= sw_x);
      for (size_t i = 0; i < h.r_menu_items_.size(); ++i) assert(inside(h.r_menu_items_[i], h.r_menu_));
      if (erased) {
        // "desfazer" inside its line, clear of "histórico apagado"
        const Rect cr = h.r_menu_items_[index_of(h, HomeView::kMenuClear)];
        assert(inside(h.r_undo_, cr) && cr.x + 23 * s + text_w(tr(str::home_history_erased), s) + 2 * s <= h.r_undo_.x);
        assert(h.r_undo_.x + (4 + 7 + 4) * s + text_w(tr(str::toast_undo), s) <= h.r_undo_.r());
      } else assert(cr_words_fit(h, s));
      if (!on) {
        // the two lines in the window, clear of the eyes, of the window's buttons and of each other
        assert(inside(h.r_open_, win) && inside(h.r_settings_, win));
        assert(!ov(h.r_open_, h.face.bounds()) && !ov(h.r_settings_, h.face.bounds()));
        assert(!ov(h.r_open_, h.r_settings_) && !ov(h.r_title_, h.r_open_));
        assert(h.r_open_.r() <= W && h.r_settings_.r() <= W);
      }
      Canvas c; h.render(c, 2.0);
      ++checked;
    }
  }
  i18n::set_language(i18n::Lang::PtBR);
  ++n;

  // ── with the rest of the home: the update line, what's new, high contrast ──
  for (bool hc : {false, true}) {
    set_high_contrast(hc);
    HomeView h; h.show_recents = false; h.update_version = "1.4.3"; h.news = true; h.set_size(1280, 720, 2); h.set_rows({}); h.set_size(1280, 720, 2);
    h.layout_update();
    assert(!ov(h.r_open_, h.r_update_) && !ov(h.r_settings_, h.r_update_) && !ov(h.r_settings_, h.r_news_));
    Canvas c; h.render(c, 2.0);
    // the eyes alone moving: the key says so; the switch changes the key
    const uint64_t k0 = h.eyes_only_key(30.0);
    h.show_recents = true; h.set_size(1280, 720, 2);
    assert(k0 != 0 && h.eyes_only_key(30.0) != k0);
  }
  set_high_contrast(false);
  ++n;

  std::printf("home_show_recents_test: %d checks ok (%d layouts)\n", n, checked);
  return 0;
}
