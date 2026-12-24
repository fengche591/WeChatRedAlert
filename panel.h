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
  LPCWSTR labels[] = {L"右下角弹窗", L"系统提示音", L"任务栏闪烁", L"开机启动"};
  BOOL values[] = {showPopup, sound, flash, autostart};
  for (int i = 0; i < 4; i++) {
    control(L"BUTTON", labels[i], BS_AUTOCHECKBOX | WS_TABSTOP, 14 + i,
            24 + i * 105, 231, 103, 24, small);
    CheckDlgButton(panel, 14 + i, values[i]);
  }
  control(L"STATIC", L"停留", 0, 0, 24, 271, 42, 24, normal);
  control(L"EDIT", L"", WS_BORDER | ES_NUMBER | WS_TABSTOP, 13, 70, 268, 58, 26,
          normal);
  SetDlgItemInt(panel, 13, duration, FALSE);
  control(L"STATIC", L"秒  ·  1 至 600 秒，悬停暂停", 0, 0, 138, 271, 290, 24,
          normal);
  control(L"STATIC", L"通知诊断", 0, 0, 22, 313, 180, 32, bold);
  control(L"STATIC", L"", SS_NOPREFIX, 18, 24, 351, 413, 70, small);
  control(L"STATIC",
          L"免打扰群尚未验证。微信未发系统通知时无法提醒。\n点击真实提醒尝试唤"
          L"起微信，需手动选择群聊。",
          0, 19, 24, 422, 414, 49, small);
  control(L"BUTTON", L"模拟弹窗", WS_TABSTOP, 20, 24, 486, 105, 36, normal);
  control(L"BUTTON", L"暂停", WS_TABSTOP, 21, 140, 486, 94, 36, normal);
  control(L"BUTTON", L"保存并收起", WS_TABSTOP, 22, 280, 486, 148, 36, normal);
}
static void update(void) {
  wchar_t s[384], recent[64] = L"尚未识别到红包标记";
  if (hits)
    swprintf(recent, 64, L"最近标记 %02d:%02d:%02d", lastHit.wHour,
             lastHit.wMinute, lastHit.wSecond);
  PROCESS_MEMORY_COUNTERS pm = {sizeof(pm)};
  GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof(pm));
  const wchar_t *state = paused                     ? L"已暂停"
                         : health == E_ACCESSDENIED ? L"无通知读取权限"
                         : FAILED(health)           ? L"接口异常"
                         : queries                  ? L"仅检查系统通知"
                                                    : L"正在连接";
  wchar_t err[32] = L"";
  if (FAILED(health))
    swprintf(err, 32, L"  0x%08lX", (unsigned long)health);
  swprintf(s, 384,
           L"%ls%ls   ·   查询 %u 次   ·   工作集 %.1f MiB\n微信通知 %u   /   "
           L"群名匹配 %u   /   红包标记 %u\n%ls",
           state, err, queries, pm.WorkingSetSize / 1048576.0, wxCount, matched,
           hits, recent);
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
    if (!paused) {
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
      AppendMenu(menu, MF_STRING, 20, L"模拟弹窗");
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
      since = nowFile();
      releaseOp();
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
static int tests(void) {
  if (!packet(L"[微信红包] 恭喜") || !packet(L"张三：[红包]") ||
      packet(L"抢红包") || packet(L"领取了[红包]"))
    return 1;
  if (groupIndex(L"test") != 0 || groupIndex(L"Test") != -1 ||
      groupIndex(L"test2") != -1 || groupIndex(L"") != -1)
    return 2;
  since = 5;
  if (fresh(3, 5) || !fresh(3, 6) || fresh(3, 6) || !fresh(3, 7))
    return 3;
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
  since = nowFile();
  notify(L"test", TRUE);
  notify(L"中文测试群", TRUE);
  if (!cards[0].win || !cards[1].win || GetForegroundWindow() == cards[0].win)
    return 7;
  SendMessage(cards[0].win, WM_MOUSEMOVE, 0, 0);
  SendMessage(panel, WM_COMMAND, 21, 0);
  if (!paused)
    return 8;
  SendMessage(panel, WM_COMMAND, 21, 0);
  return 0;
}
int main(int argc, char **argv) {
  testing = argc > 1 && !strcmp(argv[1], "/test");
  BOOL hidden = argc > 1 && !strcmp(argv[1], "/tray");
  // Bound the working set on Windows systems that allow hard limits.
  SetProcessWorkingSetSizeEx(GetCurrentProcess(), 512 * 1024, 19 * 1024 * 1024,
                             QUOTA_LIMITS_HARDWS_MIN_DISABLE |
                                 QUOTA_LIMITS_HARDWS_MAX_ENABLE);
  if (!testing) {
    HANDLE single = CreateMutex(NULL, FALSE, L"Local\\RedAlertLite.v1");
    if (single && GetLastError() == ERROR_ALREADY_EXISTS) {
      if (!hidden)
        PostMessage(FindWindow(L"RedAlertPanel", NULL), WM_COMMAND, 23, 0);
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
  panel = CreateWindow(L"RedAlertPanel", L"红包提醒  ·  诊断版", style,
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
  since = nowFile();
  health = connectRT();
  if (!testing)
    tray(NIM_ADD);
  SetTimer(panel, 1, 500, NULL);
  if (!hidden && !testing)
    reveal();
  int result = 0;
  if (testing) {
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
      if (!queries || FAILED(health))
        result = 10;
      hidePanel();
      if (GetDlgItem(panel, 10))
        result = 15;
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
  disconnectRT();
  return result;
}
