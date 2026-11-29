// Which subtitle languages the engine looks for first when a film opens (mpv's "slang"), in the
// person's order: the language they last picked by hand, Cue's own language (the one in Settings,
// or Windows' when it follows Windows), the region Windows is set to, and English last. Each one
// with the names films use for it: "pt-BR", "pob", "pt", "por" for Brazilian Portuguese, since a
// track may be tagged with any of them. (1.4.2, 24/11: it used to put Portuguese before English
// for everyone, and to ignore the language chosen in Cue.)
#pragma once
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

#include "model.h"

namespace track_lang {

struct Map { const char* two; const char* three; const char* three_b; };
inline constexpr Map kMaps[] = {
    {"pt", "por", nullptr}, {"en", "eng", nullptr}, {"es", "spa", nullptr}, {"fr", "fra", "fre"}, {"de", "deu", "ger"},
    {"zh", "zho", "chi"},   {"ru", "rus", nullptr}, {"ja", "jpn", nullptr}, {"it", "ita", nullptr}, {"ko", "kor", nullptr},
    {"nl", "nld", "dut"},   {"pl", "pol", nullptr}, {"tr", "tur", nullptr}, {"sv", "swe", nullptr}, {"da", "dan", nullptr},
    {"nb", "nob", "nor"},   {"no", "nor", nullptr}, {"fi", "fin", nullptr}, {"cs", "ces", "cze"}, {"el", "ell", "gre"},
    {"he", "heb", nullptr}, {"ar", "ara", nullptr}, {"hi", "hin", nullptr}, {"uk", "ukr", nullptr}, {"hu", "hun", nullptr},
    {"ro", "ron", "rum"},   {"id", "ind", nullptr}, {"vi", "vie", nullptr}, {"th", "tha", nullptr}, {"ca", "cat", nullptr},
    {"hr", "hrv", nullptr}, {"sr", "srp", nullptr}, {"bg", "bul", nullptr}, {"sk", "slk", "slo"}, {"ms", "msa", "may"}};

// The language itself, whatever its spelling: "pt" for "pt-BR", "pob", "por" and "Portuguese"'s "pt"
inline std::string base(const std::string& tag) {
  std::string low;
  for (char c : tag) low += (char)std::tolower((unsigned char)(c == '_' ? '-' : c));
  std::string b = low.substr(0, low.find('-'));
  if (b == "pob") return "pt";
  if (b == "chs" || b == "cht") return "zh";
  for (const Map& m : kMaps)
    if (b == m.two || b == m.three || (m.three_b && b == m.three_b)) return m.two;
  return b;
}

// A language tag ("pt-BR", "fr", "zh-Hans", "por") and the other names films give it.
inline std::vector<std::string> names(const std::string& tag) {
  std::vector<std::string> out;
  if (tag.empty()) return out;
  std::string low;
  for (char c : tag) low += (char)std::tolower((unsigned char)(c == '_' ? '-' : c));
  std::string base = low.substr(0, low.find('-'));
  if (base == "pob") base = "pt";
  out.push_back(tag);
  // the region's own codes first (Brazil's Portuguese is not Portugal's)
  if (low == "pt-br" || low == "pob") out.insert(out.end(), {"pt-BR", "pob"});
  if (low == "pt-pt") out.push_back("pt-PT");
  if (low == "zh-hans" || low == "zh-cn" || low == "zh-sg" || low == "chs") out.insert(out.end(), {"zh-Hans", "zh-CN", "chs"});
  if (low == "zh-hant" || low == "zh-tw" || low == "zh-hk" || low == "cht") out.insert(out.end(), {"zh-Hant", "zh-TW", "cht"});
  if (low == "es-419" || low == "es-mx") out.insert(out.end(), {"es-419", "es-MX"});
  for (const Map& m : kMaps)
    if (base == m.two || base == m.three || (m.three_b && base == m.three_b)) {
      out.push_back(m.two);
      out.push_back(m.three);
      if (m.three_b) out.push_back(m.three_b);
      break;
    }
  if (out.size() == 1 && base != low) out.push_back(base);
  return out;
}

// The whole order, each name once ("picked" may be empty: nothing picked by hand yet).
inline std::string order(const std::string& picked, const std::string& cue_language, const std::string& windows_region) {
  std::vector<std::string> all;
  auto add = [&](const std::string& tag) {
    for (const std::string& n : names(tag)) {
      bool seen = false;
      for (const std::string& a : all) {
        if (a.size() != n.size()) continue;
        bool same = true;
        for (size_t i = 0; i < a.size() && same; ++i) same = std::tolower((unsigned char)a[i]) == std::tolower((unsigned char)n[i]);
        seen |= same;
      }
      if (!seen) all.push_back(n);
    }
  };
  add(picked);
  add(cue_language);
  add(windows_region);
  add("en");
  std::string s;
  for (const std::string& a : all) s += (s.empty() ? "" : ",") + a;
  return s;
}

// A name in the order ("pt-BR", "pob", "pt", "eng"...) and a track's language: the same one. A
// name with its region ("pt-BR", "pob") wants that region; one without takes any ("pt": pt-PT too)
inline bool matches(const std::string& name, const std::string& track) {
  if (track.empty() || name.empty()) return false;
  auto low = [](std::string x) { for (char& c : x) c = (char)std::tolower((unsigned char)(c == '_' ? '-' : c)); return x; };
  const std::string n = low(name), t = low(track);
  if (n == t) return true;
  const bool regional = n.find('-') != std::string::npos || n == "pob" || n == "chs" || n == "cht";
  if (regional) {
    // pt-BR and pob are one; zh-Hans, zh-CN and chs are one
    auto region = [&](const std::string& x) {
      if (x == "pob" || x == "pt-br") return std::string("pt-br");
      if (x == "chs" || x == "zh-hans" || x == "zh-cn" || x == "zh-sg") return std::string("zh-hans");
      if (x == "cht" || x == "zh-hant" || x == "zh-tw" || x == "zh-hk") return std::string("zh-hant");
      return x;
    };
    return region(n) == region(t);
  }
  return base(n) == base(t);
}

// Which subtitle a film opens with when nothing was chosen for it by hand (24/11, Biel: "a legenda
// deve vir ligada, a menos que o filme seja dublado ou no idioma da pessoa"):
//  * heard in one of the person's languages (Cue's, the Windows region's; not English as a mere
//    fallback): only a forced track (signs, a line in another tongue) in that language, else none
//  * otherwise on: the first full track in the order (track_lang::order), the ones for the deaf
//    after the plain ones of the same language; else the one the file flags as default; else the
//    first full track; a file with forced tracks only, the first of them
// 0: none. `order` is the comma list from order(); `mine` the person's own languages.
inline int64_t choose_sub(const std::vector<Track>& subs, const std::string& audio_lang, const std::string& order_list,
                          const std::vector<std::string>& mine) {
  if (subs.empty()) return 0;
  std::vector<std::string> names_in;
  for (size_t i = 0; i <= order_list.size();) {
    size_t e = order_list.find(',', i);
    if (e == std::string::npos) e = order_list.size();
    if (e > i) names_in.push_back(order_list.substr(i, e - i));
    i = e + 1;
  }
  bool own = false;
  const std::string heard = base(audio_lang);
  if (!heard.empty() && heard != "und" && heard != "mul" && heard != "zxx")
    for (const std::string& m : mine) own |= !m.empty() && base(m) == heard;
  if (own) {
    for (const Track& t : subs) if (t.forced && base(t.lang) == heard) return t.id;
    return 0;
  }
  for (int pass = 0; pass < 2; ++pass)  // (plain first, then for the deaf)
    for (const std::string& n : names_in)
      for (const Track& t : subs)
        if (!t.forced && t.hearing_impaired == (pass == 1) && matches(n, t.lang)) return t.id;
  for (const Track& t : subs) if (!t.forced && t.is_default) return t.id;
  for (const Track& t : subs) if (!t.forced) return t.id;
  return subs.front().id;
}

}  // namespace track_lang
