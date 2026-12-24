// x64 Windows Runtime ABI. Slots 0..5 are IInspectable.
// Use the installed combase.dll so the portable app has no runtime dependency.
typedef void *Obj;
typedef HRESULT(WINAPI *Call)(Obj, ...);
#define METHOD(o, i) ((*(Call **)(o))[i])
#define CALL(o, i, ...) METHOD(o, i)(o, __VA_ARGS__)
static void drop(Obj o) {
  if (o)
    METHOD(o, 2)(o);
}
static HRESULT(WINAPI *initRT)(int);
static void(WINAPI *endRT)(void);
static HRESULT(WINAPI *makeStr)(LPCWSTR, UINT, Obj *);
static LPCWSTR(WINAPI *rawStr)(Obj, UINT *);
static HRESULT(WINAPI *freeStr)(Obj);
static HRESULT(WINAPI *factory)(Obj, const GUID *, Obj *);
static Obj listener, op, info;
static const GUID statics = {0xff6123cf,
                             0x4386,
                             0x4aa3,
                             {0xb7, 0x3d, 0xb8, 0x04, 0xe5, 0xb6, 0x3b, 0x23}};
static const GUID asyncInfo = {0x36, 0, 0, {0xc0, 0, 0, 0, 0, 0, 0, 0x46}};
static BOOL rt;
static HRESULT connectRT(void) {
  HMODULE m = LoadLibraryW(L"combase.dll");
  if (!m)
    return E_FAIL;
#define LOAD(x, n)                                                             \
  if (!(x = (void *)GetProcAddress(m, n)))                                     \
  return E_FAIL
  LOAD(initRT, "RoInitialize");
  LOAD(endRT, "RoUninitialize");
  LOAD(factory, "RoGetActivationFactory");
  LOAD(makeStr, "WindowsCreateString");
  LOAD(rawStr, "WindowsGetStringRawBuffer");
  LOAD(freeStr, "WindowsDeleteString");
  HRESULT h = initRT(0);
  if (FAILED(h))
    return h;
  rt = TRUE;
  const wchar_t cls[] =
      L"Windows.UI.Notifications.Management.UserNotificationListener";
  Obj name = NULL, f = NULL;
  h = makeStr(cls, _countof(cls) - 1, &name);
  if (SUCCEEDED(h))
    h = factory(name, &statics, &f);
  if (SUCCEEDED(h))
    h = CALL(f, 6, &listener);
  drop(f);
  freeStr(name);
  return h;
}
static void releaseOp(void) {
  drop(info);
  drop(op);
  op = info = NULL;
}
static void disconnectRT(void) {
  releaseOp();
  drop(listener);
  if (rt)
    endRT();
}
static ULONGLONG nowFile(void) {
  FILETIME t;
  GetSystemTimeAsFileTime(&t);
  return ((ULONGLONG)t.dwHighDateTime << 32) | t.dwLowDateTime;
}
static ULONGLONG since, started;
static struct Seen {
  UINT id;
  ULONGLONG date;
} seen[512];
static unsigned nextSeen, queries, wxCount, matched, hits;
static SYSTEMTIME lastHit;
static HRESULT health;
static BOOL fresh(UINT id, ULONGLONG date) {
  if (date <= since)
    return FALSE;
  for (int i = 0; i < 512; i++)
    if (seen[i].id == id && seen[i].date == date)
      return FALSE;
  seen[nextSeen++ % 512] = (struct Seen){id, date};
  return TRUE;
}
static BOOL marker(LPCWSTR s) {
  while (*s == L' ')
    s++;
  return !wcsncmp(s, L"[微信红包]", 6) || !wcsncmp(s, L"[红包]", 4);
}
static BOOL packet(LPCWSTR body) {
  if (marker(body))
    return TRUE;
  size_t n = wcscspn(body, L":：\r\n");
  return n > 0 && n <= 80 && (body[n] == L':' || body[n] == L'：') &&
         marker(body + n + 1);
}
static int groupIndex(LPCWSTR title) {
  for (int i = 0; i < 3; i++)
    if (groups[i][0] && !wcscmp(groups[i], title))
      return i;
  return -1;
}
static BOOL isWX(Obj u) {
  Obj app = NULL, display = NULL, name = NULL;
  BOOL ok = FALSE;
  if (SUCCEEDED(CALL(u, 7, &app)) && app && SUCCEEDED(CALL(app, 8, &display)) &&
      display && SUCCEEDED(CALL(display, 6, &name)) && name) {
    LPCWSTR s = rawStr(name, NULL);
    ok =
        !wcscmp(s, L"微信") || !wcsicmp(s, L"WeChat") || !wcsicmp(s, L"Weixin");
  }
  freeStr(name);
  drop(display);
  drop(app);
  return ok;
}
static void inspectToast(Obj u) {
  UINT id = 0, count = 0;
  ULONGLONG date = 0;
  if (FAILED(CALL(u, 9, &date)) || date <= since || FAILED(CALL(u, 8, &id)) ||
      !fresh(id, date) || !isWX(u))
    return;
  wxCount++;
  Obj note = NULL, visual = NULL, bindings = NULL;
  // IUserNotification.Notification -> INotification.Visual -> Bindings
  if (SUCCEEDED(CALL(u, 6, &note)) && note &&
      SUCCEEDED(CALL(note, 8, &visual)) && visual &&
      SUCCEEDED(CALL(visual, 8, &bindings)) && bindings &&
      SUCCEEDED(CALL(bindings, 7, &count))) {
    for (UINT j = 0; j < count; j++) {
      Obj b = NULL, lines = NULL;
      UINT len = 0;
      int g = -1;
      BOOL hit = FALSE;
      if (SUCCEEDED(CALL(bindings, 6, j, &b)) && b &&
          SUCCEEDED(CALL(b, 11, &lines)) && lines &&
          SUCCEEDED(CALL(lines, 7, &len))) {
        for (UINT i = 0; i < len; i++) {
          Obj line = NULL, str = NULL;
          if (SUCCEEDED(CALL(lines, 6, i, &line)) && line &&
              SUCCEEDED(CALL(line, 6, &str)) && str) {
            if (!i)
              g = groupIndex(rawStr(str, NULL));
            else if (g >= 0 && packet(rawStr(str, NULL)))
              hit = TRUE;
          }
          freeStr(str);
          drop(line);
          if (g < 0 || hit)
            break;
        }
      }
      drop(lines);
      drop(b);
      if (g >= 0) {
        matched++;
        if (hit) {
          hits++;
          GetLocalTime(&lastHit);
          notify(groups[g], FALSE);
        }
        break;
      }
    }
  }
  drop(bindings);
  drop(visual);
  drop(note);
}
// Poll without blocking the tray message loop. Never clear system
// notifications.
static HRESULT poll(void) {
  if (!listener)
    return health;
  int access = 0, status = 0;
  HRESULT h;
  if (!op) {
    h = CALL(listener, 7, &access);
    if (FAILED(h))
      return h;
    if (access != 1)
      return E_ACCESSDENIED;
    h = CALL(listener, 10, 1, &op);
    if (FAILED(h) || !op)
      return FAILED(h) ? h : E_FAIL;
    started = GetTickCount64();
    h = CALL(op, 0, &asyncInfo, &info);
    if (FAILED(h)) {
      releaseOp();
      return h;
    }
  }
  h = CALL(info, 7, &status);
  if (SUCCEEDED(h) && !status && GetTickCount64() - started < 5000)
    return S_FALSE;
  if (FAILED(h) || status != 1) {
    releaseOp();
    return FAILED(h) ? h : E_FAIL;
  }
  Obj list = NULL;
  UINT n = 0;
  h = CALL(op, 8, &list);
  if (SUCCEEDED(h) && list) {
    h = CALL(list, 7, &n);
    if (SUCCEEDED(h)) {
      queries++;
      for (UINT i = 0; i < n; i++) {
        Obj u = NULL;
        if (SUCCEEDED(CALL(list, 6, i, &u)) && u)
          inspectToast(u);
        drop(u);
      }
    }
  }
  drop(list);
  releaseOp();
  return h;
}
