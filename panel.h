static HWND control(LPCWSTR cls, LPCWSTR text, DWORD style, int id, int x,
                    int y, int w, int h, HFONT f) {
  HWND c = CreateWindow(cls, text, WS_CHILD | WS_VISIBLE | style, x, y, w, h,
                        panel, (HMENU)(INT_PTR)id, NULL, NULL);
  SendMessage(c, WM_SETFONT, (WPARAM)f, TRUE);
  return c;
}
static void layout(void) {
  control(L"STATIC", L"监控群聊", 0, 0, 22, 17, 200, 30, bold);
  control(L"STATIC", L"精确匹配群名，留空即可删除。", 0, 0, 23, 50, 415, 24,
          normal);
  for (int i = 0; i < 3; i++) {
    HWND e =
        control(L"EDIT", groups[i], WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL,
                10 + i, 24, 80 + i * 34, 404, 27, normal);
    SendMessage(e, EM_SETLIMITTEXT, 80, 0);
  }
  control(L"STATIC", L"提醒方式", 0, 0, 22, 194, 130, 30, bold);
  LPCWSTR labels[] = {L"右下角弹窗", L"系统提示音", L"任务栏闪烁"};
  BOOL values[] = {showPopup, sound, flash};
  for (int i = 0; i < 3; i++) {
    control(L"BUTTON", labels[i], BS_AUTOCHECKBOX | WS_TABSTOP, 14 + i,
            24 + i * 138, 231, 103, 24, small);
    CheckDlgButton(panel, 14 + i, values[i]);
  }
  control(L"STATIC", L"停留", 0, 0, 24, 271, 42, 24, normal);
  control(L"EDIT", L"", WS_BORDER | ES_NUMBER | WS_TABSTOP, 13, 70, 268, 58, 26,
          normal);
  SetDlgItemInt(panel, 13, duration, FALSE);
  control(L"STATIC", L"秒  ·  1 至 600 秒，悬停暂停", 0, 0, 138, 271, 290, 24,
          normal);
  control(L"STATIC", L"微信会话监测", 0, 0, 22, 313, 180, 32, bold);
  control(L"STATIC", L"", SS_NOPREFIX, 18, 24, 351, 413, 70, small);
  control(L"STATIC",
          L"请把微信停留在聊天列表，可最小化到任务栏。\n仅识别最新摘要，快速刷"
          L"屏可能漏报。",
          0, 19, 24, 422, 414, 49, small);
  control(L"BUTTON", L"预览 AA", WS_TABSTOP, 20, 24, 486, 105, 36, normal);
  control(L"BUTTON", L"暂停", WS_TABSTOP, 21, 140, 486, 94, 36, normal);
  control(L"BUTTON", L"保存并收起", WS_TABSTOP, 22, 280, 486, 148, 36, normal);
}
static void update(void) {
  wchar_t s[384], recent[64] = L"启动时跳过已有红包";
  if (hits)
    swprintf(recent, 64, L"最近标记 %02d:%02d:%02d", lastHit.wHour,
             lastHit.wMinute, lastHit.wSecond);
  PROCESS_MEMORY_COUNTERS pm = {sizeof(pm)};
  GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof(pm));
  int active = 0;
  for (int i = 0; i < 3; i++)
    active += !!groups[i][0];
  const wchar_t *state = paused              ? L"已暂停"
                         : FAILED(health)    ? L"等待读取微信"
                         : matched == active ? L"已找到监控群"
                                             : L"部分群不可见";
  swprintf(s, 384,
           L"%ls  ·  扫描 %u 次  ·  工作集 %.1f MiB\n匹配 %u/%d 群    免打扰 "
           L"%u    当前红包摘要 %u\n新提醒 %u  ·  %ls",
           state, queries, pm.WorkingSetSize / 1048576.0, matched, active,
           muted, markers, hits, recent);
  SetDlgItemText(panel, 18, s);
  SetDlgItemText(panel, 21, paused ? L"继续" : L"暂停");
}
static LRESULT CALLBACK panelProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (taskbar && m == taskbar) {
    tray(NIM_ADD);
    return 0;
  }
  switch (m) {
  case WM_CTLCOLORSTATIC:
    SetTextColor((HDC)w, GetDlgCtrlID((HWND)l) == 19 ? red : ink);
    SetBkColor((HDC)w, RGB(255, 255, 255));
    return (LRESULT)GetStockObject(WHITE_BRUSH);
  case WM_TIMER:
    if (!paused && !testing) {
      HRESULT prev = health;
      health = poll();
      if (FAILED(prev) != FAILED(health))
        tray(NIM_MODIFY);
    }
    if (IsWindowVisible(h) && !IsIconic(h))
      update();
    return 0;
  case TRAY:
    if (l == WM_LBUTTONUP)
      reveal();
    if (l == WM_RBUTTONUP) {
      POINT p;
      GetCursorPos(&p);
      HMENU menu = CreatePopupMenu();
      AppendMenu(menu, MF_STRING, 23, L"设置与诊断");
      AppendMenu(menu, MF_STRING, 20, L"预览 AA");
      AppendMenu(menu, MF_STRING, 21, paused ? L"继续监控" : L"暂停监控");
      AppendMenu(menu, MF_SEPARATOR, 0, NULL);
      AppendMenu(menu, MF_STRING, 24, L"退出");
      SetForegroundWindow(h);
      TrackPopupMenu(menu, TPM_RIGHTBUTTON, p.x, p.y, 0, h, NULL);
      DestroyMenu(menu);
    }
    return 0;
  case WM_COMMAND:
    switch (LOWORD(w)) {
    case 20: {
      wchar_t n[81] = {0};
      for (int i = 0; i < 3 && !*n; i++) {
        if (GetDlgItem(h, 10 + i))
          GetDlgItemText(h, 10 + i, n, 81);
        else
          wcscpy(n, groups[i]);
      }
      UINT prev = duration, d = GetDlgItemInt(h, 13, NULL, FALSE);
      if (d >= 1 && d <= 600)
        duration = d;
      notify(*n ? n : L"test", TRUE);
      duration = prev;
      break;
    }
    case 21:
      paused = !paused;
      resetMonitor();
      tray(NIM_MODIFY);
      update();
      break;
    case 22:
      if (saveConfig())
        hidePanel();
      else
        MessageBox(h,
                   L"请保留至少一个不重复的群名和一种提醒方式，检查时长及目录写"
                   L"入权限。",
                   L"保存失败", MB_OK);
      break;
    case 23:
      reveal();
      break;
    case 24:
      DestroyWindow(h);
      break;
    case IDCANCEL:
      hidePanel();
      break;
    }
    return 0;
  case WM_CLOSE:
    hidePanel();
    return 0;
  case WM_DESTROY:
    PostQuitMessage(0);
    return 0;
  }
  return DefWindowProc(h, m, w, l);
}
static BOOL desktopScene(const char *arg) {
  return !strcmp(arg, "--scene=desktop");
}
static int tests(void) {
  if (!desktopScene("--scene=desktop") || desktopScene("/tray") ||
      desktopScene(""))
    return 29;
  Preview a, b;
  if (parseRow(L"test\n小明: [微信红包] 恭喜发财\n22:24\n消息免打扰\n", &a) !=
          0 ||
      !a.muted || !a.packet)
    return 1;
  if (parseRow(L"Test\n小明: [微信红包]", &b) != -1 ||
      parseRow(L"test2\n小明: [微信红包]", &b) != -1 ||
      packet(L"小王：有人发[微信红包]") || packet(L"抢红包") ||
      packet(L"[微信红包]"))
    return 2;
  if (parseRow(L"test\n小明: 你好", &b) != 0 || b.packet || advance(0, a, TRUE))
    return 3;
  primed = TRUE;
  if (advance(0, a, TRUE) || advance(0, b, TRUE) || !advance(0, a, TRUE) ||
      advance(0, a, TRUE))
    return 16;
  resetMonitor();
  if (duration != 10 || sound || flash || !showPopup)
    return 4;
  SetDlgItemText(panel, 11, L"中文测试群");
  SetDlgItemText(panel, 12, L"test");
  if (saveConfig())
    return 5;
  SetDlgItemText(panel, 12, L"");
  SetDlgItemInt(panel, 13, 1, FALSE);
  if (!saveConfig() || groupIndex(L"中文测试群") != 1 || duration != 1)
    return 6;
  applyPreview(0, b, FALSE);
  primed = TRUE;
  if (cards[0].win || hits)
    return 19;
  applyPreview(0, a, TRUE);
  applyPreview(0, a, TRUE);
  if (!cards[0].win || cards[1].win || hits != 1)
    return 20;
  Preview flags;
  if (parseRow(L"test\n小明: [微信红包] 恭喜发财\n22:24\n", &flags) != 0 ||
      flags.fingerprint != a.fingerprint)
    return 21;
  notify(L"中文测试群", TRUE);
  if (!cards[0].win || !cards[1].win || GetForegroundWindow() == cards[0].win)
    return 7;
  RECT first, bounds;
  wchar_t label[32];
  GetWindowRect(cards[0].win, &first);
  GetWindowRect(cards[1].win, &bounds);
  GetWindowText(cards[0].win, label, 32);
  if (wcscmp(label, L"AA") || first.right - first.left != 160 ||
      first.bottom - first.top != 64 || bounds.bottom >= first.top ||
      bounds.right != first.right)
    return 22;
  HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
  HBITMAP bitmap = CreateCompatibleBitmap(screen, CARD_W, CARD_H);
  HGDIOBJ old = SelectObject(dc, bitmap);
  paintCard(dc);
  int whites = 0;
  for (int y = 12; y < CARD_H - 12; y++)
    for (int x = 45; x < CARD_W - 45; x++)
      if (GetPixel(dc, x, y) == RGB(255, 255, 255))
        whites++;
  BOOL dark = GetPixel(dc, 15, 20) == RGB(43, 43, 43);
  SelectObject(dc, old);
  DeleteObject(bitmap);
  DeleteDC(dc);
  ReleaseDC(NULL, screen);
  if (!dark || whites < 20)
    return 24;
  notify(L"test", TRUE);
  SendMessage(cards[2].win, WM_RBUTTONUP, 0, 0);
  if (cards[2].win)
    return 23;
  SendMessage(cards[0].win, WM_MOUSEMOVE, 0, 0);
  SendMessage(panel, WM_COMMAND, 21, 0);
  if (!paused)
    return 8;
  SendMessage(panel, WM_COMMAND, 21, 0);
  return 0;
}
typedef struct {
  LPCWSTR path;
  HWND main;
  LONGLONG area;
} ExistingClient;

static BOOL CALLBACK findExistingClient(HWND h, LPARAM data) {
  ExistingClient *client = (ExistingClient *)data;
  WCHAR title[32], path[MAX_PATH];
  GetWindowTextW(h, title, 32);
  if (wcscmp(title, L"微信") && wcscmp(title, L"WeChat"))
    return TRUE;
  DWORD pid = 0, n = MAX_PATH;
  GetWindowThreadProcessId(h, &pid);
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!p)
    return TRUE;
  BOOL same = QueryFullProcessImageNameW(p, 0, path, &n) &&
              !wcsicmp(client->path, path);
  CloseHandle(p);
  WINDOWPLACEMENT wp = {.length = sizeof(wp)};
  if (!same || !GetWindowPlacement(h, &wp) || GetWindow(h, GW_OWNER))
    return TRUE;
  RECT r = wp.rcNormalPosition;
  LONGLONG area = (LONGLONG)(r.right - r.left) * (r.bottom - r.top);
  if (area > client->area) {
    client->area = area;
    client->main = h;
  }
  return TRUE;
}
static BOOL startClient(LPCWSTR path) {
  LPCWSTR name = wcsrchr(path, L'\\');
  if (!name || wcsicmp(name, L"\\Weixin.exe") || path[1] != L':' ||
      path[2] != L'\\' || wcslen(path) >= MAX_PATH || wcschr(path, L'"'))
    return FALSE;
  ExistingClient client = {.path = path};
  EnumWindows(findExistingClient, (LPARAM)&client);
  if (client.main && IsWindow(client.main)) {
    if (IsIconic(client.main) || !IsWindowVisible(client.main))
      ShowWindowAsync(client.main, SW_RESTORE);
    SetForegroundWindow(client.main);
    return TRUE;
  }
  WCHAR dir[MAX_PATH], cmd[MAX_PATH + 32];
  wcsncpy(dir, path, name - path);
  dir[name - path] = 0;
  swprintf(cmd, _countof(cmd), L"\"%ls\" --scene=desktop", path);
  STARTUPINFOW si = {.cb = sizeof(si),
                     .dwFlags = STARTF_USESHOWWINDOW,
                     .wShowWindow = SW_SHOWNORMAL};
  PROCESS_INFORMATION pi = {0};
  if (!CreateProcessW(path, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi))
    return FALSE;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return TRUE;
}
static BOOL launchWeixin(BOOL scene) {
  int count = 0;
  LPWSTR *args = CommandLineToArgvW(GetCommandLineW(), &count);
  BOOL ok = !scene && args && count == 3 && startClient(args[2]);
  if (args)
    LocalFree(args);
  if (ok)
    return TRUE;
  WCHAR path[MAX_PATH];
  DWORD bytes = sizeof(path);
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Tencent\\Weixin",
                   L"InstallPath", RRF_RT_REG_SZ, NULL, path,
                   &bytes) != ERROR_SUCCESS)
    return FALSE;
  size_t n = wcslen(path);
  if (!n || n + 12 >= MAX_PATH)
    return FALSE;
  if (path[n - 1] != L'\\')
    path[n++] = L'\\';
  wcscpy(path + n, L"Weixin.exe");
  return startClient(path);
}
int main(int argc, char **argv) {
  testing = argc > 1 && !strcmp(argv[1], "/test");
  // Forward every desktop click to Weixin, even if the tray is already running.
  BOOL scene = argc > 1 && desktopScene(argv[1]);
  if (argc > 1 && (scene || !strcmp(argv[1], "/wechat")) &&
      !launchWeixin(scene))
    return 25;
  // Bound the working set on Windows systems that allow hard limits.
  SetProcessWorkingSetSizeEx(GetCurrentProcess(), 512 * 1024, 19 * 1024 * 1024,
                             QUOTA_LIMITS_HARDWS_MIN_DISABLE |
                                 QUOTA_LIMITS_HARDWS_MAX_ENABLE);
  if (argc > 1 && !strcmp(argv[1], "/probe")) {
    probeOnly = TRUE;
    CoInitialize(NULL);
    for (int i = 0; i < 8; i++) {
      DWORD start = GetTickCount();
      health = poll();
      PROCESS_MEMORY_COUNTERS pm = {sizeof(pm)};
      GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof(pm));
      printf("minimized=%d attached=%d rows=%u matched=%u muted=%u markers=%u "
             "changed=%u hits=%u ms=%lu ws=%zu\n",
             IsIconic(wx), !!sessions, rows, matched, muted, markers, changes,
             hits, GetTickCount() - start, pm.WorkingSetSize);
      Sleep(500);
    }
    releaseList();
    CoUninitialize();
    return queries ? 0 : 18;
  }
  if (!testing) {
    HANDLE single = CreateMutex(NULL, FALSE, L"Local\\RedAlertLite.v1");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS) {
      return 0;
    }
  }
  if (GetModuleFileName(NULL, exe, MAX_PATH) >= MAX_PATH - 18)
    return 11;
  wcscpy(ini, exe);
  wcscpy(wcsrchr(ini, L'\\') + 1, L"RedAlert.ini");
  if (testing) {
    GetTempPath(MAX_PATH, ini);
    wchar_t tmp[MAX_PATH];
    if (!GetTempFileName(ini, L"rda", 0, tmp))
      return 12;
    DeleteFile(tmp);
    wcscpy(ini, tmp);
  }
  loadConfig();
  normal = font(16, 400);
  small = font(14, 400);
  bold = font(20, 700);
  cardFont = CreateFont(-26, 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                        CLEARTYPE_QUALITY, 0, L"Segoe UI");
  nid.hIcon = icon();
  WNDCLASS wc = {.lpfnWndProc = panelProc,
                 .hInstance = GetModuleHandle(NULL),
                 .hIcon = nid.hIcon,
                 .hCursor = LoadCursor(NULL, IDC_ARROW),
                 .hbrBackground = GetStockObject(WHITE_BRUSH),
                 .lpszClassName = L"RedAlertPanel"};
  RegisterClass(&wc);
  wc.lpszClassName = L"RedCard";
  wc.lpfnWndProc = cardProc;
  wc.hCursor = LoadCursor(NULL, IDC_HAND);
  RegisterClass(&wc);
  DWORD style = WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT r = {0, 0, 452, 545};
  AdjustWindowRect(&r, style, FALSE);
  panel = CreateWindow(L"RedAlertPanel", L"红包提醒  ·  会话摘要版", style,
                       CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                       r.bottom - r.top, NULL, NULL, NULL, NULL);
  if (!panel)
    return 13;
  if (testing)
    layout();
  taskbar = RegisterWindowMessage(L"TaskbarCreated");
  nid.cbSize = sizeof(nid);
  nid.hWnd = panel;
  nid.uID = 1;
  nid.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
  nid.uCallbackMessage = TRAY;
  if (FAILED(CoInitialize(NULL)))
    return 17;
  if (!testing)
    tray(NIM_ADD);
  SetTimer(panel, 1, 500, NULL);

  int result = 0;
  if (testing) {
    if (IsWindowVisible(panel))
      return 26;
    result = tests();
    SetTimer(panel, 2, 3000, NULL);
  }
  MSG msg;
  while (!result && GetMessage(&msg, NULL, 0, 0) > 0) {
    if (testing && msg.hwnd == panel && msg.message == WM_TIMER &&
        msg.wParam == 2) {
      if (!cards[0].win)
        result = 9;
      if (cards[1].win)
        result = 14;
      if (hits != 1)
        result = 10;
      hidePanel();
      if (GetDlgItem(panel, 10))
        result = 15;
      SendMessage(panel, TRAY, 1, WM_LBUTTONUP);
      if (!IsWindowVisible(panel) || !GetDlgItem(panel, 10))
        result = 27;
      SendMessage(panel, WM_CLOSE, 0, 0);
      if (IsWindowVisible(panel))
        result = 28;
      break;
    }
    if (!IsWindowVisible(panel) || !IsDialogMessage(panel, &msg)) {
      TranslateMessage(&msg);
      DispatchMessage(&msg);
    }
  }
  if (testing)
    DeleteFile(ini);
  else
    tray(NIM_DELETE);
  releaseList();
  CoUninitialize();
  return result;
}
