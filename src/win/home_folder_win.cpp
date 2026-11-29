#include "home_folder_win.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "../core/file_io.h"

namespace {
std::wstring wide(const std::string& s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n > 0 ? n : 0, L'\0');
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
// false: the name has a character UTF-8 cannot carry (half of an emoji left alone); the file
// could not be opened again from what the home would keep of its name
bool utf8(const wchar_t* w, std::string& out) {
  out.clear();
  const int len = (int)wcslen(w);
  if (len == 0) return true;
  const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, len, nullptr, 0, nullptr, nullptr);
  if (n <= 0) return false;
  out.resize(n);
  WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, w, len, out.data(), n, nullptr, nullptr);
  return true;
}
int64_t unix_time(const FILETIME& ft) {
  const uint64_t t = (uint64_t)ft.dwHighDateTime << 32 | ft.dwLowDateTime;
  return t > 116444736000000000ull ? (int64_t)((t - 116444736000000000ull) / 10000000ull) : 0;
}
// a long path (a show's folder deep in another) through Windows' own long form
std::wstring long_form(std::wstring w) {
  for (auto& c : w) if (c == L'/') c = L'\\';
  if (w.size() < 240 || w.rfind(L"\\\\?\\", 0) == 0) return w;
  if (w.size() >= 3 && w[1] == L':' && w[2] == L'\\') return L"\\\\?\\" + w;
  if (w.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + w.substr(2);
  return w;
}
}  // namespace

bool list_folder_win(const std::string& dir, std::vector<home_folder::Entry>& out) {
  out.clear();
  std::wstring w = long_form(wide(dir));
  if (w.empty()) return false;
  const DWORD a = GetFileAttributesW(w.c_str());
  if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return false;
  std::wstring pattern = w;
  if (pattern.back() != L'\\') pattern += L'\\';
  pattern += L'*';
  WIN32_FIND_DATAW fd;
  // (the basic listing, in large batches: no short names, fewer trips to a network share)
  HANDLE h = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
  if (h == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;  // (a drive's empty root)
  do {
    home_folder::Entry e;
    if (!utf8(fd.cFileName, e.name)) e.bad_name = true;
    const DWORD fa = fd.dwFileAttributes;
    e.dir = (fa & FILE_ATTRIBUTE_DIRECTORY) != 0;
    e.hidden = (fa & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) != 0;
    // (a folder that only points elsewhere: never followed. OneDrive's own folders are reparse
    // points of another kind, and are read)
    e.link = e.dir && (fa & FILE_ATTRIBUTE_REPARSE_POINT) &&
             (fd.dwReserved0 == IO_REPARSE_TAG_MOUNT_POINT || fd.dwReserved0 == IO_REPARSE_TAG_SYMLINK);
    e.cloud = !e.dir && cloud_only_attributes(fa);
    e.arrived = unix_time(fd.ftCreationTime);
    if (!e.arrived) e.arrived = unix_time(fd.ftLastWriteTime);
    out.push_back(std::move(e));
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return true;
}
