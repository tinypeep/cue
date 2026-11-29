// sizer.exe top0 top1 steps ms [bottom]: drags Cue's top edge from top0 to top1 (screen y) as
// Windows' sizing loop would: WM_ENTERSIZEMOVE, a SetWindowPos per step, WM_EXITSIZEMOVE.
#include <windows.h>
#include <cstdio>
#include <cstdlib>
int main(int argc, char** argv) {
  HWND h = FindWindowW(L"tinyoffice.Cue", nullptr);
  if (!h) { puts("no Cue"); return 1; }
  int y0 = atoi(argv[1]), y1 = atoi(argv[2]), n = atoi(argv[3]), ms = atoi(argv[4]);
  RECT r; GetWindowRect(h, &r);
  SendMessageW(h, WM_ENTERSIZEMOVE, 0, 0);
  for (int i = 1; i <= n; ++i) {
    int top = y0 + (y1 - y0) * i / n;
    RECT want{r.left, top, r.right, r.bottom};
    SendMessageW(h, WM_SIZING, WMSZ_TOP, (LPARAM)&want);
    SetWindowPos(h, nullptr, want.left, want.top, want.right - want.left, want.bottom - want.top, SWP_NOZORDER | SWP_NOACTIVATE);
    Sleep(ms);
  }
  if (argc > 5) Sleep(atoi(argv[5]));
  SendMessageW(h, WM_EXITSIZEMOVE, 0, 0);
  return 0;
}
