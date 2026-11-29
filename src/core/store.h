// SettingsStore: the one place where everything the person decided is kept.
// Local only (a JSON file in AppData), no account, no cloud. Three parts:
//   prefs    global preferences (subtitle look, language, interface size, ambient light...)
//   session  how the app was left (window, dock, eggs seen)
//   media    per file: position, duration, last opened, tracks, delay, its own style
// Versioned schema, defaults for anything missing, migration from older files, a backup
// copy, and a corrupt file never takes the app down (it is set aside and defaults are used).
#pragma once
#include <map>
#include <filesystem>
#include <string>
#include <vector>

#include "model.h"

struct SettingsStore {
  static constexpr int kSchema = 7;  // 7: 1.4.1 (the default subtitle style 44 / letter spacing 0 became 36 / +1; 6 was a test build's 52)

  // ── prefs (global) ─────────────────────────────────────────────
  SubStyle default_style;
  double volume = 100;
  bool muted = false;
  int ui_scale = 2;           // -1 small, 2 medium (default), 0 large, 1 larger
  bool controls_free = false;  // optional controls without a card
  int music_look = 0;          // music: 0 cover and spectrum, 1 spectrum only, 2 cover only
  bool music_mono = false;     // music in black and white (its spectrum and light); colour by default
  bool cover_tilt = true;      // the music's cover leans under the pointer
  int mini_sub_size = 0;  // the film mini player's subtitles: 0 as the full player's, 1 larger, 2 largest
  bool home_covers = true;  // the home's recent files with their pictures ("continuar" apart); off: a list of words
  bool settings_examples = true;  // Settings shows each setting at work (a picture and a line); off: the settings alone
  bool mini_pinned = false;    // the mini player stays above other windows (the pin, chosen in it)
  bool chapters = true;  // a film's chapters: the timeline's breaks, their list and Page Up / Page Down (a choice; on by default)
  bool sub_sync_auto = true;   // (1.4.2) the subtitle's sync: automatic (the default) or by hand
  // (1.4.2) the automatic's safety catch (sub_sync_cache.h): films in a row whose analysis broke
  // and the last of them (a short print of its path, not the path), both kept; and whether the
  // automatic rests, for this run of Cue only (never read from nor written to state.json: the
  // next Cue that opens has the automatic back; the "sub_sync_paused" of the 1.4.2 test builds,
  // a version, is not read)
  int sub_sync_streak = 0;
  std::string sub_sync_last_fail;
  bool sub_sync_resting = false;
  bool smooth_motion = false;  // films: frames blend at their changes where the screen's rate does not match (a choice)
  bool loop = false;           // repeat the file (the dock's repeat button)
  bool loop_all = false;       // repeat the queue: after its last item, the first again
  bool shuffle = false;        // music: the list in a shuffled order
  bool ambient = true;      // ambient light behind the window
  double ambient_strength = 0.15;  // 0.05..1: starts soft, the person turns it up
  bool resume = true;        // continue where a file was left
  // (1.4.2) "mostrar na tela inicial": only whether the home shows the list. Cue keeps everything
  // in any case (where each file was left, its tracks, its subtitle timing, the pictures): hiding
  // the list costs nothing (Biel, 25/11). "apagar histórico" is the way to forget
  bool show_recents = true;
  // (1.4.2, "mostrar uma pasta") a folder of the person's own on the home, in place of the recents:
  // the one chosen ("" none) and whether it is shown (its switch in the ··· menu; off, the recents
  // come back and the folder stays chosen). Written only once one is chosen
  std::string home_folder;
  bool home_folder_on = false;
  std::string slang, alang;  // last subtitle / audio language picked by hand
  bool onboarded = false;     // the first-run welcome was seen (or skipped)
  std::string news_seen;      // the last version whose "saiu do forno" was shown ("" before 1.1)
  std::string news_closed;    // the last version whose "what's new" line was closed on the home
  int64_t installed = 0;      // when Cue first ran here (seconds since 1970; set on the first run that knew it)
  std::string survey;         // the survey's invitation: "" not yet, "answered" or "declined" (never again)
  // interface language: "auto" follows Windows' display languages at every start; a tag
  // ("pt-BR", "en", "es", "fr", "zh-Hans") is the person's own choice and stays until changed.
  // Independent of slang/alang (subtitle and audio tracks).
  std::string language = "auto";
  // updates (GitHub releases): when the last check ran (unix seconds), what it found,
  // and a version the person chose to skip
  int64_t update_checked = 0;
  std::string update_available, update_skipped;
  // the phone remote: on (its server starts with Cue), the pairing sound, the folders the phone
  // may open, and the phones that paired (their credentials; the oldest is forgotten past
  // remote::kMaxTokens).
  // On disk the credentials are sealed (secret_store.h: DPAPI on Windows) under "credentials";
  // in memory remote_tokens holds them in the clear, but only once unseal_remote() has run (the
  // remote starts): opening Cue never waits for DPAPI. remote_sealed is what state.json holds,
  // in the same order; a credential keeps its sealed form from save to save, so an unchanged
  // state is not written again. A state.json from before 1.4 held the credentials in the clear
  // ("tokens"): they are read as they are and sealed by seal_remote() (the phones stay paired).
  struct RemoteFolder { std::string path; bool on = true; };
  bool remote_on = false, remote_sound = true, remote_folders_set = false;
  std::vector<RemoteFolder> remote_folders;
  std::vector<std::string> remote_tokens;
  std::vector<std::string> remote_sealed;
  bool remote_unsealed = true;       // remote_tokens is current (nothing sealed, unsealed, or set since)
  bool remote_needs_seal = false;    // read in the clear from an older state.json
  std::map<std::string, std::string> remote_seal_cache;  // credential -> its sealed form
  // Reads the credentials out of remote_sealed (once; an unreadable one is dropped: that phone
  // pairs again). Returns how many were dropped.
  int unseal_remote();
  // remote_tokens changed (a phone paired, or all were forgotten): seals what is new, keeps the
  // sealed form of the others. Does nothing while the credentials are still sealed.
  void seal_remote();
  // every phone forgotten (the remote turned off): nothing left in memory or on disk
  void forget_remote() {
    remote_tokens.clear(); remote_sealed.clear(); remote_seal_cache.clear();
    remote_unsealed = true; remote_needs_seal = false;
  }

  // ── session ────────────────────────────────────────────────────
  DockPlace dock;
  // last normal window rect (physical px at `dpi`), and whether it was maximized
  struct WinPlace { bool has = false; int x = 0, y = 0, w = 0, h = 0, dpi = 96; bool max = false; } win;
  int eggs_seen = 0;  // bitmask of the home's surprises already seen (Christmas: bits 5-7)

  // ── media ──────────────────────────────────────────────────────
  std::vector<RecentItem> recents;  // newest first
  static constexpr size_t kMaxRecents = 24;  // kept on disk; home shows 6
  // subtitle timings kept without a file's name, matched by the subtitle's print (sub_sync_cache.h):
  // a subtitle file's track as "file:" alone, one of a film's own tracks as "id:<n>:<lang>" with
  // the film's print. Filled when the history is erased (and by 1.4.2's first builds); looked into
  // in any case. Newest first
  std::vector<TrackSync> syncs_kept;
  static constexpr size_t kKeptSyncs = 64;
  // a file's timings into syncs_kept (those that can be matched again: with a print)
  void fold_syncs(const RecentItem& r, int64_t now);
  // a timing found for the same subtitle elsewhere: another recent file (moved, renamed), the list
  // set aside, or syncs_kept. `key` the track as the open file names it; null when none
  const TrackSync* sync_like(const std::string& print, const std::string& key, const RecentItem* except) const;

  // what load() found: "ok", "missing", "migrated", "recovered" (from backup), "reset" (corrupt),
  // "unreadable" (the file is there but could not be read: never overwrite it)
  std::string load_status;
  bool save_blocked = false;
  std::string blocked_base;  // (1.4.1) the settings this session started from while the file was held

  bool load(const std::filesystem::path& path);
  bool save(const std::filesystem::path& path) const;
  std::string json() const;
  // (1.4.1) a file held at start (save_blocked) and readable now: what this session changed goes
  // over what the file says (the rest is the file's), and saving works again; false while it is held
  bool unblock(const std::filesystem::path& path);

  RecentItem* find(const std::string& media_path);
  RecentItem& touch(const std::string& media_path, double dur, int64_t now);
  bool set_position(const std::string& media_path, double pos, double dur); // false when unchanged
  // "apagar histórico": every file forgotten; their subtitle timings stay, without any name
  void clear_recents(int64_t now);
  // Where to resume, or -1. Skips the very start and the very end, and anything under 10 minutes
  // (kShortClip): a clip, a trailer, a song starts over. Its place is still noted (the home and the
  // phone use it to tell a file watched to its end from one left halfway), never gone back to.
  static constexpr double kShortClip = 10 * 60;
  double resume_point(const std::string& media_path) const;
  SubStyle style_for(const std::string& media_path) const;
  void set_style_for(const std::string& media_path, const SubStyle& st);

 private:
  bool parse(const std::string& text);
};
using Store = SettingsStore;

std::string normalize_path(const std::string& p);
