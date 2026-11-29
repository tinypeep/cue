#pragma once
// (1.4.2) Explorer's pictures of the files Cue opens (GitHub edition).
//
// Explorer asks the program that opens a file which thumbnail handler to use before it asks the
// file's extension. Cue's file types used to name Windows' own handler ("Property Thumbnail
// Handler", {9DBD2C50…}) always, so a handler the PC had chosen for its videos (Icaros, from the
// K-Lite Codec Pack, which reads H.264 at 10 bits and HEVC) was passed over while Cue was the
// default program, and those files showed plain icons (Biel's PC, 26/11). VLC names none, so
// Explorer used the PC's choice.
//
// Now each of Cue's types names, for each of the two kinds of request (the new one,
// IThumbnailProvider, and the old one, IExtractImage), the handler the PC itself names on the
// extensions of that type: the one named most, a tie going to the first named in Cue's order
// (.mp4 first). Where the PC names none for any of them (or only handlers no longer installed),
// Windows' own, as before. Cue reads the extensions' keys only; it never writes them.
#include <cctype>
#include <string>
#include <vector>

namespace thumb_handler {

// the request kinds Explorer looks up under ShellEx
inline constexpr const char* kProvider = "{e357fccd-a995-4576-b01f-234630154e96}";  // IThumbnailProvider
inline constexpr const char* kExtract = "{BB2E617C-0920-11D1-9A0B-00C04FC2D6C1}";   // IExtractImage
// Windows' own handler for media (what Cue named before 1.4.2, and still names when the PC names none)
inline constexpr const char* kWindows = "{9DBD2C50-62AD-11D0-B806-00C04FD706EC}";

// a class id as written in the registry, in one spelling: braces, upper case. "" when it is not one
inline std::string canonical(const std::string& s) {
  std::string t;
  for (char c : s) if (!std::isspace((unsigned char)c)) t += (char)std::toupper((unsigned char)c);
  if (t.size() != 38 || t.front() != '{' || t.back() != '}') return {};
  for (size_t i = 1; i < 37; ++i) {
    const bool dash = i == 9 || i == 14 || i == 19 || i == 24;
    if (dash ? t[i] != '-' : !std::isxdigit((unsigned char)t[i])) return {};
  }
  return t;
}

// named: for each extension of a type, in Cue's order, the handler the PC names for it ("" none,
// or one that is not installed). The one Cue's type names.
inline std::string choose(const std::vector<std::string>& named) {
  std::vector<std::pair<std::string, int>> votes;  // in order of first appearance
  for (const auto& n : named) {
    const std::string c = canonical(n);
    if (c.empty()) continue;
    bool found = false;
    for (auto& v : votes) if (v.first == c) { ++v.second; found = true; break; }
    if (!found) votes.push_back({c, 1});
  }
  if (votes.empty()) return kWindows;
  const std::pair<std::string, int>* best = &votes.front();
  for (const auto& v : votes) if (v.second > best->second) best = &v;
  return best->first;
}

}  // namespace thumb_handler
