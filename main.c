#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN

#include <windows.h>

#include <psapi.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

static HWND panel;
static wchar_t groups[3][81] = {L"test"}, ini[MAX_PATH], exe[MAX_PATH];
static BOOL paused, sound, flash, autostart, showPopup = TRUE, testing;
static UINT duration = 10, taskbar;
static NOTIFYICONDATA nid;
static HFONT normal, bold, small;
static COLORREF red = RGB(201, 55, 39), ink = RGB(41, 40, 41),
                grey = RGB(102, 100, 98);
static void notify(LPCWSTR group, BOOL demo);
#include "listener.h"
#define TRAY (WM_APP + 10)
#define CFG L"RedAlert"
#define RUN L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
static LPCWSTR keys[] = {L"group1", L"group2", L"group3"};
static HFONT font(int px, int weight) {
  return CreateFont(-px, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                    CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
}
static HICON icon(void) {
  DWORD pixels[32 * 32] = {0};
  BYTE mask[128] = {0};
  for (int y = 3; y < 29; y++)
    for (int x = 5; x < 27; x++) {
      int d = (x - 16) * (x - 16) + (y - 14) * (y - 14);
      pixels[32 * y + x] =
          d < 18 ? 0xffffdd94
                 : (y <= 14 - abs(x - 16) / 3 ? 0xffed6043 : 0xffcb362a);
    }
  return CreateIcon(NULL, 32, 32, 1, 32, mask, (BYTE *)pixels);
}
static void tray(DWORD cmd) {
  wcscpy(nid.szTip, paused           ? L"红包提醒 · 已暂停"
                    : FAILED(health) ? L"红包提醒 · 通知接口不可用"
                                     : L"红包提醒 · 系统通知诊断中");
  Shell_NotifyIcon(cmd, &nid);
}
static void layout(void), update(void);
static void reveal(void) {
  if (!GetDlgItem(panel, 10))
    layout();
  update();
  ShowWindow(panel, SW_RESTORE);
  SetForegroundWindow(panel);
}
static void hidePanel(void) {
  ShowWindow(panel, SW_HIDE);
  HWND child;
  while ((child = GetWindow(panel, GW_CHILD)))
    DestroyWindow(child);
}
static BOOL CALLBACK findWX(HWND h, LPARAM param) {
  DWORD pid = 0;
  GetWindowThreadProcessId(h, &pid);
  wchar_t title[16];
  GetWindowText(h, title, 16);
  if (wcscmp(title, L"微信") && wcscmp(title, L"WeChat"))
    return TRUE;
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!p)
    return TRUE;
  DWORD len = MAX_PATH;
  wchar_t path[MAX_PATH];
  BOOL ok = QueryFullProcessImageName(p, 0, path, &len);
  CloseHandle(p);
  if (!ok)
    return TRUE;
  wchar_t *name = wcsrchr(path, L'\\');
  if (!name || wcsicmp(name, L"\\Weixin.exe"))
    return TRUE;
  if (IsWindowVisible(h)) {
    ShowWindowAsync(h, SW_RESTORE);
    SetForegroundWindow(h);
  } else
    ShellExecute(panel, L"open", path, NULL, NULL, SW_SHOWNORMAL);
  return FALSE;
}
typedef struct {
  HWND win;
  wchar_t group[81];
  BOOL demo, hover;
  ULONGLONG left, last;
} Card;
static Card cards[6];
static void stack(void) {
  RECT a;
  SystemParametersInfo(SPI_GETWORKAREA, 0, &a, 0);
  int y = a.bottom - 16;
  for (int i = 0; i < 6; i++)
    if (cards[i].win) {
      y -= 106;
      SetWindowPos(cards[i].win, HWND_TOPMOST, a.right - 344, y, 328, 106,
                   SWP_NOACTIVATE | SWP_SHOWWINDOW);
      y -= 10;
    }
}
static void draw(HDC dc, HFONT f, COLORREF c, LPCWSTR t, int x, int y, int w) {
  RECT r = {x, y, x + w, y + 32};
  SelectObject(dc, f);
  SetTextColor(dc, c);
  DrawText(dc, t, -1, &r, DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
}
static LRESULT CALLBACK cardProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  Card *c = (Card *)GetWindowLongPtr(h, GWLP_USERDATA);
  if (m == WM_NCCREATE) {
    SetWindowLongPtr(h, GWLP_USERDATA,
                     (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
    return TRUE;
  }
  if (!c)
    return DefWindowProc(h, m, w, l);
  switch (m) {
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    SetBkMode(dc, TRANSPARENT);
    DrawIconEx(dc, 13, 12, nid.hIcon, 24, 24, 0, NULL, DI_NORMAL);
    draw(dc, small, red, c->demo ? L"模拟提醒" : L"微信红包", 44, 15, 200);
    draw(dc, normal, grey, L"×", 298, 10, 24);
    draw(dc, bold, ink, c->group, 18, 40, 290);
    draw(dc, normal, grey, L"收到一个新红包", 18, 73, 290);
    EndPaint(h, &ps);
    return 0;
  }
  case WM_MOUSEMOVE: {
    TRACKMOUSEEVENT t = {sizeof(t), TME_LEAVE, h, 0};
    if (!testing)
      TrackMouseEvent(&t);
    c->hover = TRUE;
    return 0;
  }
  case WM_MOUSELEAVE:
    c->hover = FALSE;
    c->last = GetTickCount64();
    return 0;
  case WM_TIMER: {
    ULONGLONG now = GetTickCount64(), elapsed = now - c->last;
    c->last = now;
    if (!c->hover) {
      if (elapsed >= c->left)
        DestroyWindow(h);
      else
        c->left -= elapsed;
    }
    return 0;
  }
  case WM_LBUTTONUP:
    if (!(LOWORD(l) > 284 && HIWORD(l) < 40)) {
      if (c->demo)
        reveal();
      else if (EnumWindows(findWX, 0))
        reveal();
    }
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    c->win = NULL;
    stack();
    return 0;
  }
  return DefWindowProc(h, m, w, l);
}
static void notify(LPCWSTR group, BOOL demo) {
  if (!demo && sound)
    MessageBeep(MB_ICONASTERISK);
  if (!demo && flash) {
    if (!GetDlgItem(panel, 10))
      layout();
    FLASHWINFO f = {sizeof(f), panel, FLASHW_TRAY, 3, 0};
    ShowWindow(panel, SW_SHOWMINNOACTIVE);
    FlashWindowEx(&f);
  }
  if (!demo && !showPopup)
    return;
  int i = 0;
  while (i < 6 && cards[i].win)
    i++;
  if (i == 6) {
    DestroyWindow(cards[0].win);
    i = 0;
  }
  Card *c = &cards[i];
  *c = (Card){
      .demo = demo, .left = duration * 1000ULL, .last = GetTickCount64()};
  wcscpy(c->group, group);
  c->win = CreateWindowEx(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                          L"RedCard", L"", WS_POPUP, 0, 0, 328, 106, NULL, NULL,
                          NULL, c);
  if (c->win) {
    SetWindowRgn(c->win, CreateRoundRectRgn(0, 0, 329, 107, 18, 18), TRUE);
    stack();
    SetTimer(c->win, 1, 100, NULL);
  }
}
static void loadConfig(void) {
  for (int i = 0; i < 3; i++)
    GetPrivateProfileString(CFG, keys[i], i ? L"" : L"test", groups[i], 81,
                            ini);
  duration = GetPrivateProfileInt(CFG, L"seconds", 10, ini);
  if (duration < 1 || duration > 600)
    duration = 10;
  sound = !!GetPrivateProfileInt(CFG, L"sound", 0, ini);
  flash = !!GetPrivateProfileInt(CFG, L"flash", 0, ini);
  showPopup = !!GetPrivateProfileInt(CFG, L"popup", 1, ini);
  wchar_t run[MAX_PATH + 8], cmd[MAX_PATH + 8];
  DWORD size = sizeof(run);
  swprintf(cmd, _countof(cmd), L"\"%ls\" /tray", exe);
  autostart = RegGetValue(HKEY_CURRENT_USER, RUN, CFG, RRF_RT_REG_SZ, NULL, run,
                          &size) == ERROR_SUCCESS &&
              !wcsicmp(run, cmd);
}
static BOOL saveConfig(void) {
  wchar_t names[3][81], seconds[16], cmd[MAX_PATH + 8];
  int count = 0;
  for (int i = 0; i < 3; i++) {
    GetDlgItemText(panel, 10 + i, names[i], 81);
    if (names[i][0]) {
      int n = wcslen(names[i]);
      if (names[i][0] == L' ' || names[i][n - 1] == L' ' ||
          names[i][0] == L'"' || names[i][0] == L'\'')
        return FALSE;
      for (int j = 0; j < i; j++)
        if (!wcscmp(names[i], names[j]))
          return FALSE;
      count++;
    }
  }
  BOOL numeric;
  UINT sec = GetDlgItemInt(panel, 13, &numeric, FALSE);
  BOOL popup = IsDlgButtonChecked(panel, 14),
       beep = IsDlgButtonChecked(panel, 15);
  BOOL blink = IsDlgButtonChecked(panel, 16),
       startup = IsDlgButtonChecked(panel, 17);
  if (!count || !numeric || sec < 1 || sec > 600 || !(popup || beep || blink))
    return FALSE;
  HANDLE f = CreateFile(ini, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                        FILE_ATTRIBUTE_NORMAL, NULL);
  if (f != INVALID_HANDLE_VALUE) {
    WORD bom = 0xfeff;
    DWORD n;
    WriteFile(f, &bom, 2, &n, NULL);
    CloseHandle(f);
  }
  for (int i = 0; i < 3; i++)
    if (!WritePrivateProfileString(CFG, keys[i], names[i], ini))
      return FALSE;
  swprintf(seconds, 16, L"%u", sec);
  if (!WritePrivateProfileString(CFG, L"seconds", seconds, ini) ||
      !WritePrivateProfileString(CFG, L"sound", beep ? L"1" : L"0", ini) ||
      !WritePrivateProfileString(CFG, L"flash", blink ? L"1" : L"0", ini) ||
      !WritePrivateProfileString(CFG, L"popup", popup ? L"1" : L"0", ini))
    return FALSE;
  if (startup != autostart) {
    swprintf(cmd, _countof(cmd), L"\"%ls\" /tray", exe);
    if (startup) {
      if (RegSetKeyValue(HKEY_CURRENT_USER, RUN, CFG, REG_SZ, cmd,
                         (wcslen(cmd) + 1) * 2))
        return FALSE;
    } else if (RegDeleteKeyValue(HKEY_CURRENT_USER, RUN, CFG))
      return FALSE;
  }
  loadConfig();
  return TRUE;
}
#include "panel.h"
