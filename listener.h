#include <oleacc.h>
static HRESULT health = E_PENDING;
static unsigned queries, matched, hits, muted, markers, changes, rows;
static SYSTEMTIME lastHit;
static HWND wx;
static IAccessible *sessions;
static ULONGLONG retry;
static BOOL busy, probeOnly;
typedef struct {
  ULONGLONG fingerprint;
  BOOL found, packet, muted;
} Preview;
static Preview prior[3];
static BOOL primed;

static int groupIndex(LPCWSTR title) {
  for (int i = 0; i < 3; i++)
    if (*groups[i] && !wcscmp(title, groups[i]))
      return i;
  return -1;
}
static BOOL packet(LPCWSTR text) {
  // A group preview starts with the sender. Do not match ordinary mentions.
  size_t n = wcscspn(text, L":：\r\n");
  if (!n || n > 100 || (text[n] != L':' && text[n] != L'：'))
    return FALSE;
  text += n + 1;
  while (*text == ' ')
    text++;
  return !wcsncmp(text, L"[微信红包]", 6);
}
static int parseRow(LPCWSTR s, Preview *p) {
  LPCWSTR sep = wcschr(s, '\n');
  if (!sep || sep - s > 81)
    return -1;
  size_t n = sep - s;
  if (n && s[n - 1] == '\r')
    n--;
  if (!n || n > 80)
    return -1;
  wchar_t name[81];
  wmemcpy(name, s, n);
  name[n] = 0;
  int g = groupIndex(name);
  if (g < 0)
    return -1;
  LPCWSTR body = sep + 1;
  // Retain only a change token, never the preview, sender or message.
  ULONGLONG token = 14695981039346656037ULL;
  // Ignore trailing mute / pin flags. Include preview and its time line.
  int breaks = 0;
  for (LPCWSTR q = body; *q; q++) {
    if (*q == '\n' && ++breaks == 2)
      break;
    token = (token ^ *q) * 1099511628211ULL;
  }
  *p = (Preview){token, TRUE, packet(body), wcsstr(body, L"免打扰") != NULL};
  return g;
}
static BOOL currentMinute(LPCWSTR text) {
  SYSTEMTIME st;
  GetLocalTime(&st);
  wchar_t tm[10];
  swprintf(tm, 10, L"\n%02u:%02u", st.wHour, st.wMinute);
  return wcsstr(text, tm) != NULL;
}
static BOOL advance(int g, Preview p, BOOL recent) {
  Preview old = prior[g];
  prior[g] = p;
  if (!primed || old.fingerprint == p.fingerprint)
    return FALSE;
  if (old.found)
    changes++;
  return p.packet && (old.found || recent);
}
static void applyPreview(int g, Preview p, BOOL recent) {
  if (advance(g, p, recent)) {
    hits++;
    GetLocalTime(&lastHit);
    if (!probeOnly)
      notify(groups[g], testing);
  }
}
static VARIANT selfID(void) {
  VARIANT v;
  VariantInit(&v);
  v.vt = VT_I4;
  return v;
}
static void releaseList(void) {
  if (sessions)
    IAccessible_Release(sessions);
  sessions = NULL;
}
static void resetMonitor(void) {
  ZeroMemory(prior, sizeof(prior));
  primed = FALSE;
  retry = 0;
}
static BOOL CALLBACK locate(HWND h, LPARAM unused) {
  WCHAR title[32];
  GetWindowTextW(h, title, 32);
  if (wcscmp(title, L"微信") && wcscmp(title, L"WeChat"))
    return TRUE;
  DWORD pid;
  GetWindowThreadProcessId(h, &pid);
  HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!p)
    return TRUE;
  wchar_t path[MAX_PATH];
  DWORD n = MAX_PATH;
  BOOL ok = QueryFullProcessImageNameW(p, 0, path, &n);
  CloseHandle(p);
  if (!ok || !wcsrchr(path, 92) ||
      _wcsicmp(wcsrchr(path, 92) + 1, L"Weixin.exe"))
    return TRUE;
  if (!FindWindowExW(h, NULL, L"MMUIRenderSubWindowHW", NULL))
    return TRUE;
  wx = h;
  return FALSE;
}
static LONG roleOf(IAccessible *a, VARIANT id) {
  VARIANT r;
  VariantInit(&r);
  LONG role = 0;
  if (SUCCEEDED(IAccessible_get_accRole(a, id, &r)) && r.vt == VT_I4)
    role = r.lVal;
  VariantClear(&r);
  return role;
}
// Only walk the tree on attachment. Skip message histories and unrelated lists.
static void findSessions(IAccessible *a, int depth, int *budget) {
  if (depth > 36 || --*budget < 0)
    return;
  VARIANT id = selfID();
  LONG role = roleOf(a, id);
  if (role == ROLE_SYSTEM_LIST) {
    BSTR name = NULL;
    if (SUCCEEDED(IAccessible_get_accName(a, id, &name)) && name &&
        (!wcscmp(name, L"会话") || !wcscmp(name, L"会话列表"))) {
      sessions = a;
      IAccessible_AddRef(a);
    }
    SysFreeString(name);
    return;
  }
  if (role == ROLE_SYSTEM_LISTITEM || role == ROLE_SYSTEM_TEXT ||
      role == ROLE_SYSTEM_STATICTEXT)
    return;
  LONG count = 0;
  if (FAILED(IAccessible_get_accChildCount(a, &count)) || count <= 0)
    return;
  for (LONG j = 0; j < count && !sessions && *budget > 0; j += 16) {
    VARIANT chunk[16] = {0};
    LONG got = 0;
    if (FAILED(AccessibleChildren(a, j, min(count - j, 16), chunk, &got)) ||
        !got)
      break;
    for (LONG k = 0; k < got; k++) {
      IAccessible *b = NULL;
      if (!sessions && chunk[k].vt == VT_DISPATCH &&
          SUCCEEDED(IDispatch_QueryInterface(chunk[k].pdispVal,
                                             &IID_IAccessible, (void **)&b))) {
        findSessions(b, depth + 1, budget);
        IAccessible_Release(b);
      }
      VariantClear(&chunk[k]);
    }
  }
}
static BOOL attach(void) {
  if (sessions && IsWindow(wx))
    return TRUE;
  releaseList();
  wx = NULL;
  if (GetTickCount64() < retry)
    return FALSE;
  retry = GetTickCount64() + 3000;
  EnumWindows(locate, 0);
  if (!wx)
    return FALSE;
  IAccessible *root = NULL;
  if (FAILED(AccessibleObjectFromWindow(wx, OBJID_CLIENT, &IID_IAccessible,
                                        (void **)&root)))
    return FALSE;
  int budget = 800;
  findSessions(root, 0, &budget);
  IAccessible_Release(root);
  return sessions != NULL;
}
static HRESULT scanRows(LPCWSTR jump) {
  if (!attach())
    return E_FAIL;
  LONG count = 0;
  if (FAILED(IAccessible_get_accChildCount(sessions, &count)) || count < 1)
    return E_FAIL;
  Preview snapshot[3] = {0};
  BOOL recent[3] = {0};
  int found[3] = {0};
  IAccessible *target = NULL;
  int targets = 0;
  LONG total = 0;
  for (LONG j = 0; j < min(count, 128); j += 16) {
    VARIANT chunk[16] = {0};
    LONG got = 0;
    if (FAILED(
            AccessibleChildren(sessions, j, min(16, count - j), chunk, &got)) ||
        !got)
      break;
    for (LONG i = 0; i < got; i++) {
      IAccessible *item = NULL;
      if (chunk[i].vt == VT_DISPATCH &&
          SUCCEEDED(IDispatch_QueryInterface(
              chunk[i].pdispVal, &IID_IAccessible, (void **)&item))) {
        BSTR s = NULL;
        if (SUCCEEDED(IAccessible_get_accName(item, selfID(), &s)) && s) {
          total++;
          Preview p;
          int g = parseRow(s, &p);
          if (g >= 0) {
            found[g]++;
            snapshot[g] = p;
            recent[g] = currentMinute(s);
            if (jump && !wcscmp(groups[g], jump) &&
                roleOf(item, selfID()) == ROLE_SYSTEM_LISTITEM) {
              targets++;
              if (!target) {
                target = item;
                IAccessible_AddRef(target);
              }
            }
          }
        }
        SysFreeString(s);
        IAccessible_Release(item);
      }
      VariantClear(&chunk[i]);
    }
  }
  if (jump) {
    HRESULT hr = E_FAIL;
    if (targets == 1)
      hr = IAccessible_accDoDefaultAction(target, selfID());
    if (target)
      IAccessible_Release(target);
    return hr;
  }
  if (!total)
    return E_FAIL;
  rows = total;
  queries++;
  matched = markers = muted = 0;
  for (int g = 0; g < 3; g++)
    if (found[g] == 1) {
      Preview p = snapshot[g];
      matched++;
      markers += p.packet;
      muted += p.muted;
      applyPreview(g, p, recent[g]);
    }
  primed = TRUE;
  return S_OK;
}
static HRESULT poll(void) {
  if (busy)
    return health;
  busy = TRUE;
  HRESULT hr = scanRows(NULL);
  if (FAILED(hr)) {
    releaseList();
    matched = markers = muted = rows = 0;
  }
  busy = FALSE;
  return hr;
}
static void jumpTo(LPCWSTR group) {
  if (!IsWindow(wx))
    return;
  ShowWindowAsync(wx, SW_RESTORE);
  SetForegroundWindow(wx);
  if (!busy) {
    busy = TRUE;
    scanRows(group);
    busy = FALSE;
  }
}
