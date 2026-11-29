// Which subtitle languages a film opens with first: the one picked by hand, Cue's language, the
// Windows region, English last; each with the names films tag it with, each once.
#include <cassert>
#include <cstdio>
#include <string>
#include "../src/core/track_lang.h"

int main() {
  using track_lang::order;
  // a Brazilian, nothing picked yet: Brazil's names before Portugal's, English last
  assert(order("", "pt-BR", "pt-BR") == "pt-BR,pob,pt,por,en,eng");
  // a French person: no Portuguese before English any more (1.4.1 put "por" in for everyone)
  assert(order("", "fr", "fr-FR") == "fr,fra,fre,fr-FR,en,eng");
  // Cue in German on a Windows set to Brazil: German first, then the region
  assert(order("", "de", "pt-BR") == "de,deu,ger,pt-BR,pob,pt,por,en,eng");
  // picked by hand before (as the track said it: "spa"): first
  assert(order("spa", "pt-BR", "pt-BR") == "spa,es,pt-BR,pob,pt,por,en,eng");
  assert(order("pob", "en", "en-US") == "pob,pt-BR,pt,por,en,eng,en-US");
  // Chinese: Simplified's names; English alone
  assert(order("", "zh-Hans", "zh-CN") == "zh-Hans,zh-CN,chs,zh,zho,chi,en,eng");
  assert(order("", "en", "en-US") == "en,eng,en-US");
  // which subtitle a film opens with (nothing chosen by hand for it)
  {
    using track_lang::choose_sub;
    auto T = [](int64_t id, const char* lang, bool forced = false, bool sdh = false, bool def = false) {
      Track t; t.id = id; t.type = "sub"; t.lang = lang; t.forced = forced; t.hearing_impaired = sdh; t.is_default = def; return t;
    };
    const std::string br = order("", "pt-BR", "pt-BR");
    const std::vector<std::string> me = {"pt-BR", "pt-BR"};
    // an English film with English subtitles only, for a Brazilian: on (it was off with the engine's rule)
    assert(choose_sub({T(1, "eng"), T(2, "eng", false, true)}, "eng", br, me) == 1);
    // Portuguese there: Brazil's first, the plain one before the one for the deaf
    assert(choose_sub({T(1, "eng"), T(2, "por", false, true), T(3, "pt-PT"), T(4, "pt-BR")}, "eng", br, me) == 4);
    assert(choose_sub({T(1, "eng"), T(2, "pob", false, true), T(3, "pob")}, "eng", br, me) == 3);
    assert(choose_sub({T(1, "eng"), T(2, "por")}, "eng", br, me) == 2);
    // dubbed in Portuguese, or made in Brazil: off, but its forced track (signs) on
    assert(choose_sub({T(1, "por"), T(2, "eng")}, "por", br, me) == 0);
    assert(choose_sub({T(1, "por"), T(2, "por", true), T(3, "eng")}, "pt-BR", br, me) == 2);
    // a French film with Japanese subtitles only: still on (the default one, or the first)
    assert(choose_sub({T(1, "jpn"), T(2, "kor", false, false, true)}, "fra", br, me) == 2);
    assert(choose_sub({T(1, "jpn")}, "fra", br, me) == 1);
    // sound with no language: on
    assert(choose_sub({T(1, "eng")}, "", br, me) == 1);
    // an American with Cue in English: an English film opens without subtitles; a French one with English ones
    const std::string us = order("", "en", "en-US");
    assert(choose_sub({T(1, "eng"), T(2, "fre")}, "eng", us, {"en", "en-US"}) == 0);
    assert(choose_sub({T(1, "fre"), T(2, "eng")}, "fre", us, {"en", "en-US"}) == 2);
    // English picked by hand before, for a Brazilian: English first; but an English film is not "their own"
    assert(choose_sub({T(1, "por"), T(2, "eng")}, "eng", order("eng", "pt-BR", "pt-BR"), me) == 2);
    assert(choose_sub({}, "eng", br, me) == 0);
  }
  std::puts("Subtitle languages: the hand-picked one, Cue's, the region's and English, each with its other names, once; the subtitle a film opens with (on, unless heard in the person's own language) passed");
}
