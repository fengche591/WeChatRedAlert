#define COBJMACROS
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
static HFONT normal, bold, small, cardFont;
static COLORREF red = RGB(201, 55, 39), ink = RGB(41, 40, 41);
enum { CARD_W = 160, CARD_H = 64 };
static const wchar_t caption[] = L"AA";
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
                    : FAILED(health) ? L"红包提醒 · 等待微信会话列表"
                                     : L"红包提醒 · 会话摘要监测中");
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
      y -= CARD_H;
      SetWindowPos(cards[i].win, HWND_TOPMOST, a.right - CARD_W - 16, y, CARD_W,
                   CARD_H, SWP_NOACTIVATE | SWP_SHOWWINDOW);
      y -= 10;
    }
}
static void paintCard(HDC dc) {
  RECT bounds = {0, 0, CARD_W, CARD_H};
  int saved = SaveDC(dc);
  SelectObject(dc, GetStockObject(DC_BRUSH));
  SelectObject(dc, GetStockObject(DC_PEN));
  SetDCBrushColor(dc, RGB(43, 43, 43));
  SetDCPenColor(dc, RGB(78, 78, 78));
  RoundRect(dc, 0, 0, CARD_W, CARD_H, 16, 16);
  SetBkMode(dc, TRANSPARENT);
  SelectObject(dc, cardFont);
  SetTextColor(dc, RGB(255, 255, 255));
  DrawText(dc, caption, -1, &bounds, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
  RestoreDC(dc, saved);
}
static LRESULT CALLBACK cardProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  Card *c = (Card *)GetWindowLongPtr(h, GWLP_USERDATA);
  if (m == WM_NCCREATE) {
    SetWindowLongPtr(h, GWLP_USERDATA,
                     (LONG_PTR)((CREATESTRUCT *)l)->lpCreateParams);
    return DefWindowProc(h, m, w, l);
  }
  if (!c)
    return DefWindowProc(h, m, w, l);
  switch (m) {
  case WM_MOUSEACTIVATE:
    return MA_NOACTIVATE;
  case WM_PAINT: {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    paintCard(dc);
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
    if (!c->demo)
      jumpTo(c->group);
    DestroyWindow(h);
    return 0;
  case WM_RBUTTONUP:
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
                          L"RedCard", caption, WS_POPUP, 0, 0, CARD_W, CARD_H,
                          NULL, NULL, NULL, c);
  if (c->win) {
    SetWindowRgn(
        c->win, CreateRoundRectRgn(0, 0, CARD_W + 1, CARD_H + 1, 16, 16), TRUE);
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
  resetMonitor();
  return TRUE;
}
#include "panel.h"
