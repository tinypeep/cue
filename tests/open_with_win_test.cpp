// Windows (1.4.2, Biel 26/11): Explorer's pictures of the files Cue opens. Cue's file types name
// the thumbnail handler the PC itself names on their extensions (Icaros on Biel's PC), Windows'
// own only when it names none or the one named is gone, and follow a change at the next start.
// The registry here is a stand-in: HKEY_CLASSES_ROOT and HKEY_CURRENT_USER are redirected to a
// throwaway key for the test (RegOverridePredefKey), so the PC's own registration is not touched.
#include "../src/win/platform.h"
#include "../src/core/thumb_handler.h"

#include <cassert>
#include <cstdio>
#include <string>

static const wchar_t* kProvider = L"{e357fccd-a995-4576-b01f-234630154e96}";
static const wchar_t* kExtract = L"{BB2E617C-0920-11D1-9A0B-00C04FC2D6C1}";
static const wchar_t* kHandler = L"{C5AEC3EC-E812-4677-A9A7-4FEE1F9AA000}";

static void put(HKEY root, const std::wstring& key, const wchar_t* name, const std::wstring& v) {
  HKEY k;
  assert(RegCreateKeyExW(root, key.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &k, nullptr) == ERROR_SUCCESS);
  RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)v.c_str(), (DWORD)((v.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(k);
}

static std::wstring get(HKEY root, const std::wstring& key, const wchar_t* name = nullptr) {
  wchar_t v[512]{};
  DWORD bytes = sizeof v;
  if (RegGetValueW(root, key.c_str(), name, RRF_RT_REG_SZ, nullptr, v, &bytes) != ERROR_SUCCESS) return {};
  return v;
}

int main() {
  const std::wstring base = L"Software\\tinypeep-cue-open-with-test-" + std::to_wstring(GetCurrentProcessId());
  HKEY classes, user;
  assert(RegCreateKeyExW(HKEY_CURRENT_USER, (base + L"\\classes").c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &classes, nullptr) == ERROR_SUCCESS);
  assert(RegCreateKeyExW(HKEY_CURRENT_USER, (base + L"\\user").c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &user, nullptr) == ERROR_SUCCESS);
  assert(RegOverridePredefKey(HKEY_CLASSES_ROOT, classes) == ERROR_SUCCESS);
  assert(RegOverridePredefKey(HKEY_CURRENT_USER, user) == ERROR_SUCCESS);

  // the PC: a handler on .mp4 and .mkv for both kinds of request, installed (its file: this test)
  wchar_t self[MAX_PATH * 2]{};
  GetModuleFileNameW(nullptr, self, MAX_PATH * 2);
  for (const wchar_t* e : {L".mp4", L".mkv"})
    for (const wchar_t* kind : {kProvider, kExtract}) put(HKEY_CLASSES_ROOT, std::wstring(e) + L"\\ShellEx\\" + kind, nullptr, L"{c5aec3ec-e812-4677-a9a7-4fee1f9aa000}");
  put(HKEY_CLASSES_ROOT, std::wstring(L"CLSID\\") + kHandler + L"\\InprocServer32", nullptr, std::wstring(L"\"") + self + L"\"");
  // .mp3 names Windows' own (a bare name: Windows finds it)
  put(HKEY_CLASSES_ROOT, std::wstring(L".mp3\\ShellEx\\") + kProvider, nullptr, L"{9DBD2C50-62AD-11D0-B806-00C04FD706EC}");
  put(HKEY_CLASSES_ROOT, L"CLSID\\{9DBD2C50-62AD-11D0-B806-00C04FD706EC}\\InprocServer32", nullptr, L"shell32.dll");

  const std::wstring video = L"Software\\Classes\\tinyoffice.Cue.video\\ShellEx\\";
  const std::wstring audio = L"Software\\Classes\\tinyoffice.Cue.audio\\ShellEx\\";
  const std::wstring app = L"Software\\Classes\\Applications\\Cue.exe\\ShellEx\\";
  const std::wstring windows = widen(thumb_handler::kWindows);
  assert(register_open_with(nullptr));
  assert(get(HKEY_CURRENT_USER, video + kProvider) == kHandler);  // the PC's choice, not Windows'
  assert(get(HKEY_CURRENT_USER, video + kExtract) == kHandler);
  assert(get(HKEY_CURRENT_USER, audio + kProvider) == windows);   // what .mp3 names
  assert(get(HKEY_CURRENT_USER, audio + kExtract) == windows);    // (no music names one: Windows')
  assert(get(HKEY_CURRENT_USER, app + kProvider) == kHandler);    // (2 videos against 1 song)
  // Cue never writes the extensions' own keys
  assert(get(HKEY_CLASSES_ROOT, std::wstring(L".mp4\\ShellEx\\") + kProvider) == L"{c5aec3ec-e812-4677-a9a7-4fee1f9aa000}");
  HKEY k;
  assert(RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\.mp4\\ShellEx", 0, KEY_READ, &k) != ERROR_SUCCESS);

  // the codec pack taken out, its keys left behind: its file is gone, so Windows' own again, at the next start
  put(HKEY_CLASSES_ROOT, std::wstring(L"CLSID\\") + kHandler + L"\\InprocServer32", nullptr, L"C:\\no such folder\\IcarosThumbnailProvider.dll");
  refresh_open_with();
  assert(get(HKEY_CURRENT_USER, video + kProvider) == windows);
  assert(get(HKEY_CURRENT_USER, app + kExtract) == windows);
  // and put back in: followed again
  put(HKEY_CLASSES_ROOT, std::wstring(L"CLSID\\") + kHandler + L"\\InprocServer32", nullptr, self);
  refresh_open_with();
  assert(get(HKEY_CURRENT_USER, video + kProvider) == kHandler);
  // nothing changed: nothing written (the same handler spelled in lower case stays as it is)
  put(HKEY_CURRENT_USER, video + kProvider, nullptr, L"{c5aec3ec-e812-4677-a9a7-4fee1f9aa000}");
  refresh_open_with();
  assert(get(HKEY_CURRENT_USER, video + kProvider) == L"{c5aec3ec-e812-4677-a9a7-4fee1f9aa000}");

  RegOverridePredefKey(HKEY_CLASSES_ROOT, nullptr);
  RegOverridePredefKey(HKEY_CURRENT_USER, nullptr);
  RegCloseKey(classes);
  RegCloseKey(user);
  RegDeleteTreeW(HKEY_CURRENT_USER, base.c_str());
  RegDeleteKeyW(HKEY_CURRENT_USER, base.c_str());
  std::printf("Open with (Windows): Explorer's pictures follow the PC's own thumbnail handler (Windows' when it names none or it is gone), extensions never written passed\n");
  return 0;
}
