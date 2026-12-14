#include "platform/Win32DisplayScale.cpp"
#include "platform/Win32DisplayFont.cpp"
#include "context/Win32OwnedChildWindow.cpp"
#include "context/Win32RetirableContext.cpp"
#include "context/Win32AttributedTextContext.cpp"
#include "context/Win32TextContext.cpp"
#include "context/Win32RectSurfaceContext.cpp"
#include <algorithm>

namespace win32_host
{
  RECT paintClip = {0, 0, 100, 100};
  int failFontAllocations = 0, fontAllocations = 0, drawMeasures = 0;
  int styleReads = 0, fontReads = 0, positions = 0;
  bool refuseClientRect = false, refuseRelease = false, refuseSnapshot = false;
  HGDIOBJ restoreFont = 0;
  int refusedRestores = 0, restoreAttempts = 0, acquisitions = 0, releaseAttempts = 0, releases = 0;
  std::map<HDC, int> borrowedDCs;
  bool failDrawText = false;
  bool failDC = false, failMetrics = false, failConversion = false;
  std::vector<HWND> windows;
  WNDPROC attributedProc = 0, rectSurfaceProc = 0;
  std::vector<HBRUSH> fills;
} // namespace win32_host
namespace loka
{
  namespace testing
  {
    int captureAcquisitionFailures = 0, captureReleaseFailures = 0, cancelReleaseFailures = 0;
    void failCaptureAcquisitions(int count)
    {
      captureAcquisitionFailures = count;
    }
    void failCaptureReleases(int count)
    {
      captureReleaseFailures = count;
    }
    void failCancelReleases(int count)
    {
      cancelReleaseFailures = count;
    }
  } // namespace testing
} // namespace loka
namespace win32_host
{
  enum PressPhase
  {
    PRESS_SET_CAPTURE,
    PRESS_RELEASE_CAPTURE,
    PRESS_CLIENT_RECT,
    PRESS_GET_DC,
    PRESS_HIDE
  };
  struct PressHook
  {
    PressPhase phase;
    void (*call)(void *);
    void *data;
    PressHook()
        : phase(PRESS_SET_CAPTURE),
          call(0),
          data(0)
    {
    }
    void arm(PressPhase at, void (*callback)(void *), void *argument)
    {
      phase = at;
      call = callback;
      data = argument;
    }
    void run(PressPhase at)
    {
      if (!call || at != phase)
        return;
      void (*callback)(void *) = call;
      void *argument = data;
      call = 0;
      data = 0;
      callback(argument);
    }
  } pressHook;
  HWND captureOwner = 0;
  int coverQueries = 0;
  int captureGets = 0, captureSets = 0, captureReleases = 0, clientRectCalls = 0, dcCalls = 0;
  void modalCancel(HWND capturer)
  {
    SendMessageW(capturer, WM_CANCELMODE, 0, 0);
  }
  void menuCapture(HWND owner)
  {
    SetCapture(owner);
  }
} // namespace win32_host
HWND WindowFromPoint(POINT)
{
  ++win32_host::coverQueries;
  return 0;
}
HWND GetCapture()
{
  ++win32_host::captureGets;
  return win32_host::captureOwner;
}
HWND SetCapture(HWND hwnd)
{
  using namespace win32_host;
  ++captureSets;
  HWND previous = captureOwner;
  if (loka::testing::captureAcquisitionFailures > 0)
  {
    --loka::testing::captureAcquisitionFailures;
    return previous;
  }
  captureOwner = hwnd;
  if (previous)
    SendMessageW(previous, WM_CAPTURECHANGED, 0, reinterpret_cast<LPARAM>(hwnd));
  pressHook.run(PRESS_SET_CAPTURE);
  return previous;
}
BOOL ReleaseCapture()
{
  using namespace win32_host;
  ++captureReleases;
  if (loka::testing::captureReleaseFailures > 0)
  {
    --loka::testing::captureReleaseFailures;
    return FALSE;
  }
  HWND previous = captureOwner;
  captureOwner = 0;
  if (previous)
    SendMessageW(previous, WM_CAPTURECHANGED, 0, 0);
  pressHook.run(PRESS_RELEASE_CAPTURE);
  return TRUE;
}
// Deliberate platform-seam twin: keep this sequence in step with
// Win32ScenePlatformController::updateDisplayScale / ensureDisplayFont and
// applyDisplayFontToNativeSubtree in win32/src/Win32ScenePlatformController.cpp.
// Windows pins cover production ordering; this host pins context reactions.
namespace
{
  struct DisplayFontReplacement
  {
    const loka::win32::Win32DisplayFont &previous;
    const loka::win32::Win32DisplayFont &next;
  };

  BOOL CALLBACK ApplyDisplayFont(HWND hwnd, LPARAM fontValue)
  {
    const DisplayFontReplacement &fonts = *reinterpret_cast<const DisplayFontReplacement *>(fontValue);
    Win32TextContext *text = Win32TextContext::fromWindow(hwnd);
    loka::app::TextStyle style;
    HFONT applied;
    if (text && text->queryFontStyle(style))
    {
      const loka::win32::Win32FontResolution &font = fonts.next.find(style);
      bool on = false;
      applied = font.font() ? font.font() : fonts.next.get(style.queryUnderline(on) && on);
    }
    else
    {
      const HFONT previous = reinterpret_cast<HFONT>(SendMessageW(hwnd, WM_GETFONT, 0, 0));
      applied = fonts.previous.replacementFor(previous, fonts.next);
    }
    // This host has no EDIT contexts; the Windows pins cover that intent branch.
    SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(applied), TRUE);
    return TRUE;
  }

} // namespace

void Win32ScenePlatformController::updateDisplayScale(const loka::win32::Win32DisplayScale &displayScale)
{
  this->displayScale_ = loka::win32::Win32DisplayScale(displayScale.dpi(), this->railMetrics_);
  this->textEnvironment_.changed();
  this->ensureDisplayFont();
}

void Win32ScenePlatformController::ensureDisplayFont()
{
  if (this->displayFont_.matches(this->displayScale_))
  {
    return;
  }
  loka::win32::Win32DisplayFont replacement;
  if (replacement.create(this->displayScale_))
  {
    this->textEnvironment_.changed();
    this->applyDisplayFontToNativeSubtree(replacement);
    this->displayFont_.swap(replacement);
  }
}

void Win32ScenePlatformController::applyDisplayFontToNativeSubtree(const loka::win32::Win32DisplayFont &replacement)
{
  if (!this->rootHwnd_ || !replacement.get())
  {
    return;
  }
  const DisplayFontReplacement fonts = {this->displayFont_, replacement};
  EnumChildWindows(this->rootHwnd_, &ApplyDisplayFont, reinterpret_cast<LPARAM>(&fonts));
}

HDC GetDC(HWND h)
{
  ++win32_host::dcCalls;
  win32_host::pressHook.run(win32_host::PRESS_GET_DC);
  if (win32_host::failDC || !h)
    return 0;
  ++win32_host::acquisitions;
  ++win32_host::borrowedDCs[&h->dc];
  return &h->dc;
}
int ReleaseDC(HWND, HDC dc)
{
  ++win32_host::releaseAttempts;
  if (win32_host::refuseRelease)
    return 0;
  LOKA_VERIFY(win32_host::borrowedDCs[dc] > 0);
  --win32_host::borrowedDCs[dc];
  ++win32_host::releases;
  return 1;
}
LONG_PTR GetWindowLongPtrW(HWND h, int key)
{
  if (key == GWL_STYLE)
  {
    ++win32_host::styleReads;
    return h->style;
  }
  return h->data;
}
LONG_PTR SetWindowLongPtrW(HWND h, int key, LONG_PTR value)
{
  LONG_PTR &dest = key == GWL_STYLE ? h->style : h->data;
  LONG_PTR old = dest;
  dest = value;
  return old;
}
LRESULT SendMessageW(HWND h, UINT message, WPARAM w, LPARAM l)
{
  if (message == WM_GETFONT)
  {
    ++win32_host::fontReads;
    return reinterpret_cast<LRESULT>(h->dc.font);
  }
  if (message == WM_SETFONT)
    h->dc.font = reinterpret_cast<HFONT>(w);
  return h->proc ? h->proc(h, message, w, l) : 0;
}
BOOL GetClientRect(HWND h, RECT *r)
{
  ++win32_host::clientRectCalls;
  win32_host::pressHook.run(win32_host::PRESS_CLIENT_RECT);
  if (win32_host::refuseClientRect)
  {
    // Refusal still writes a defined (empty) rect: callers that ignore the
    // result (Win32RectSurfaceContext.cpp WM_PAINT) must not read garbage.
    r->left = r->top = r->right = r->bottom = 0;
    return FALSE;
  }
  *r = h->rect;
  r->right -= r->left;
  r->bottom -= r->top;
  r->left = r->top = 0;
  return TRUE;
}
BOOL GetWindowRect(HWND h, RECT *r)
{
  *r = h->rect;
  return TRUE;
}
BOOL IsRectEmpty(const RECT *r)
{
  return r->right <= r->left || r->bottom <= r->top;
}
namespace win32_host
{
  bool refuseProperty = false;
  int colorInvalidations = 0;
  std::vector<DirtySubtree> dirtySubtrees;
} // namespace win32_host
BOOL InvalidateRect(HWND, const RECT *, BOOL)
{
  ++win32_host::colorInvalidations;
  return TRUE;
}
BOOL ShowWindow(HWND, int command)
{
  if (command == SW_HIDE)
    win32_host::pressHook.run(win32_host::PRESS_HIDE);
  return TRUE;
}
HINSTANCE GetModuleHandleW(LPCWSTR)
{
  return 0;
}
HCURSOR LoadCursorW(HINSTANCE, LPCWSTR)
{
  return 0;
}
int RegisterClassW(const WNDCLASSW *wc)
{
  if (std::wcscmp(wc->lpszClassName, L"LOKA_RECT_SURFACE") == 0)
    win32_host::rectSurfaceProc = wc->lpfnWndProc;
  else
    win32_host::attributedProc = wc->lpfnWndProc;
  return 1;
}
LRESULT DefWindowProcW(HWND hwnd, UINT message, WPARAM, LPARAM)
{
  if (message == WM_CANCELMODE && GetCapture() == hwnd)
  {
    if (loka::testing::cancelReleaseFailures > 0)
      --loka::testing::cancelReleaseFailures;
    else
      ReleaseCapture();
  }
  return 0;
}
HDC BeginPaint(HWND h, PAINTSTRUCT *)
{
  return &h->dc;
}
BOOL EndPaint(HWND, const PAINTSTRUCT *)
{
  return TRUE;
}
int GetClipBox(HDC, RECT *r)
{
  *r = win32_host::paintClip;
  return SIMPLEREGION;
}
BOOL EqualRect(const RECT *a, const RECT *b)
{
  return std::memcmp(a, b, sizeof(*a)) == 0;
}
int FillRect(HDC, const RECT *, HBRUSH brush)
{
  win32_host::fills.push_back(brush);
  return 1;
}
HGDIOBJ GetStockObject(int index)
{
  return reinterpret_cast<HGDIOBJ>(static_cast<intptr_t>(index + 1));
}
HBRUSH GetSysColorBrush(int index)
{
  return reinterpret_cast<HBRUSH>(static_cast<intptr_t>(index + 100));
}
// Exercise the real RectSurface direct-target fallback; native buffering and
// pixels remain VM pins. These deliberately refuse allocation, not paint.
HDC CreateCompatibleDC(HDC source)
{
  if (source)
    return 0; // RectSurface buffering remains deliberately refused.
  static HostFont stock = {10, 2, 1, 4};
  HostDC *dc = new HostDC();
  dc->font = &stock;
  return dc;
}
HBITMAP CreateCompatibleBitmap(HDC, int, int) { return 0; }
BOOL DeleteDC(HDC dc)
{
  delete dc;
  return TRUE;
}
// This host does not model installed faces: all mono candidates decline.
// Real realization, pitch and advance are Windows-only contract pins.
int GetTextFaceW(HDC, int, wchar_t *)
{
  return 0;
}
BOOL GetCharWidth32W(HDC, UINT, UINT, int *)
{
  return FALSE;
}
wchar_t *lstrcpynW(wchar_t *out, const wchar_t *text, int count)
{
  std::wcsncpy(out, text, count - 1);
  out[count - 1] = 0;
  return out;
}
int lstrcmpiW(const wchar_t *left, const wchar_t *right)
{
  return std::wcscmp(left, right);
}
BOOL BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD)
{
  LOKA_VERIFY(false && "buffered drawing is outside this host fixture");
  return FALSE;
}
int DrawTextW(HDC dc, LPCWSTR text, int, RECT *r, UINT flags)
{
  ++win32_host::drawMeasures;
  if (win32_host::failDrawText || win32_host::failMeasure)
    return 0;
  int width = static_cast<int>(std::wcslen(text)) * dc->font->advance;
  int lines = 1;
  if ((flags & DT_WORDBREAK) && r->right > 0)
    lines = (width + r->right - 1) / r->right;
  else
    for (const wchar_t *unit = text; *unit; ++unit)
      if (*unit == L'\n')
        ++lines;
  r->bottom = (lines ? lines : 1) * (dc->font->ascent + dc->font->descent + dc->font->leading);
  return r->bottom;
}
int GetWindowTextLengthW(HWND h)
{
  return static_cast<int>(h->text.size());
}
int GetWindowTextW(HWND h, wchar_t *out, int count)
{
  const int length = std::min(count - 1, static_cast<int>(h->text.size()));
  std::wmemcpy(out, h->text.c_str(), length);
  out[length] = 0;
  return length;
}
BOOL SetWindowTextW(HWND h, LPCWSTR text)
{
  h->text = text;
  return TRUE;
}
HWND GetParent(HWND h)
{
  return h->parent;
}
int MapWindowPoints(HWND, HWND, POINT *, UINT)
{
  return 0;
}
BOOL EnumChildWindows(HWND root, BOOL (*callback)(HWND, LPARAM), LPARAM value)
{
  for (std::size_t i = 0; i < win32_host::windows.size(); ++i)
    if (win32_host::windows[i]->parent == root)
      callback(win32_host::windows[i], value);
  return TRUE;
}
HMODULE LoadLibraryExW(LPCWSTR, void *, DWORD)
{
  return 0;
}
BOOL FreeLibrary(HMODULE)
{
  return TRUE;
}
FARPROC GetProcAddress(HMODULE, const char *)
{
  return 0;
}
HMONITOR MonitorFromWindow(HWND, DWORD)
{
  return 0;
}
int GetDeviceCaps(HDC, int)
{
  return 96;
}
int GetSystemMetrics(int index)
{
  // The classic 96 dpi scroll bar thickness; the host asks for nothing else.
  return index == SM_CYHSCROLL ? 17 : 0;
}
int MulDiv(int value, int numerator, int denominator)
{
  const int product = value * numerator;
  return (product >= 0 ? product + denominator / 2 : product - denominator / 2) / denominator;
}
BOOL AdjustWindowRectEx(RECT *, DWORD, BOOL, DWORD)
{
  return TRUE;
}
BOOL SystemParametersInfoW(UINT, UINT, PVOID out, UINT)
{
  NONCLIENTMETRICSW *metrics = static_cast<NONCLIENTMETRICSW *>(out);
  metrics->lfMessageFont.lfHeight = -12;
  return TRUE;
}
HFONT CreateFontIndirectW(const LOGFONTW *font)
{
  ++win32_host::fontAllocations;
  if (win32_host::failFontAllocations > 0)
  {
    --win32_host::failFontAllocations;
    return 0;
  }
  HostFont *result = new HostFont;
  result->ascent = std::abs(font->lfHeight);
  result->descent = 2;
  result->leading = 1;
  result->advance = std::max(1, result->ascent / 3);
  return result;
}
BOOL DeleteObject(HGDIOBJ object)
{
  delete static_cast<HFONT>(object);
  return TRUE;
}
void Win32ScenePlatformController::positionNativeWindow(HWND h, const loka::win32::NativeRect &r)
{
  ++win32_host::positions;
  h->rect = r.r;
}
HWND Win32ScenePlatformController::createNativeChildWindow(DWORD,
                                                           LPCWSTR name,
                                                           LPCWSTR,
                                                           DWORD style,
                                                           const loka::win32::NativeRect &rect,
                                                           HWND parent,
                                                           HMENU,
                                                           HINSTANCE,
                                                           void *parameter)
{
  HWND h = new HostWindow;
  h->rect = rect.r;
  h->dc.font = this->displayFont();
  h->dc.alignment = 0;
  h->dc.background = 0;
  h->dc.textColor = 0;
  h->data = 0;
  h->style = style;
  h->parent = parent;
  h->proc = std::wcscmp(name, L"STATIC") == 0 ? 0 :
      (std::wcscmp(name, L"LOKA_RECT_SURFACE") == 0 ? win32_host::rectSurfaceProc : win32_host::attributedProc);
  win32_host::windows.push_back(h);
  if (h->proc)
  {
    CREATESTRUCTW create = {parameter};
    h->proc(h, WM_NCCREATE, 0, reinterpret_cast<LPARAM>(&create));
  }
  return h;
}
void Win32ScenePlatformController::queueNativeRetirement(HWND h)
{
  if (win32_host::captureOwner == h)
    win32_host::captureOwner = 0;
  win32_host::windows.erase(std::find(win32_host::windows.begin(), win32_host::windows.end(), h));
  LOKA_VERIFY(GetPropW(h, L"Loka.Text.Color") == 0);
  LOKA_VERIFY(GetPropW(h, L"Loka.TextContext") == 0);
  delete h;
}
namespace loka
{
  namespace win32
  {
    bool MaterializeWideString(const loka::core::String &value, std::wstring &out)
    {
      if (win32_host::failConversion)
        return false;
      const loka::core::StringBuffer buffer = value.bufferWithEncoding(loka::core::StringEncodingUtf16);
      out.clear();
      for (std::size_t i = 0; i < buffer.length(); ++i)
        out.push_back(static_cast<wchar_t>(buffer.characterAt(i)));
      return true;
    }
  } // namespace win32
} // namespace loka

BOOL SetPropW(HWND hwnd, LPCWSTR name, void *value)
{
  if (win32_host::refuseProperty)
    return FALSE;
  hwnd->properties[name] = value;
  return TRUE;
}
void *GetPropW(HWND hwnd, LPCWSTR name)
{
  return hwnd ? hwnd->properties[name] : 0;
}
void *RemovePropW(HWND hwnd, LPCWSTR name)
{
  void *old = GetPropW(hwnd, name);
  if (hwnd)
    hwnd->properties.erase(name);
  return old;
}
COLORREF GetTextColor(HDC dc)
{
  return dc->textColor;
}

void Win32ScenePlatformController::raiseNativeWindow(HWND) {}
