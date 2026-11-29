// (1.4.2, "mostrar uma pasta") Windows' own listing of the home's folder (home_folder_win.cpp), on
// a real disk (Windows only; tools/wine-tests.sh, tools\native-tests.bat):
//  * names with accents and emoji come back as they are, and open again from what is kept
//  * hidden files are left out; a folder past the second level is not read
//  * a path longer than Windows' old 260 characters is still read
//  * a file held open by another program with no sharing at all is still listed: nothing is opened
//    to list it (OneDrive would bring a file kept in the cloud down to read it)
//  * the date each came (its creation) orders the folder: newest first
//  * a folder gone answers "not found"
#include "../src/win/home_folder_win.h"

#include <windows.h>

#include <cassert>
#include <cstdio>
#include <string>

namespace {
std::wstring wide(const std::string& s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
void make(const std::wstring& path, int64_t unix_created) {
  HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  assert(h != INVALID_HANDLE_VALUE);
  DWORD wrote = 0;
  WriteFile(h, "x", 1, &wrote, nullptr);
  const uint64_t t = (uint64_t)unix_created * 10000000ull + 116444736000000000ull;
  FILETIME ft{(DWORD)t, (DWORD)(t >> 32)};
  SetFileTime(h, &ft, nullptr, &ft);
  CloseHandle(h);
}
bool has(const home_folder::Scan& s, const std::string& name) {
  for (auto& f : s.files) if (f.name == name) return true;
  return false;
}
}  // namespace

int main() {
  wchar_t tmp[MAX_PATH];
  GetTempPathW(MAX_PATH, tmp);
  const std::wstring root = std::wstring(tmp) + L"cue_home_folder_" + std::to_wstring(GetCurrentProcessId());
  const std::string root8 = [&] {
    std::string o(WideCharToMultiByte(CP_UTF8, 0, root.c_str(), -1, nullptr, 0, nullptr, nullptr) - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, root.c_str(), -1, o.data(), (int)o.size() + 1, nullptr, nullptr);
    return o;
  }();
  CreateDirectoryW(root.c_str(), nullptr);
  const int64_t now = 1795600000, day = 86400;
  const std::string accent = "Ação – São Paulo 🎬.mkv";
  make(root + L"\\" + wide(accent), now - day);
  make(root + L"\\Velho.mp4", now - 30 * day);
  make(root + L"\\Novo.mp4", now);
  make(root + L"\\capa.jpg", now);
  make(root + L"\\Escondido.mkv", now);
  SetFileAttributesW((root + L"\\Escondido.mkv").c_str(), FILE_ATTRIBUTE_HIDDEN);
  CreateDirectoryW((root + L"\\Séries").c_str(), nullptr);
  CreateDirectoryW((root + L"\\Séries\\Twin Peaks").c_str(), nullptr);
  CreateDirectoryW((root + L"\\Séries\\Twin Peaks\\Season 1").c_str(), nullptr);
  make(root + L"\\Séries\\Twin Peaks\\Twin.Peaks.S01E01.mkv", now - 2 * day);
  make(root + L"\\Séries\\Twin Peaks\\Season 1\\Twin.Peaks.S01E02.mkv", now - 2 * day);  // (third level: not read)
  // a long path: a folder of 200 characters with a file of 120 in it
  const std::wstring longdir = L"\\\\?\\" + root + L"\\" + std::wstring(200, L'd');
  CreateDirectoryW(longdir.c_str(), nullptr);
  const std::wstring longname = std::wstring(116, L'f') + L".mkv";
  make(longdir + L"\\" + longname, now - 3 * day);
  // a file held by another program, shared with nobody
  make(root + L"\\Preso.mkv", now - 4 * day);
  HANDLE held = CreateFileW((root + L"\\Preso.mkv").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
  assert(held != INVALID_HANDLE_VALUE);

  const home_folder::Scan s = home_folder::scan(root8, list_folder_win);
  CloseHandle(held);
  assert(s.found && !s.truncated);
  assert(has(s, accent) && has(s, "Velho.mp4") && has(s, "Novo.mp4") && has(s, "Preso.mkv") && has(s, "Twin.Peaks.S01E01.mkv"));
  assert(has(s, std::string(116, 'f') + ".mkv"));
  assert(!has(s, "capa.jpg") && !has(s, "Escondido.mkv") && !has(s, "Twin.Peaks.S01E02.mkv"));
  // each path opens again as it was kept
  for (auto& f : s.files) {
    std::wstring w = wide(f.path);
    if (w.size() >= 240) w = L"\\\\?\\" + w;
    assert(GetFileAttributesW(w.c_str()) != INVALID_FILE_ATTRIBUTES);
  }
  // newest first
  const auto v = home_folder::items(s, nullptr, 10);
  assert(v[0].title == "Novo" && v[1].title == "Ação – São Paulo 🎬" && v[2].title == "Twin Peaks");
  for (auto& f : s.files) if (f.name == "Velho.mp4") assert(f.arrived == now - 30 * day);
  // gone
  assert(!home_folder::scan(root8 + "\\nao existe", list_folder_win).found);
  std::vector<home_folder::Entry> out;
  assert(!list_folder_win(root8 + "\\Novo.mp4", out));  // (a file is not a folder)
  std::printf("home_folder_win: %zu files read, all checks passed\n", s.files.size());
  return 0;
}
