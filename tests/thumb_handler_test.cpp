// (1.4.2, Biel 26/11) Explorer's pictures of the files Cue opens: Cue's types name the thumbnail
// handler the PC itself names on their extensions, and Windows' own only when it names none.
#include "../src/core/thumb_handler.h"
#include <cassert>
#include <iostream>

int main() {
  using namespace thumb_handler;
  const std::string icaros = "{c5aec3ec-e812-4677-a9a7-4fee1f9aa000}";
  const std::string ICAROS = "{C5AEC3EC-E812-4677-A9A7-4FEE1F9AA000}";
  const std::string other = "{11111111-2222-3333-4444-555555555555}";

  // one spelling: braces, upper case; anything else is no class id
  assert(canonical(icaros) == ICAROS);
  assert(canonical(" " + icaros + " ") == ICAROS);
  assert(canonical(kWindows) == kWindows);
  assert(canonical("").empty());
  assert(canonical("c5aec3ec-e812-4677-a9a7-4fee1f9aa000").empty());  // no braces
  assert(canonical("{c5aec3ec-e812-4677-a9a7-4fee1f9aa00}").empty());  // one digit short
  assert(canonical("{c5aec3ec_e812-4677-a9a7-4fee1f9aa000}").empty());
  assert(canonical("{g5aec3ec-e812-4677-a9a7-4fee1f9aa000}").empty());
  assert(canonical("C:\\Program Files\\x.dll").empty());

  // Biel's PC: Icaros (from the K-Lite Codec Pack) on every video but .webm, which names none
  std::vector<std::string> biel(15, icaros);
  biel[5] = "";  // .webm
  assert(choose(biel) == ICAROS);
  // a clean Windows: Windows' own on the extensions, or nothing at all
  assert(choose({kWindows, kWindows, "", kWindows}) == kWindows);
  assert(choose({}) == kWindows);
  assert(choose({"", "", ""}) == kWindows);
  assert(choose({"not a class id", ""}) == kWindows);  // (a codec pack taken out leaves junk: Windows')
  // mixed: the one named most; a tie, the first named in Cue's order (.mp4 first)
  assert(choose({kWindows, icaros, icaros, "", kWindows, icaros}) == ICAROS);
  assert(choose({icaros, kWindows, kWindows}) == kWindows);
  assert(choose({other, icaros}) == canonical(other));
  assert(choose({"", icaros, other}) == ICAROS);
  // the same one spelled two ways counts once for both
  assert(choose({icaros, ICAROS, kWindows, kWindows}) == ICAROS);
  std::cout << "Thumbnail handler: Cue's types name the PC's own choice for their extensions (Windows' only when it names none), class ids in one spelling passed\n";
  return 0;
}
