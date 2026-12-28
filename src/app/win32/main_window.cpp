#include "app/win32/main_window.hpp"

#include <dlgs.h>
#include <dwmapi.h>
#include <imm.h>
#include <shellapi.h>
#include <shlobj.h>
#include <uxtheme.h>
#include <windowsx.h>

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <future>
#include <sstream>
#include <vector>

#include "app/win32/local_image.hpp"
#include "app/win32/places.hpp"
#include "app/win32/resource.h"
#include "app/win32/version.h"
#include "buffer/piece_tree.hpp"
#include "editor/document_source.hpp"
#include "editor/image_store.hpp"
#include "editor/line_text.hpp"
#include "platform/platform.hpp"
#include "platform/win32/win_path.hpp"

namespace markdow::app {

namespace {

// Self-test: end whatever menu loop is running 300 ms from now (the loops are modal).
void end_menu_soon() {
  ::SetTimer(nullptr, 0, 300, [](HWND, UINT, UINT_PTR id, DWORD) {
    ::KillTimer(nullptr, id);
    ::EndMenu();
  });
}

// Self-test: choose this family in the font dialog that opens next, and nothing else. A dialog that then stays, or asks
// something, is cancelled.
std::wstring dialog_family;
std::string dialog_answer;  // empty: it closed at once
void use_font_dialog_soon() {
  dialog_answer = "never opened";
  static int step, waited;
  step = waited = 0;
  ::SetTimer(nullptr, 0, 300, [](HWND, UINT, UINT_PTR id, DWORD) {
    struct { HWND dialog = nullptr, other = nullptr; } open;
    ::EnumThreadWindows(::GetCurrentThreadId(), [](HWND h, LPARAM found) -> BOOL {
      wchar_t name[16] = {};
      ::GetClassNameW(h, name, 16);
      if (::IsWindowVisible(h) && std::wstring_view(name) == L"#32770")
        (::GetDlgItem(h, cmb1) ? reinterpret_cast<decltype(open)*>(found)->dialog : reinterpret_cast<decltype(open)*>(found)->other) = h;
      return TRUE;
    }, reinterpret_cast<LPARAM>(&open));
    const auto [dialog, other] = open;
    if (!dialog && step == 0 && ++waited < 50) return;  // it may take its time to open, up to 15 s
    if (!dialog || step == 2) {
      ::KillTimer(nullptr, id);
    } else if (step == 0) {
      ++step;
      const auto at = ::SendDlgItemMessageW(dialog, cmb1, CB_SELECTSTRING, WPARAM(-1), reinterpret_cast<LPARAM>(dialog_family.c_str()));
      ::SendMessageW(dialog, WM_COMMAND, MAKEWPARAM(cmb1, CBN_SELCHANGE), reinterpret_cast<LPARAM>(::GetDlgItem(dialog, cmb1)));
      dialog_answer = at == CB_ERR ? "no such font in the list" : "";
      ::PostMessageW(dialog, WM_COMMAND, IDOK, 0);
    } else {
      ++step;
      dialog_answer = other ? "it asks something" : "it stays open";
      if (other) ::PostMessageW(other, WM_CLOSE, 0, 0);
      ::PostMessageW(dialog, WM_COMMAND, IDCANCEL, 0);
    }
  });
}

constexpr UINT_PTR kOpenTimer = 2;
constexpr UINT_PTR kTaskTimer = 1;
constexpr UINT_PTR kStyleTimer = 3;
constexpr UINT_PTR kDraftTimer = 4;
constexpr uint64_t kSaveBehindBytes = 16ull << 20;  // this and more, with the extra data of the file, is saved with progress, and can be cancelled
constexpr uint64_t kDraftBehindBytes = 8ull << 20;  // the first draft of a larger text is written in the background
constexpr UINT kStyleDelayMs = 150;
constexpr uint64_t kFindSnapshotBytes = 72ull << 20;
constexpr const wchar_t* kClass = kWindowClass;
constexpr UINT kOpenExpected = WM_APP + 1, kShowUp = WM_APP + 2, kDraftDone = WM_APP + 3, kCheckDisk = WM_APP + 4;
constexpr wchar_t kAppName[] = L"markdow";

std::string to_utf8(const std::wstring& w) {
  return encode_utf8(std::u16string_view(reinterpret_cast<const char16_t*>(w.data()), w.size()));
}
std::wstring to_wide(std::string_view s) {
  const LineText t = decode_line(s);
  return std::wstring(reinterpret_cast<const wchar_t*>(t.text.data()), t.text.size());
}
std::wstring file_name(const std::wstring& path) {
  const auto slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? path : path.substr(slash + 1);
}

std::wstring plain_path(const std::wstring& path) {  // absolute, and without the prefix for long ones
  auto name = platform::win32::to_win_path(to_utf8(path));
  if (name.starts_with(L"\\\\?\\UNC\\")) return L"\\\\" + name.substr(8);
  if (name.starts_with(L"\\\\?\\")) return name.substr(4);
  return name;
}

bool same_path(const std::wstring& a, const std::wstring& b) {
  return ::CompareStringOrdinal(plain_path(a).c_str(), -1, plain_path(b).c_str(), -1, TRUE) == CSTR_EQUAL;
}

HMENU build_menu() {
  HMENU bar = ::CreateMenu();
  HMENU file = ::CreatePopupMenu();
  ::AppendMenuW(file, MF_STRING, ID_FILE_NEW, L"新建(&N)\tCtrl+N");
  ::AppendMenuW(file, MF_STRING, ID_FILE_OPEN, L"打开(&O)…\tCtrl+O");
  ::AppendMenuW(file, MF_STRING, ID_FILE_RECOVER, L"恢复本地草稿(&R)…");
  ::AppendMenuW(file, MF_STRING, ID_FILE_SAVE, L"保存(&S)\tCtrl+S");
  ::AppendMenuW(file, MF_STRING, ID_FILE_SAVE_AS, L"另存为(&A)…\tCtrl+Shift+S");
  ::AppendMenuW(file, MF_STRING, ID_FILE_FORGET, L"清除位置记录(&C)");
  ::AppendMenuW(file, MF_SEPARATOR, 0, nullptr);
  ::AppendMenuW(file, MF_STRING, ID_FILE_EXIT, L"退出(&X)\tAlt+F4");
  HMENU edit = ::CreatePopupMenu();
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_UNDO, L"撤销(&U)\tCtrl+Z");
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_REDO, L"重做(&R)\tCtrl+Y");
  ::AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_CUT, L"剪切(&T)\tCtrl+X");
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_COPY, L"复制(&C)\tCtrl+C");
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_PASTE, L"粘贴(&P)\tCtrl+V");
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_SELECT_ALL, L"全选(&A)\tCtrl+A");
  ::AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_CODE_BLOCK, L"插入代码块(&K)\tCtrl+Shift+K");
  ::AppendMenuW(edit, MF_SEPARATOR, 0, nullptr);
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_FIND, L"查找(&F)…\tCtrl+F");
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_REPLACE, L"替换(&H)…\tCtrl+H");
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_FIND_NEXT, L"查找下一个(&N)\tF3");
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_FIND_PREV, L"查找上一个(&V)\tShift+F3");
  ::AppendMenuW(edit, MF_STRING, ID_EDIT_GOTO, L"转到行(&G)…\tCtrl+G");
  HMENU view = ::CreatePopupMenu();
  ::AppendMenuW(view, MF_STRING, ID_VIEW_READING, L"阅读模式(&M)\tCtrl+/");
  ::AppendMenuW(view, MF_STRING, ID_VIEW_OUTLINE, L"大纲(&L)…\tCtrl+Shift+O");
  ::AppendMenuW(view, MF_STRING, ID_VIEW_STATS, L"文档统计(&U)…");
  ::AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
  ::AppendMenuW(view, MF_STRING | MF_CHECKED, ID_VIEW_WRAP, L"自动换行(&W)");
  ::AppendMenuW(view, MF_STRING | MF_CHECKED, ID_VIEW_NUMBERS, L"行号(&N)");
  HMENU theme = ::CreatePopupMenu();
  ::AppendMenuW(theme, MF_STRING, ID_VIEW_THEME_SYSTEM, L"跟随系统(&S)");
  ::AppendMenuW(theme, MF_STRING, ID_VIEW_THEME_LIGHT, L"浅色(&L)");
  ::AppendMenuW(theme, MF_STRING, ID_VIEW_THEME_DARK, L"深色(&D)");
  ::AppendMenuW(view, MF_POPUP, reinterpret_cast<UINT_PTR>(theme), L"主题(&T)");
  HMENU spacing = ::CreatePopupMenu(), width = ::CreatePopupMenu();
  const wchar_t* const spacings[] = {L"100%(&1)", L"125%(&2)", L"150%(&3)", L"200%(&4)"};
  const wchar_t* const widths[] = {L"不限(&0)", L"60 个字符(&6)", L"80 个字符(&8)", L"100 个字符(&1)"};
  for (UINT i = 0; i < 4; ++i) {
    ::AppendMenuW(spacing, MF_STRING, ID_VIEW_SPACING + i, spacings[i]);
    ::AppendMenuW(width, MF_STRING, ID_VIEW_WIDTH + i, widths[i]);
  }
  ::AppendMenuW(view, MF_POPUP, reinterpret_cast<UINT_PTR>(spacing), L"行距(&P)");
  ::AppendMenuW(view, MF_POPUP, reinterpret_cast<UINT_PTR>(width), L"阅读宽度(&D)");
  ::AppendMenuW(view, MF_STRING, ID_VIEW_SOURCE_FONT, L"源码字体(&C)…");
  ::AppendMenuW(view, MF_STRING, ID_VIEW_READING_FONT, L"阅读字体(&B)…");
  ::AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
  ::AppendMenuW(view, MF_STRING, ID_VIEW_ZOOM_IN, L"放大(&I)\tCtrl+滚轮");
  ::AppendMenuW(view, MF_STRING, ID_VIEW_ZOOM_OUT, L"缩小(&O)\tCtrl+滚轮");
  ::AppendMenuW(view, MF_STRING, ID_VIEW_ZOOM_RESET, L"默认大小(&R)\tCtrl+0");
  ::AppendMenuW(view, MF_SEPARATOR, 0, nullptr);
  ::AppendMenuW(view, MF_STRING, ID_VIEW_DEFAULTS, L"恢复默认设置(&F)");
  HMENU help = ::CreatePopupMenu();
  ::AppendMenuW(help, MF_STRING, ID_HELP_ABOUT, L"关于 markdow(&A)");
  ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(file), L"文件(&F)");
  ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(edit), L"编辑(&E)");
  ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(view), L"视图(&V)");
  ::AppendMenuW(bar, MF_POPUP, reinterpret_cast<UINT_PTR>(help), L"帮助(&H)");
  return bar;
}

HACCEL build_accelerators() {
  // ADR-0004 §5 shortcut list (Windows standard keys only).
  ACCEL a[] = {
      {FVIRTKEY | FCONTROL, 'N', ID_FILE_NEW},
      {FVIRTKEY | FCONTROL, 'O', ID_FILE_OPEN},
      {FVIRTKEY | FCONTROL, 'S', ID_FILE_SAVE},
      {FVIRTKEY | FCONTROL | FSHIFT, 'S', ID_FILE_SAVE_AS},
      {FVIRTKEY | FCONTROL, 'Z', ID_EDIT_UNDO},
      {FVIRTKEY | FCONTROL, 'Y', ID_EDIT_REDO},
      {FVIRTKEY | FCONTROL | FSHIFT, 'Z', ID_EDIT_REDO},
      {FVIRTKEY | FCONTROL, 'X', ID_EDIT_CUT},
      {FVIRTKEY | FCONTROL, 'C', ID_EDIT_COPY},
      {FVIRTKEY | FCONTROL, 'V', ID_EDIT_PASTE},
      {FVIRTKEY | FCONTROL, 'A', ID_EDIT_SELECT_ALL},
      {FVIRTKEY | FCONTROL, 'F', ID_EDIT_FIND},
      {FVIRTKEY | FCONTROL, 'H', ID_EDIT_REPLACE},
      {FVIRTKEY, VK_F3, ID_EDIT_FIND_NEXT},
      {FVIRTKEY | FSHIFT, VK_F3, ID_EDIT_FIND_PREV},
      {FVIRTKEY | FCONTROL, 'G', ID_EDIT_GOTO},
      {FVIRTKEY | FCONTROL | FSHIFT, 'K', ID_EDIT_CODE_BLOCK},
      {FVIRTKEY | FCONTROL, '0', ID_VIEW_ZOOM_RESET},
      {FVIRTKEY | FCONTROL, VK_OEM_2, ID_VIEW_READING},
      {FVIRTKEY | FCONTROL | FSHIFT, 'O', ID_VIEW_OUTLINE},
      {FVIRTKEY | FCONTROL, VK_DIVIDE, ID_VIEW_READING},
      {FVIRTKEY | FCONTROL, VK_NUMPAD0, ID_VIEW_ZOOM_RESET},
  };
  return ::CreateAcceleratorTableW(a, static_cast<int>(std::size(a)));
}

// ---- "Go to line" dialog from an in-memory template (no .rc dialog resources needed) ----------

struct GotoState {
  uint64_t current;
  uint64_t max;
  uint64_t result = 0;
};

INT_PTR CALLBACK goto_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  auto* st = reinterpret_cast<GotoState*>(::GetWindowLongPtrW(h, DWLP_USER));
  switch (m) {
    case WM_INITDIALOG: {
      ::SetWindowLongPtrW(h, DWLP_USER, l);
      st = reinterpret_cast<GotoState*>(l);
      wchar_t buf[64];
      std::swprintf(buf, 64, L"行号（1 - %llu）：", static_cast<unsigned long long>(st->max));
      ::SetDlgItemTextW(h, 100, buf);
      std::swprintf(buf, 64, L"%llu", static_cast<unsigned long long>(st->current));
      ::SetDlgItemTextW(h, 101, buf);
      ::SendDlgItemMessageW(h, 101, EM_SETSEL, 0, -1);
      return TRUE;
    }
    case WM_COMMAND:
      if (LOWORD(w) == IDOK) {
        wchar_t buf[64] = {};
        ::GetDlgItemTextW(h, 101, buf, 64);
        st->result = std::wcstoull(buf, nullptr, 10);
        ::EndDialog(h, IDOK);
        return TRUE;
      }
      if (LOWORD(w) == IDCANCEL) {
        ::EndDialog(h, IDCANCEL);
        return TRUE;
      }
      break;
  }
  return FALSE;
}

// ---- Outline dialog (MKD-73c) ------------------------------------------------------------------

struct OutlineState {
  const std::vector<std::wstring>& rows;
  int selected;                 // in: the current heading; out: the chosen one
  const std::string* keys;      // self-test: what to post to the list, or null
  std::string* shown;           // self-test: receives the rows, "*" before the selected one
};
constexpr int kOutlineList = 100;

// Self-test: read the real list back, then post input to it, so the dialog's own message loop handles it.
void drive_outline(HWND h, const OutlineState& st) {
  const HWND list = ::GetDlgItem(h, kOutlineList);
  const LRESULT count = ::SendMessageW(list, LB_GETCOUNT, 0, 0), selected = ::SendMessageW(list, LB_GETCURSEL, 0, 0);
  for (LRESULT i = 0; i < count; ++i) {
    std::wstring row(static_cast<size_t>(::SendMessageW(list, LB_GETTEXTLEN, i, 0)) + 1, L'\0');
    row.resize(static_cast<size_t>(::SendMessageW(list, LB_GETTEXT, i, reinterpret_cast<LPARAM>(row.data()))));
    *st.shown += (i ? "|" : "") + std::string(i == selected ? "*" : "") + encode_utf8(reinterpret_cast<const char16_t*>(row.c_str()));
  }
  ::SetTimer(h, 1, 3000, nullptr);  // input that does not close it must not hang the self-test
  std::istringstream in(*st.keys);
  for (std::string k; in >> k;) {
    if (k == "button") {
      ::PostMessageW(::GetDlgItem(h, IDOK), BM_CLICK, 0, 0);
    } else if (k.starts_with("double-click:")) {
      RECT rc{};
      ::SendMessageW(list, LB_GETITEMRECT, static_cast<WPARAM>(std::stoi(k.substr(13))), reinterpret_cast<LPARAM>(&rc));
      const LPARAM at = MAKELPARAM(rc.left + 20, (rc.top + rc.bottom) / 2);
      for (const UINT m : {WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK, WM_LBUTTONUP})
        ::PostMessageW(list, m, m == WM_LBUTTONUP ? 0 : MK_LBUTTON, at);
    } else {
      const WPARAM vk = k == "up" ? VK_UP : k == "down" ? VK_DOWN : k == "return" ? VK_RETURN : VK_ESCAPE;
      ::PostMessageW(list, WM_KEYDOWN, vk, 1);
    }
  }
}

INT_PTR CALLBACK outline_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  auto* st = reinterpret_cast<OutlineState*>(::GetWindowLongPtrW(h, DWLP_USER));
  switch (m) {
    case WM_INITDIALOG: {
      ::SetWindowLongPtrW(h, DWLP_USER, l);
      st = reinterpret_cast<OutlineState*>(l);
      const HWND list = ::GetDlgItem(h, kOutlineList);
      ::SendMessageW(list, WM_SETREDRAW, FALSE, 0);
      for (const auto& row : st->rows)
        if (::SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(row.c_str())) < 0) {
          ::EndDialog(h, -1);  // a partial list must not pass for the whole outline
          return TRUE;
        }
      ::SendMessageW(list, WM_SETREDRAW, TRUE, 0);
      ::SendMessageW(list, LB_SETCURSEL, static_cast<WPARAM>(st->selected), 0);
      ::SetFocus(list);
      if (st->keys) drive_outline(h, *st);
      return FALSE;  // the focus is set
    }
    case WM_TIMER:
      *st->shown += "|timeout";
      ::EndDialog(h, IDCANCEL);
      return TRUE;
    case WM_COMMAND:
      if (LOWORD(w) == IDOK || (LOWORD(w) == kOutlineList && HIWORD(w) == LBN_DBLCLK)) {
        st->selected = static_cast<int>(::SendDlgItemMessageW(h, kOutlineList, LB_GETCURSEL, 0, 0));
        ::EndDialog(h, st->selected >= 0 ? IDOK : IDCANCEL);
        return TRUE;
      }
      if (LOWORD(w) == IDCANCEL) {
        ::EndDialog(h, IDCANCEL);
        return TRUE;
      }
      break;
  }
  return FALSE;
}

struct DlgBuilder {
  std::vector<WORD> v;
  void align() {
    if (v.size() % 2) v.push_back(0);
  }
  void dword(DWORD d) {
    v.push_back(LOWORD(d));
    v.push_back(HIWORD(d));
  }
  void str(const wchar_t* s) {
    while (*s) v.push_back(static_cast<WORD>(*s++));
    v.push_back(0);
  }
  void item(DWORD style, short x, short y, short cx, short cy, WORD id, WORD cls, const wchar_t* text) {
    align();
    dword(style | WS_CHILD | WS_VISIBLE);
    dword(0);
    v.insert(v.end(), {static_cast<WORD>(x), static_cast<WORD>(y), static_cast<WORD>(cx), static_cast<WORD>(cy), id});
    v.push_back(0xFFFF);
    v.push_back(cls);
    str(text);
    v.push_back(0);
  }
};

}  // namespace

namespace {
// A window saved at one DPI, for a monitor with that work area and DPI: the same logical size, and all of it inside,
// except for the invisible border that Windows draws around it.
RECT fit_window(const RECT& saved, UINT saved_dpi, const RECT& work, UINT dpi, const RECT& border = {}) {
  const auto scaled = [&](LONG n) { return static_cast<LONG>(::MulDiv(n, static_cast<int>(dpi), static_cast<int>(saved_dpi))); };
  const RECT room{work.left - scaled(border.left), work.top - scaled(border.top), work.right + scaled(border.right),
                  work.bottom + scaled(border.bottom)};
  const LONG least_w = ::MulDiv(136, static_cast<int>(dpi), 96), least_h = ::MulDiv(40, static_cast<int>(dpi), 96);  // about the system's own limit
  const LONG w = std::min(std::max(scaled(saved.right - saved.left), least_w), room.right - room.left);
  const LONG h = std::min(std::max(scaled(saved.bottom - saved.top), least_h), room.bottom - room.top);
  const LONG x = std::clamp(saved.left, room.left, room.right - w), y = std::clamp(saved.top, room.top, room.bottom - h);
  return {x, y, x + w, y + h};
}

// Stored as one value: the numbers belong together.
struct StoredWindow {
  LONG version, dpi;
  RECT rect;  // on the screen, not maximized
  LONG maximized;
  RECT border;  // how far each side is outside the visible frame
  bool valid() const {
    const auto thin = [&](LONG n) { return n >= 0 && n <= dpi / 3; };  // Windows has 7 at 96 DPI
    const auto near_screen = [](LONG n) { return n > -100000 && n < 100000; };
    return version == 1 && dpi >= 48 && dpi <= 960 && near_screen(rect.left) && near_screen(rect.top) && near_screen(rect.right) &&
           near_screen(rect.bottom) && rect.right > rect.left && rect.bottom > rect.top &&
           thin(border.left) && thin(border.top) && thin(border.right) && thin(border.bottom);
  }
};
static_assert(sizeof(StoredWindow) == 44);

// GetWindowPlacement counts from the work area, everything else from the screen.
RECT from_workspace(const RECT& r, const RECT& work, const RECT& monitor) {
  const LONG x = work.left - monitor.left, y = work.top - monitor.top;
  return {r.left + x, r.top + y, r.right + x, r.bottom + y};
}

// 1000 x 720 DIPs, but never larger than the work area.
SIZE initial_size(UINT dpi, SIZE work) {
  return {std::min<LONG>(::MulDiv(1000, static_cast<int>(dpi), 96), work.cx),
          std::min<LONG>(::MulDiv(720, static_cast<int>(dpi), 96), work.cy)};
}
}  // namespace

void MainWindow::use_test_settings() {
  theme_key_ = L"Software\\markdow-self-test\\Personalize";
  ::RegDeleteKeyW(HKEY_CURRENT_USER, theme_key_);
  places_key_ = nullptr;
  settings_key_ = L"Software\\markdow-self-test\\Settings";  // kept: a second process may check what the first one saved
}

void MainWindow::apply_theme() {
  DWORD light = 1, size = sizeof light;  // stays light where the setting is missing
  if (theme_choice_)
    light = theme_choice_ == 1;
  else if (::RegGetValueW(HKEY_CURRENT_USER, theme_key_, L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &size) !=
      ERROR_SUCCESS)
    light = 1;
  const BOOL dark = !light;
  if (themed_ == (dark != FALSE)) return;  // most settings broadcasts are about something else
  themed_ = dark != FALSE;
  view_.set_dark(dark);
  // Best effort: an older system keeps its light title bar and scroll bar.
  ::DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof dark);
  ::SetWindowTheme(hwnd_, dark ? L"DarkMode_Explorer" : nullptr, nullptr);
  ++restyled_;
  if (::IsWindowVisible(hwnd_)) ++restyled_shown_;
}

namespace {
constexpr DWORD kSpacings[] = {100, 125, 150, 200};  // percent; the menu has them in this order
constexpr DWORD kReadingWidths[] = {0, 60, 80, 100};  // characters; 0: the whole window
UINT index_in(std::span<const DWORD> values, DWORD value) {  // the first one, the default, for any other value
  const auto it = std::ranges::find(values, value);
  return it == values.end() ? 0 : static_cast<UINT>(it - values.begin());
}
}  // namespace

DWORD MainWindow::setting(const wchar_t* name, DWORD least, DWORD most, DWORD fallback) const {
  DWORD value = 0, size = sizeof value;
  const auto read = ::RegGetValueW(HKEY_CURRENT_USER, settings_key_, name, RRF_RT_REG_DWORD, nullptr, &value, &size);
  return read == ERROR_SUCCESS && value >= least && value <= most ? value : fallback;
}

void MainWindow::save_setting(const wchar_t* name, std::optional<DWORD> value) {  // best effort: this run has it anyway
  if (value) ::RegSetKeyValueW(HKEY_CURRENT_USER, settings_key_, name, REG_DWORD, &*value, sizeof *value);
  else ::RegDeleteKeyValueW(HKEY_CURRENT_USER, settings_key_, name);
}

std::wstring MainWindow::font_setting(const wchar_t* name) const {
  wchar_t text[128] = {};
  DWORD size = sizeof text;
  return ::RegGetValueW(HKEY_CURRENT_USER, settings_key_, name, RRF_RT_REG_SZ, nullptr, text, &size) == ERROR_SUCCESS ? text : L"";
}

void MainWindow::cmd_font(bool source) {
  LOGFONTW font{};
  font.lfCharSet = DEFAULT_CHARSET;
  const std::wstring now = view_.dialog_name(source).substr(0, LF_FACESIZE - 1);
  now.copy(font.lfFaceName, LF_FACESIZE - 1);
  if (quiet_ && dialog_family.empty()) {
    if (quiet_font_.empty()) return;
    if (quiet_font_ != L"=") {
      font = {};
      font.lfCharSet = DEFAULT_CHARSET;
      quiet_font_.copy(font.lfFaceName, LF_FACESIZE - 1);
    }
  } else {
    CHOOSEFONTW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = hwnd_;
    dialog.lpLogFont = &font;
    dialog.Flags = CF_SCREENFONTS | CF_INITTOLOGFONTSTRUCT | CF_NOVERTFONTS | CF_NOSTYLESEL | CF_NOSIZESEL |
                   CF_NOSCRIPTSEL | CF_SCALABLEONLY;  // CF_FORCEFONTEXIST would ask for a style, which has no effect
    if (!::ChooseFontW(&dialog)) return;
  }
  if (now == font.lfFaceName) return;  // confirmed as it was: the default stays the default
  const std::wstring family = view_.family_of(font);
  if (family.empty() || !(source ? view_.set_source_font(family) : view_.set_reading_font(family))) {
    message(source && !family.empty() ? L"这个字体不能用于源码：需要等宽的 TrueType 或 OpenType 字体。已保留原来的字体。" : L"无法使用这个字体，已保留原来的字体。", MB_ICONWARNING);
    return;
  }
  ::RegSetKeyValueW(HKEY_CURRENT_USER, settings_key_, source ? L"SourceFont" : L"ReadingFont", REG_SZ, family.c_str(),
                    static_cast<DWORD>((family.size() + 1) * sizeof(wchar_t)));
  view_.reset_preferred_x();
  after_edit(false);
}

void MainWindow::load_settings(bool stored) {
  const auto read = [&](const wchar_t* name, DWORD least, DWORD most, DWORD fallback) {
    return stored ? setting(name, least, most, fallback) : fallback;
  };
  theme_choice_ = read(L"Theme", 0, 2, 0);
  ::CheckMenuRadioItem(menu_, ID_VIEW_THEME_SYSTEM, ID_VIEW_THEME_DARK, ID_VIEW_THEME_SYSTEM + theme_choice_, MF_BYCOMMAND);
  apply_theme();
  if (const bool wrap = read(L"Wrap", 0, 1, 1); wrap != view_.wrap()) view_.set_wrap(wrap);  // it goes to the line's start
  ::CheckMenuItem(menu_, ID_VIEW_WRAP, view_.wrap() ? MF_CHECKED : MF_UNCHECKED);
  view_.set_line_numbers(read(L"LineNumbers", 0, 1, 1));
  ::CheckMenuItem(menu_, ID_VIEW_NUMBERS, view_.line_numbers() ? MF_CHECKED : MF_UNCHECKED);
  view_.set_font_size(static_cast<float>(read(L"FontSize", static_cast<DWORD>(TextView::kMinFontSize),
                                                 static_cast<DWORD>(TextView::kMaxFontSize),
                                                 static_cast<DWORD>(view_.default_font_size()))));
  if (const auto family = stored ? font_setting(L"SourceFont") : L""; family.empty() || !view_.set_source_font(family))
    view_.set_source_font({});
  if (const auto family = stored ? font_setting(L"ReadingFont") : L""; family.empty() || !view_.set_reading_font(family))
    view_.set_reading_font({});
  choose_spacing(0);  // stays marked where another one is not possible
  if (const UINT i = index_in(kSpacings, read(L"LineSpacing", 100, 200, 100))) choose_spacing(i);
  choose_reading_width(index_in(kReadingWidths, read(L"ReadingWidth", 0, 100, 0)));
}

void MainWindow::choose_spacing(UINT index) {
  if (!view_.set_line_spacing(static_cast<int>(kSpacings[index]))) return;
  ::CheckMenuRadioItem(menu_, ID_VIEW_SPACING, ID_VIEW_SPACING + 3, ID_VIEW_SPACING + index, MF_BYCOMMAND);
}

void MainWindow::choose_reading_width(UINT index) {
  view_.set_reading_width(static_cast<int>(kReadingWidths[index]));
  ::CheckMenuRadioItem(menu_, ID_VIEW_WIDTH, ID_VIEW_WIDTH + 3, ID_VIEW_WIDTH + index, MF_BYCOMMAND);
}

void MainWindow::choose_theme(DWORD choice) {
  theme_choice_ = choice;
  ::CheckMenuRadioItem(menu_, ID_VIEW_THEME_SYSTEM, ID_VIEW_THEME_DARK, ID_VIEW_THEME_SYSTEM + choice, MF_BYCOMMAND);
  save_setting(L"Theme", choice);
  apply_theme();
}

void MainWindow::zoom(int steps) {
  if (!view_.zoom(steps)) return;
  save_setting(L"FontSize", steps ? std::optional(static_cast<DWORD>(view_.font_size())) : std::nullopt);
}

bool MainWindow::create(HINSTANCE inst, int show) {
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof wc;
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = proc;
  wc.hInstance = inst;
  wc.hCursor = ::LoadCursorW(nullptr, IDC_IBEAM);
  wc.hIcon = ::LoadIconW(inst, MAKEINTRESOURCEW(IDI_APP));
  wc.lpszClassName = kClass;
  ::RegisterClassExW(&wc);
  editor_ = std::make_unique<Editor>([] { return std::make_unique<PieceTree>(); });
  find_msg_ = ::RegisterWindowMessageW(FINDMSGSTRINGW);
  accel_ = build_accelerators();
  menu_ = build_menu();
  hwnd_ = ::CreateWindowExW(WS_EX_ACCEPTFILES, kClass, kAppName, WS_OVERLAPPEDWINDOW | WS_VSCROLL, CW_USEDEFAULT,
                            CW_USEDEFAULT, 1000, 720, nullptr, nullptr, inst, this);
  if (!hwnd_) return false;
  show = place_window(show);
  load_settings();
  ::GetWindowRect(hwnd_, &start_rect_);
  // Painted out of sight first: until then the system shows white, whatever the theme.
  BOOL cloaked = TRUE;
  ::DwmSetWindowAttribute(hwnd_, 13 /* DWMWA_CLOAK */, &cloaked, sizeof cloaked);
  ::ShowWindow(hwnd_, show);
  ::UpdateWindow(hwnd_);
  cloaked = FALSE;
  ::DwmSetWindowAttribute(hwnd_, 13, &cloaked, sizeof cloaked);
  return true;
}

int MainWindow::place_window(int show) {
  MONITORINFO monitor{};
  monitor.cbSize = sizeof monitor;
  const RECT& work = monitor.rcWork;
  StoredWindow stored{};
  DWORD bytes = sizeof stored;
  if (::RegGetValueW(HKEY_CURRENT_USER, settings_key_, L"Window", RRF_RT_REG_BINARY, nullptr, &stored, &bytes) == ERROR_SUCCESS &&
      bytes == sizeof stored && stored.valid() &&
      ::GetMonitorInfoW(::MonitorFromRect(&stored.rect, MONITOR_DEFAULTTONEAREST), &monitor)) {
    const auto move = [&](const RECT& r) {
      ::SetWindowPos(hwnd_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
    };
    move({work.left, work.top, work.left + 100, work.top + 100});  // to that monitor, for its DPI
    const UINT dpi = ::GetDpiForWindow(hwnd_);
    RECT r = fit_window(stored.rect, static_cast<UINT>(stored.dpi), work, dpi, stored.border);
    const LONG step = ::GetSystemMetricsForDpi(SM_CYCAPTION, dpi) + ::GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi);
    const auto taken = [&] {  // by another window of ours, less than a step away
      for (HWND other = nullptr; (other = ::FindWindowExW(nullptr, other, kClass, nullptr)) != nullptr;) {
        RECT o;
        if (other != hwnd_ && ::IsWindowVisible(other) && !::IsIconic(other) && ::GetWindowRect(other, &o) &&
            std::abs(o.left - r.left) < step && std::abs(o.top - r.top) < step)
          return true;
      }
      return false;
    };
    const RECT wanted = r;
    for (bool corner = false; taken();) {
      // A step to the lower right; without room for it once from the upper left corner, and then in one direction.
      const LONG dx = r.right + step <= work.right ? step : 0, dy = r.bottom + step <= work.bottom ? step : 0;
      if ((!dx || !dy) && !std::exchange(corner, true)) ::OffsetRect(&r, work.left - r.left, work.top - r.top);
      else if (dx || dy) ::OffsetRect(&r, dx, dy);
      else break;
    }
    if (!::EqualRect(&r, &wanted)) evaded_ = Evaded{wanted, r};
    move(r);
    return stored.maximized && (show == SW_SHOWNORMAL || show == SW_SHOWDEFAULT || show == SW_SHOWNOACTIVATE) ? SW_SHOWMAXIMIZED : show;
  }
  if (::GetMonitorInfoW(::MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor)) {
    const SIZE size = initial_size(::GetDpiForWindow(hwnd_), {work.right - work.left, work.bottom - work.top});
    RECT now;
    ::GetWindowRect(hwnd_, &now);  // the system chose the corner for the unscaled size
    ::SetWindowPos(hwnd_, nullptr, std::max(work.left, std::min(now.left, work.right - size.cx)),
                   std::max(work.top, std::min(now.top, work.bottom - size.cy)), size.cx, size.cy,
                   SWP_NOZORDER | SWP_NOACTIVATE);
  }
  return show;
}

void MainWindow::save_window() const {
  StoredWindow now{1, static_cast<LONG>(view_.dpi()), {}, ::IsZoomed(hwnd_) != FALSE, {}};
  ::GetWindowRect(hwnd_, &now.rect);
  if (::IsZoomed(hwnd_) || ::IsIconic(hwnd_)) {
    WINDOWPLACEMENT place{};
    place.length = sizeof place;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    if (!::GetWindowPlacement(hwnd_, &place) ||
        !::GetMonitorInfoW(::MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor))
      return;
    now.rect = from_workspace(place.rcNormalPosition, monitor.rcWork, monitor.rcMonitor);
  } else if (RECT seen; SUCCEEDED(::DwmGetWindowAttribute(hwnd_, 9 /* DWMWA_EXTENDED_FRAME_BOUNDS */, &seen, sizeof seen))) {
    now.border = {seen.left - now.rect.left, seen.top - now.rect.top, now.rect.right - seen.right, now.rect.bottom - seen.bottom};
    if (!now.valid()) now.border = {};  // not what we know of: better the place alone than nothing
  }
  // Never moved: the place it evaded from, or two windows would wander off a step each time.
  if (evaded_ && ::EqualRect(&now.rect, &evaded_->to)) now.rect = evaded_->from;
  if (now.valid()) ::RegSetKeyValueW(HKEY_CURRENT_USER, settings_key_, L"Window", REG_BINARY, &now, sizeof now);
}

void MainWindow::save_place() const {
  if (path_.empty() || !places_key_) return;
  // Also under a reading view: the place in the source.
  const uint64_t line = reading_ ? source_line_ : view_.top_line();
  const uint32_t row = reading_ ? source_row_ : view_.top_row();
  Place place = place_of(*editor_, line, row, saved_disk_);
  // A minimized window has no page to fill: not the place to return to exactly.
  if ((::IsIconic(hwnd_) && filled_ == filled_now()) || (reading_ && source_unfilled_)) place.volume = place.file = place.size = place.modified = 0;
  if (reading_) place.in_reading = 1, place.reading = spot_of(*reading_, view_.top_line(), view_.top_row());
  else if (still_returning()) place.in_reading = 1, place.reading = returning_->reading;
  store_place(places_key_, plain_path(path_), place);
}

MainWindow::Filled MainWindow::filled_now() const {
  const Editor* shown = reading_ ? reading_.get() : editor_.get();
  return {shown, shown->revision(), spot_of(*shown, view_.top_line(), view_.top_row())};
}

void MainWindow::fill_page() {
  view_.fill_page();
  filled_ = filled_now();
}

bool MainWindow::still_returning() const {
  return returning_ && !reading_ && !find_dlg_ && editor_->revision() == returning_->revision && !editor_->has_selection() &&
         spot_of(*editor_, view_.top_line(), view_.top_row()) == returning_->source;
}

void MainWindow::stay_in_source() {
  if (returning_) cancel_reading();
}

void MainWindow::show_spot(Editor& editor, const Spot& spot, bool same) {
  const ViewTop top = go_to_spot(editor, spot, same);
  view_.scroll_to_line(top.line, top.row);
  if (!top.same) fill_page();
  view_.reset_preferred_x();
}

bool MainWindow::go_to_saved_place() {
  filled_.reset();
  const auto place = places_key_ ? stored_place(places_key_, plain_path(path_)) : std::nullopt;
  if (!place) return false;
  const bool same = same_content(*place, saved_disk_);
  show_spot(*editor_, place->source, same);
  view_.show_caret_sideways();
  if (place->in_reading) {
    request_reading();
    if (reading_pending_)
      returning_ = Returning{place->reading, same, editor_->revision(), spot_of(*editor_, view_.top_line(), view_.top_row())};
  }
  return true;
}

LRESULT CALLBACK MainWindow::proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  MainWindow* self = nullptr;
  if (m == WM_NCCREATE) {
    self = static_cast<MainWindow*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
    self->hwnd_ = h;
    ::SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  } else {
    self = reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(h, GWLP_USERDATA));
  }
  return self ? self->handle(m, w, l) : ::DefWindowProcW(h, m, w, l);
}

MainWindow::Span MainWindow::line_at(uint64_t offset) {
  Editor& e = displayed();
  e.set_caret(offset, false);
  e.move_line_start(false);
  const uint64_t begin = e.caret();
  e.move_line_end(false);
  return {begin, e.caret()};
}

MainWindow::Span MainWindow::word_at(uint64_t offset) {
  Editor& e = displayed();
  const auto after = [&](uint64_t from, void (Editor::*move)(bool)) {
    e.set_caret(from, false);
    (e.*move)(false);
    return e.caret();
  };
  const auto [begin, end] = line_at(offset);
  const uint64_t start = std::max(begin, after(after(offset, &Editor::move_word_right), &Editor::move_word_left));
  if (start > offset) return {offset, offset};
  return {start, std::min(end, after(start, &Editor::move_word_right))};
}

bool MainWindow::key_down(int vk) const {
  if (quiet_) return (vk == VK_CONTROL && (test_mods_ & 1)) || (vk == VK_SHIFT && (test_mods_ & 2));
  return ::GetKeyState(vk) < 0;
}

namespace {
size_t windows_shown() {  // self-test: of all processes
  size_t shown = 0;
  for (HWND w = nullptr; (w = ::FindWindowExW(nullptr, w, kClass, nullptr)) != nullptr;) shown += ::IsWindowVisible(w) != 0;
  return shown;
}
}  // namespace

int MainWindow::message(const std::wstring& text, UINT flags) {
  last_message_ = text;
  if (quiet_) {
    const auto type = flags & MB_TYPEMASK;
    if (const DWORD open = std::exchange(box_ms_, 0)) {  // "slow-box": the user leaves the box open for a while
      for (const auto start = ::GetTickCount64(); ::GetTickCount64() - start < open; ::Sleep(10)) {
        MSG msg;
        while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) ::DispatchMessageW(&msg);
      }
      windows_meanwhile_ = windows_shown();
    }
    if (!asking_.empty() && type != MB_OK) {
      const auto path = std::exchange(asking_, {});
      asked_ = has({Ask::Have, platform::file_version(to_utf8(path)), 0, path}) ? "yes" : "no";
    }
    if (quiet_confirm_delete_ && type == MB_YESNO) {
      quiet_confirm_delete_ = false;
      return IDYES;
    }
    return type == MB_YESNOCANCEL || type == MB_YESNO ? quiet_answer_ : IDOK;
  }
  return ::MessageBoxW(hwnd_, text.c_str(), kAppName, flags);
}

LRESULT MainWindow::handle(UINT m, WPARAM w, LPARAM l) {
  if (m == find_msg_ && find_msg_ != 0) {
    const auto* fr = reinterpret_cast<FINDREPLACEW*>(l);
    if (fr->Flags & FR_DIALOGTERM) {
      cancel_find();
      find_dlg_ = nullptr;
    } else if (fr->Flags & (FR_FINDNEXT | FR_REPLACE | FR_REPLACEALL)) {
      cancel_find();
      if (opening_ || !find_dlg_) return 0;
      if (reading_) {
        ::MessageBeep(MB_ICONWARNING);
        return 0;
      }
      // Notifications can round-trip through ANSI on some systems. Use the live Unicode controls.
      const bool replace = (fr->Flags & (FR_REPLACE | FR_REPLACEALL)) != 0;
      const auto field = [&](int id, auto& buffer) {
        const auto h = ::GetDlgItem(find_dlg_, id);
        if (!h) return false;
        const int length = ::GetWindowTextLengthW(h);
        if (length >= static_cast<int>(std::size(buffer))) return false;
        return ::GetWindowTextW(h, buffer, static_cast<int>(std::size(buffer))) == length &&
               !std::wcspbrk(buffer, L"\r\n") && to_wide(to_utf8(buffer)) == buffer;
      };
      try {
        if (!field(edt1, find_buf_) || !find_buf_[0] || (replace && !field(edt2, replace_buf_))) {
          message(L"请输入有效的单行文字。查找不能为空，每栏最多 511 个 UTF-16 单元。");
          return 0;
        }
        auto query = to_utf8(find_buf_);
        if (replace) replace_utf8_ = to_utf8(replace_buf_);
        find_utf8_ = std::move(query);
        find_match_case_ = (fr->Flags & FR_MATCHCASE) != 0;
        if (replace)
          cmd_find_next(true, replace_utf8_, (fr->Flags & FR_REPLACEALL) != 0);
        else
          cmd_find_next(replace_dialog_ || (fr->Flags & FR_DOWN) != 0);
      } catch (const std::bad_alloc&) {
        message(L"内存不足，无法提交查找或替换。");
      }
    }
    return 0;
  }
  // The text stays as it is while it is saved, also if another program sends us keys or commands.
  if (saving_ && (m == WM_COMMAND || m == WM_KEYDOWN || m == WM_CHAR || m == WM_IME_CHAR)) return 0;
  switch (m) {
    case WM_CREATE:
      if (!view_.init(hwnd_)) return -1;
      view_.set_editor(editor_.get());
      update_title();
      return 0;
    case WM_SIZE:
      view_.resize(LOWORD(l), HIWORD(l));
      if (filled_ && w != SIZE_MINIMIZED) {
        if (filled_ == filled_now()) {
          const bool returning = still_returning();
          fill_page();
          if (returning) returning_->source = filled_->at;  // it was not the user who moved
        } else {
          filled_.reset();
        }
      }
      update_scrollbar();
      ::InvalidateRect(hwnd_, nullptr, FALSE);  // shrinking alone uncovers nothing, so Windows would not ask for a paint
      return 0;
    case WM_DPICHANGED: {
      view_.set_dpi(HIWORD(w));
      const RECT* r = reinterpret_cast<RECT*>(l);
      ::SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
      update_scrollbar();
      ::InvalidateRect(hwnd_, nullptr, FALSE);  // the size may stay the same
      return 0;
    }
    case WM_PAINT: {
      PAINTSTRUCT ps;
      ::BeginPaint(hwnd_, &ps);
      view_.paint();
      ::EndPaint(hwnd_, &ps);
      if (std::exchange(images_unseen_, false)) images_seen_ = ::GetTickCount64();
      update_ime();
      return 0;
    }
    case WM_SETTINGCHANGE:
      apply_theme();
      break;
    case WM_DISPLAYCHANGE:
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_COPYDATA:
      return on_request(*reinterpret_cast<const COPYDATASTRUCT*>(l)) ? static_cast<LRESULT>(kFileRequest) : 0;
    case kOpenExpected:
      open_expected();
      return 0;
    case kShowUp:
      show_up();
      return 0;
    case kDraftDone:  // unlike a timer it also comes while keys or the wheel keep the queue full
      collect_draft();
      return 0;
    case WM_ACTIVATEAPP:
      // Not now: a question would break off the activation, and what is typed after it would go to another program.
      if (w) ::PostMessageW(hwnd_, kCheckDisk, 0, 0);
      break;
    case kCheckDisk:
      check_disk();
      return 0;
    case WM_SETFOCUS:
      caret_height_ = 0;
      update_ime();
      return 0;
    case WM_KILLFOCUS:
      ::DestroyCaret();
      return 0;
    case WM_TIMER:
      if (w == kOpenTimer) pump_open();
      if (w == kTaskTimer) pump_tasks();
      if (w == kStyleTimer) request_styles();
      if (w == kDraftTimer) collect_draft();
      return 0;
    case WM_KEYDOWN: {
      if (w == VK_PROCESSKEY && !opening_) begin_composition();  // Sogou starts the composition only with the text
      // Enter in reading mode follows a link. Its character is in the queue already and would be typed into the document
      // behind the link; held, the key would go on there, or through the links of that one.
      const bool repeat = (l & (1 << 30)) != 0;
      if (!repeat) return_used_ = w == VK_RETURN && reading_;
      if (return_used_ && w == VK_RETURN) {
        MSG character;
        ::PeekMessageW(&character, hwnd_, WM_CHAR, WM_CHAR, PM_REMOVE);
        if (repeat) return 0;
      }
      on_key(w);
      return 0;
    }
    case WM_CHAR:
      on_char(static_cast<wchar_t>(w), true);
      return 0;
    case WM_IME_CHAR:  // the text of an input method goes in as it is
      on_char(static_cast<wchar_t>(w), false);
      return 0;
    case WM_IME_STARTCOMPOSITION:
      if (opening_) return 0;
      begin_composition();
      break;  // default composition window, positioned at the caret
    case WM_SETCURSOR:
      if (LOWORD(l) == HTCLIENT) {
        POINT p;
        ::GetCursorPos(&p);
        ::ScreenToClient(hwnd_, &p);
        if (const auto part = view_.status_at(p.x, p.y); part != TextView::StatusPart::None) {
          ::SetCursor(::LoadCursorW(nullptr, part == TextView::StatusPart::Bar ? IDC_ARROW : IDC_HAND));
          return TRUE;
        }
      }
      break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
      if (opening_ && !preview_) return 0;
      if (const auto part = view_.status_at(GET_X_LPARAM(l), GET_Y_LPARAM(l)); part != TextView::StatusPart::None) {
        // The bar never moves the caret. A double click on the badge is its second click; on the position entry
        // the first click already opened the menu.
        if (m == WM_LBUTTONDOWN || part == TextView::StatusPart::Badge) on_status_click(part);
        return 0;
      }
      ::SetFocus(hwnd_);
      if (reading_ && m == WM_LBUTTONDOWN && (w & MK_CONTROL)) {  // Ctrl+click opens a link, no drag
        // The character under the pointer decides, not the nearest caret gap.
        const auto under = view_.char_at_point(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (under && reading_info_ && *under <= UINT32_MAX &&
            md::link_at(*reading_info_, static_cast<uint32_t>(*under))) {
          view_.reset_preferred_x();
          displayed().set_caret(view_.offset_at_point(GET_X_LPARAM(l), GET_Y_LPARAM(l)), false);
          after_edit(false);
          activate_link(*under);
          return 0;
        }
      }
      ::SetCapture(hwnd_);
      dragging_ = true;
      drag_from_text_ = static_cast<float>(GET_X_LPARAM(l)) * 96.0f / view_.dpi() >= view_.text_left();
      view_.reset_preferred_x();
      drag_unit_.reset();
      const bool same_text = drag_editor_ == &displayed() && drag_revision_ == displayed().revision();
      drag_editor_ = &displayed();
      drag_revision_ = displayed().revision();
      const auto last = std::exchange(last_double_, std::nullopt);
      MSG now{};
      now.time = static_cast<DWORD>(::GetMessageTime());
      now.pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
      if (m == WM_LBUTTONDBLCLK) last_double_ = now;
      drag_lines_ = m == WM_LBUTTONDOWN && !(w & MK_SHIFT) && last && same_text && now.time - last->time <= ::GetDoubleClickTime() &&
                    std::abs(now.pt.x - last->pt.x) <= ::GetSystemMetrics(SM_CXDOUBLECLK) / 2 &&
                    std::abs(now.pt.y - last->pt.y) <= ::GetSystemMetrics(SM_CYDOUBLECLK) / 2;
      uint64_t off = view_.offset_at_point(GET_X_LPARAM(l), GET_Y_LPARAM(l));
      const uint64_t pressed = off;
      displayed().set_caret(off, m == WM_LBUTTONDOWN && (w & MK_SHIFT));
      if (m == WM_LBUTTONDBLCLK || drag_lines_) {
        if (view_.row_end() == off) displayed().move_left(false), off = displayed().caret();  // not the next row's first
        drag_unit_ = drag_lines_ ? line_at(off) : word_at(off);
        if (drag_lines_ && (double_at_ < drag_unit_->first || double_at_ > drag_unit_->second)) {  // the view has moved meanwhile
          drag_lines_ = false;
          drag_unit_.reset();
          displayed().set_caret(pressed, false);
        } else {
          double_at_ = off;
          displayed().set_caret(drag_unit_->first, false);
          displayed().set_caret(drag_unit_->second, true);
        }
      }
      after_edit(false);
      return 0;
    }
    case WM_MOUSEMOVE:
      if (dragging_ && (drag_editor_ != &displayed() || drag_revision_ != displayed().revision())) {
        dragging_ = false;  // where it began is not there any more
        ::ReleaseCapture();
      }
      if (dragging_ && (w & MK_LBUTTON)) {
        int y = GET_Y_LPARAM(l);
        RECT rc;
        ::GetClientRect(hwnd_, &rc);
        if (y < 0) view_.scroll_rows(-1);
        if (y > rc.bottom - static_cast<int>(view_.line_height_px() * 2)) view_.scroll_rows(1);
        const float x = static_cast<float>(GET_X_LPARAM(l)) * 96.0f / view_.dpi(), left = view_.text_left();
        if ((x < left && drag_from_text_) || x > left + view_.text_width()) view_.scroll_columns(x < left ? -2 : 2);
        uint64_t off = view_.offset_at_point(GET_X_LPARAM(l), y);
        if (drag_unit_) {
          auto [from, to] = *drag_unit_;
          if (off <= from && view_.row_end() == off) {  // the last word of the row above
            displayed().set_caret(off, false);
            displayed().move_left(false);
            off = displayed().caret();
          }
          if (off < from) {
            from = std::exchange(to, (drag_lines_ ? line_at(off) : word_at(off)).first);
          } else if (off > to) {
            const auto unit = drag_lines_ ? line_at(off) : word_at(off);
            to = off == unit.first && !drag_lines_ ? off : unit.second;
          }
          displayed().set_caret(from, false);
          displayed().set_caret(to, true);
        } else {
          displayed().set_caret(off, true);
        }
        after_edit(false);
      }
      return 0;
    case WM_CAPTURECHANGED:  // a dialog, or our window was disabled: nobody will tell us that the button was let go
      if (reinterpret_cast<HWND>(l) != hwnd_) dragging_ = false;
      return 0;
    case WM_LBUTTONUP:
      dragging_ = false;
      ::ReleaseCapture();
      return 0;
    case WM_MOUSEWHEEL: {
      if (opening_ && !preview_) return 0;
      const int delta = GET_WHEEL_DELTA_WPARAM(w);
      if (GET_KEYSTATE_WPARAM(w) & MK_CONTROL) {
        zoom(delta > 0 ? 1 : -1);
      } else if (GET_KEYSTATE_WPARAM(w) & MK_SHIFT) {
        scroll_sideways(-delta);
      } else {
        wheel_rest_ += delta * 3;  // three rows per notch, kept exact for partial notches
        const int rows = wheel_rest_ / WHEEL_DELTA;
        wheel_rest_ -= rows * WHEEL_DELTA;
        view_.scroll_rows(-rows);
      }
      update_scrollbar();
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    }
    case WM_MOUSEHWHEEL:
      if (!opening_ || preview_) scroll_sideways(GET_WHEEL_DELTA_WPARAM(w));
      return 0;
    case WM_VSCROLL: {
      if (opening_ && !preview_) return 0;
      SCROLLINFO si{};
      si.cbSize = sizeof si;
      si.fMask = SIF_ALL;
      ::GetScrollInfo(hwnd_, SB_VERT, &si);
      switch (LOWORD(w)) {
        case SB_LINEUP: view_.scroll_rows(-1); break;
        case SB_LINEDOWN: view_.scroll_rows(1); break;
        case SB_PAGEUP:  // the row above becomes the last one
          view_.scroll_rows(-1);
          view_.scroll_rows(1 - view_.rows_that_fit(true));
          break;
        case SB_PAGEDOWN: view_.scroll_rows(view_.rows_that_fit(false)); break;
        case SB_TOP: view_.scroll_to_line(0); break;
        case SB_BOTTOM: view_.scroll_to_line(displayed().buffer().line_count() - 1); break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: {
          // Positions are scaled to 0..1e6 - page so files with more lines than an int still scroll; the
          // same scale as update_scrollbar, so the thumb stays where it is dropped.
          const uint64_t lines = displayed().buffer().line_count();
          const double span = std::max(1.0, 1000000.0 - static_cast<double>(si.nPage));
          view_.scroll_to_line(static_cast<uint64_t>(std::min(1.0, static_cast<double>(si.nTrackPos) / span) *
                                                     static_cast<double>(lines > 1 ? lines - 1 : 0)));
          break;
        }
      }
      update_scrollbar();
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    }
    case WM_DROPFILES:
      on_drop(reinterpret_cast<HDROP>(w));
      return 0;
    case WM_COMMAND:
      on_command(LOWORD(w));
      return 0;
    case WM_CLOSE:
      if (saving_) return 0;
      cancel_open();
      cancel_find();
      if (const auto returning = returning_; cancel_reading(), confirm_discard()) {
        returning_ = returning;  // closed before the view was there: it is still wanted
        clear_drafts();
        save_window();
        save_place();
        ::DestroyWindow(hwnd_);
      }
      return 0;
    case WM_QUERYENDSESSION:  // logoff, restart, Windows Update: ask like closing does (gate-2 M1)
      if (saving_) return FALSE;
      cancel_find();
      cancel_open();
      end_session_revision_.reset();
      if (!confirm_discard()) return FALSE;
      end_session_revision_ = editor_->revision();
      return TRUE;
    case WM_ENDSESSION:
      if (w && end_session_revision_ == editor_->revision()) clear_drafts();
      if (w) save_window(), save_place();
      end_session_revision_.reset();
      return 0;
    case WM_SYSCOMMAND:
      // Alt, F10 and Alt+letter arrive as SC_KEYMENU (Alt+Space is the system menu): attach the bar for the
      // native menu loop, which runs inside DefWindowProc, and take it away again when the loop ends.
      if ((w & 0xFFF0) == SC_KEYMENU && l != ' ' && menu_ && !::GetMenu(hwnd_)) {
        ::SetMenu(hwnd_, menu_);
        const LRESULT r = ::DefWindowProcW(hwnd_, m, w, l);
        ::SetMenu(hwnd_, nullptr);
        return r;
      }
      break;
    case WM_ENTERMENULOOP:
      stay_in_source();  // the menu is about what shows now
      if (!w) menu_loop_ = ::GetMenu(hwnd_) ? 1 : 0;  // w: TrackPopupMenu
      break;
    case WM_INITMENUPOPUP:
      if (!HIWORD(l) && menu_ && reinterpret_cast<HMENU>(w) == ::GetSubMenu(menu_, LOWORD(l))) menu_popup_ = LOWORD(l);
      break;
    case WM_CONTEXTMENU: {
      if (reinterpret_cast<HWND>(w) != hwnd_) break;
      const bool keyboard = GET_X_LPARAM(l) == -1 && GET_Y_LPARAM(l) == -1;
      if (!keyboard) {  // from the mouse: only over the text
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ::ScreenToClient(hwnd_, &p);
        RECT rc;
        ::GetClientRect(hwnd_, &rc);
        if (!::PtInRect(&rc, p)) break;  // caption, frame and scroll bar keep the system's menus
        if (view_.status_at(p.x, p.y) != TextView::StatusPart::None) return 0;  // the bar has its own entries
      }
      show_context_menu(keyboard ? -1 : l);
      return 0;
    }
    case WM_DESTROY:
      ::SetMenu(hwnd_, nullptr);
      if (menu_) ::DestroyMenu(menu_);
      menu_ = nullptr;
      ::KillTimer(hwnd_, kOpenTimer);
      opening_.reset();
      if (task_timer_) ::KillTimer(hwnd_, kTaskTimer);
      ::KillTimer(hwnd_, kStyleTimer);
      task_timer_ = find_timer_ = reading_pending_ = style_timer_ = styling_ = counting_ = false;
      tasks_.reset();
      ::PostQuitMessage(exit_code_);
      return 0;
  }
  return ::DefWindowProcW(hwnd_, m, w, l);
}

void MainWindow::scroll_sideways(int delta) {
  side_rest_ += delta * 6;  // six characters per notch
  view_.scroll_columns(side_rest_ / WHEEL_DELTA);
  side_rest_ %= WHEEL_DELTA;
  ::InvalidateRect(hwnd_, nullptr, FALSE);
}

void MainWindow::after_edit(bool scroll) {
  cancel_find();  // Including caret moves that may be reversed before the next timer tick.
  if (!opening_) sync_draft(), sync_styles();
  check_stats();
  if (scroll && (!opening_ || preview_)) view_.ensure_caret_visible();
  update_title();
  update_scrollbar();
  ::InvalidateRect(hwnd_, nullptr, FALSE);
}

std::wstring MainWindow::document_name() const {
  if (!path_.empty()) return file_name(path_);
  return recovered_from_ ? L"恢复副本" : L"未命名";
}

void MainWindow::update_title() {
  std::wstring t = (editor_->dirty() ? L"*" : L"") + document_name() + L" - " + kAppName;
  if (opening_ && cancelling_)
    t = L"正在取消打开 - " + t;
  else if (opening_)
    t = file_name(pending_path_) + (preview_ ? L" - 只读预览，Esc 取消 - " : L" - 正在打开，Esc 取消 - ") + kAppName;
  else if (replacing_ && find_timer_ && !find_cancelled_)
    t = L"正在替换，Esc 取消 - " + t;
  else if (reading_)
    t = (editor_->dirty() ? L"*" : L"") + document_name() + L" - 阅读模式 - " + kAppName;
  else if (reading_pending_ && !reading_cancelled_)
    t = (outline_wanted_ ? L"正在生成大纲，Esc 取消 - " : L"正在生成阅读视图，Esc 取消 - ") + t;
  std::wstring badge = reading_ ? L"阅读 · 只读" : L"源码";
  if (opening_)
    badge = preview_ ? L"只读预览" : L"正在打开…";
  else if (!reading_ && reading_pending_ && !reading_cancelled_)
    badge = outline_wanted_ ? L"正在生成大纲…" : L"正在生成阅读视图…";
  else if (editor_->dirty())
    badge += L" · 未保存";
  view_.set_badge(std::move(badge));
  ::SetWindowTextW(hwnd_, t.c_str());
}

void MainWindow::update_scrollbar() {
  const uint64_t lines = displayed().buffer().line_count();
  SCROLLINFO si{};
  si.cbSize = sizeof si;
  si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
  si.nMin = 0;
  si.nMax = 1000000;
  const double frac = lines > 1 ? static_cast<double>(view_.top_line()) / static_cast<double>(lines - 1) : 0.0;
  const double page = std::min(1.0, static_cast<double>(view_.page_rows()) / static_cast<double>(lines));
  si.nPage = static_cast<UINT>(page * 1000000.0);
  si.nPos = static_cast<int>(frac * (1000000.0 - si.nPage));
  ::SetScrollInfo(hwnd_, SB_VERT, &si, TRUE);
}

void MainWindow::begin_composition() {
  cancel_find();
  stay_in_source();  // what is composed goes in there
  if (!reading_) {  // painted first: only then the caret has a place
    view_.ensure_caret_visible();
    update_scrollbar();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
    ::UpdateWindow(hwnd_);
  }
  update_ime();
}

void MainWindow::update_ime() {
  if (::GetFocus() != hwnd_) return;
  const POINT p = view_.caret_point_px();
  if (const int height = static_cast<int>(view_.natural_height_px()); height != caret_height_)
    ::CreateCaret(hwnd_, nullptr, 2, caret_height_ = height);  // system caret for IME/a11y
  ::SetCaretPos(p.x, p.y);
  HIMC imc = ::ImmGetContext(hwnd_);
  if (!imc) return;
  COMPOSITIONFORM cf{};
  cf.dwStyle = CFS_POINT;
  cf.ptCurrentPos = p;
  ::ImmSetCompositionWindow(imc, &cf);
  CANDIDATEFORM cand{};
  cand.dwStyle = CFS_CANDIDATEPOS;
  cand.ptCurrentPos = {p.x, p.y + static_cast<LONG>(view_.natural_height_px())};
  ::ImmSetCandidateWindow(imc, &cand);
  LOGFONTW lf{};
  lf.lfHeight = -static_cast<LONG>(view_.font_size() * static_cast<float>(::GetDpiForWindow(hwnd_)) / 96.0f);
  lf.lfCharSet = DEFAULT_CHARSET;
  wcscpy(lf.lfFaceName, L"Microsoft YaHei");
  ::ImmSetCompositionFontW(imc, &lf);
  ::ImmReleaseContext(hwnd_, imc);
}

void MainWindow::on_key(WPARAM vk) {
  const bool ctrl = key_down(VK_CONTROL), shift = key_down(VK_SHIFT);
  if (opening_) {
    if (vk == VK_ESCAPE) return cancel_open();
    if (!preview_ || vk == VK_DELETE || vk == VK_BACK) return;
  }
  Editor& e = displayed();
  bool vertical = false;
  if (reading_ && vk == VK_RETURN) {
    if (!activate_link(e.caret())) ::MessageBeep(MB_ICONWARNING);
    return;
  }
  switch (vk) {
    case VK_ESCAPE:
      cancel_find();
      cancel_reading();
      return;
    case VK_LEFT: ctrl ? e.move_word_left(shift) : e.move_left(shift); break;
    case VK_RIGHT: ctrl ? e.move_word_right(shift) : e.move_right(shift); break;
    case VK_UP:
    case VK_DOWN:
      if (ctrl) {
        view_.scroll_rows(vk == VK_UP ? -1 : 1);
        update_scrollbar();
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        return;
      }
      e.set_caret(view_.offset_rows_away(e.caret(), vk == VK_UP ? -1 : 1), shift);
      vertical = true;
      break;
    case VK_PRIOR:
    case VK_NEXT: {
      const int rows = std::max(1, view_.rows_that_fit(vk == VK_PRIOR) - 1);
      const bool shown = view_.side_of(e.caret()) == 0;
      e.set_caret(view_.offset_rows_away(e.caret(), vk == VK_PRIOR ? -rows : rows), shift);
      view_.scroll_rows(vk == VK_PRIOR ? -rows : rows);
      // Higher rows on the new page leave room for fewer: then the caret gives way, not the page.
      while (shown && view_.side_of(e.caret()) > 0) {
        const auto end = view_.row_end();
        const auto up = view_.offset_rows_away(e.caret(), -1);
        if (up == e.caret() || view_.side_of(up) < 0) {  // a row higher than the page stays at the top
          view_.set_row_end(end);
          break;
        }
        e.set_caret(up, shift);
      }
      vertical = true;
      break;
    }
    case VK_HOME: ctrl ? e.move_doc_start(shift) : e.move_line_start(shift); break;
    case VK_END: ctrl ? e.move_doc_end(shift) : e.move_line_end(shift); break;
    case VK_DELETE:
    case VK_BACK:
      if (reading_ || arriving_) {
        ::MessageBeep(MB_ICONWARNING);
        return;
      }
      if (vk == VK_DELETE) e.delete_forward();
      else if (e.backspace_pair() == EditResult::NoChange) ::MessageBeep(MB_OK);
      break;
    default:
      return;
  }
  if (!vertical) view_.reset_preferred_x();
  after_edit();
}

void MainWindow::on_char(wchar_t ch, bool typed) {
  const bool pair = std::exchange(ime_return_, !typed && ch == L'\r');
  if (!typed && ch == L'\n') {
    if (pair) return;
    ch = L'\r';
  }
  if (opening_ || reading_ || arriving_) {
    // Enter in reading mode was handled as a key: it opens the link under the caret.
    if (ch >= 0x20 || (ch == L'\r' && !reading_) || ch == L'\t') ::MessageBeep(MB_ICONWARNING);
    return;
  }
  if (ch >= 0xD800 && ch <= 0xDBFF) {  // high surrogate: wait for its pair
    cancel_find();  // A timer can fire before the low surrogate arrives.
    high_surrogate_ = ch;
    return;
  }
  std::u16string units;
  if (ch >= 0xDC00 && ch <= 0xDFFF) {
    if (!high_surrogate_) return;
    units = {static_cast<char16_t>(high_surrogate_), static_cast<char16_t>(ch)};
  } else if (ch == L'\r') {
    high_surrogate_ = 0;
    if (!typed || key_down(VK_SHIFT)) editor_->newline();
    else editor_->newline_continued();
    view_.reset_preferred_x();
    after_edit();
    return;
  } else if (ch == L'\t' || ch >= 0x20) {
    if (ch == 0x7F || (typed && ch == L'\t' && key_down(VK_CONTROL))) return;  // Ctrl+Backspace, Ctrl+I
    units = {static_cast<char16_t>(ch)};
  } else {
    return;  // control characters (backspace is handled on WM_KEYDOWN; Ctrl shortcuts by accelerators)
  }
  high_surrogate_ = 0;
  const std::string text = encode_utf8(units);
  const auto result = !typed         ? editor_->insert_typed(text)
                      : ch != L'\t' ? editor_->type(text)
                      : key_down(VK_SHIFT) ? editor_->outdent()
                                           : editor_->tab();
  if (result == EditResult::Rejected) ::MessageBeep(MB_ICONWARNING);
  view_.reset_preferred_x();
  after_edit();
}

void MainWindow::on_command(int id) {
  if (opening_ && id != ID_FILE_EXIT) {
    ::MessageBeep(MB_ICONWARNING);
    return;
  }
  // Cancel before a modal command can run a nested message loop.
  cancel_find();
  Editor& e = *editor_;
  if (reading_ || arriving_) {
    switch (id) {
      case ID_EDIT_UNDO: case ID_EDIT_REDO: case ID_EDIT_CUT: case ID_EDIT_PASTE: case ID_EDIT_FIND:
      case ID_EDIT_REPLACE: case ID_EDIT_FIND_NEXT: case ID_EDIT_FIND_PREV: case ID_EDIT_GOTO:
      case ID_EDIT_CODE_BLOCK:
        ::MessageBeep(MB_ICONWARNING);  // reading text is not a second editable document
        return;
    }
  }
  switch (id) {
    case ID_FILE_NEW: return cmd_new();  // nothing changes in this window: its view stays where it is
    case ID_FILE_OPEN: return cmd_open();
    case ID_FILE_RECOVER: check_drafts(false); return;
    case ID_FILE_FORGET:
      if (!places_key_ || forget_places(places_key_)) message(L"已清除所有文件的位置记录。\n以后关闭文件时会重新记录。", MB_ICONINFORMATION);
      else message(L"无法清除位置记录，请稍后重试。");
      return;
    case ID_FILE_SAVE: save(); after_edit(); return;  // the caret stays where it is drawn
    case ID_FILE_SAVE_AS: save_as(); break;
    case ID_FILE_EXIT: ::SendMessageW(hwnd_, WM_CLOSE, 0, 0); return;
    case ID_EDIT_UNDO: if (!e.undo()) ::MessageBeep(MB_OK); break;
    case ID_EDIT_REDO: if (!e.redo()) ::MessageBeep(MB_OK); break;
    case ID_EDIT_CODE_BLOCK: if (e.insert_code_block() == EditResult::Rejected) ::MessageBeep(MB_ICONWARNING); break;
    case ID_EDIT_CUT: cmd_copy(true); break;
    case ID_EDIT_COPY: cmd_copy(false); return;
    case ID_EDIT_PASTE: cmd_paste(); break;
    case ID_EDIT_SELECT_ALL: displayed().select_all(); after_edit(false); return;
    case ID_EDIT_FIND: cmd_find_dialog(); return;
    case ID_EDIT_REPLACE: cmd_find_dialog(true); return;
    case ID_EDIT_FIND_NEXT: cmd_find_next(true); return;
    case ID_EDIT_FIND_PREV: cmd_find_next(false); return;
    case ID_EDIT_GOTO: cmd_goto_line(); return;
    case ID_VIEW_WRAP: {
      view_.set_wrap(!view_.wrap());
      if (reading_) source_shift_.reset();
      save_setting(L"Wrap", view_.wrap());
      ::CheckMenuItem(menu_, ID_VIEW_WRAP, view_.wrap() ? MF_CHECKED : MF_UNCHECKED);
      break;
    }
    case ID_VIEW_NUMBERS:
      view_.set_line_numbers(!view_.line_numbers());
      save_setting(L"LineNumbers", view_.line_numbers());
      ::CheckMenuItem(menu_, ID_VIEW_NUMBERS, view_.line_numbers() ? MF_CHECKED : MF_UNCHECKED);
      view_.reset_preferred_x();
      after_edit(false);  // the view stays where it is, even away from the caret
      return;
    case ID_VIEW_THEME_SYSTEM:
    case ID_VIEW_THEME_LIGHT:
    case ID_VIEW_THEME_DARK: choose_theme(static_cast<DWORD>(id - ID_VIEW_THEME_SYSTEM)); return;
    case ID_VIEW_SPACING: case ID_VIEW_SPACING + 1: case ID_VIEW_SPACING + 2: case ID_VIEW_SPACING + 3:
      choose_spacing(static_cast<UINT>(id - ID_VIEW_SPACING));
      save_setting(L"LineSpacing", static_cast<DWORD>(view_.line_spacing()));
      view_.reset_preferred_x();
      after_edit(false);
      return;
    case ID_VIEW_WIDTH: case ID_VIEW_WIDTH + 1: case ID_VIEW_WIDTH + 2: case ID_VIEW_WIDTH + 3:
      choose_reading_width(static_cast<UINT>(id - ID_VIEW_WIDTH));
      save_setting(L"ReadingWidth", static_cast<DWORD>(view_.reading_width()));
      view_.reset_preferred_x();
      after_edit(false);
      return;
    case ID_VIEW_SOURCE_FONT: cmd_font(true); return;
    case ID_VIEW_READING_FONT: cmd_font(false); return;
    case ID_VIEW_DEFAULTS:
      ::RegDeleteTreeW(HKEY_CURRENT_USER, settings_key_);
      load_settings(false);  // even where the key cannot be deleted
      view_.reset_preferred_x();
      after_edit(false);  // the view stays where it is, even away from the caret
      return;
    case ID_VIEW_ZOOM_IN: zoom(1); break;
    case ID_VIEW_ZOOM_OUT: zoom(-1); break;
    case ID_VIEW_ZOOM_RESET: zoom(0); break;
    case ID_VIEW_READING: cmd_reading(); return;
    case ID_VIEW_OUTLINE: cmd_outline(); return;
    case ID_VIEW_STATS: cmd_stats(); return;
    case ID_HELP_ABOUT: {
      message(L"markdow " MARKDOW_VERSION_W L"（" MARKDOW_COMMIT_W L"）\n\n面向超大文档的原生 Markdown 编辑器。\n首版内测：源码编辑与只读阅读模式。\n\n本地草稿以明文保存在 %LOCALAPPDATA%\\markdow\\recovery。\n原文件仍需手动保存。",
              MB_ICONINFORMATION);
      return;
    }
    default: return;
  }
  view_.reset_preferred_x();
  after_edit();
}

// ---- local drafts ------------------------------------------------------------------------------

void MainWindow::start_recovery(std::string local, bool ask) {
  if (journal_) return;
  draft_root_ = std::move(local);
  journal_.emplace(*editor_);
  if (!ask) return;
  if (opening_) deferred_recovery_ = true;
  else check_drafts(true);
}

void MainWindow::forget(platform::DraftFile::Handle& file) {
  if (!file) return;
  const bool removed = file->discard();
  file.reset();
  if (!removed) message(L"无法清理本地草稿。记录可能仍保留在本机，请检查文件权限。");
}

void MainWindow::clear_drafts() {
  if (journal_) journal_->reset();
  draft_revision_ = editor_->revision();
  recovered_from_.reset();
  draft_failed_ = false;
  draft_result_.reset();
  forget(writer_);
  forget(recovery_);
}

void MainWindow::sync_draft() {
  if (!journal_ || !editor_->last_edit() || draft_revision_ == editor_->revision()) return;
  draft_revision_ = editor_->revision();
  if (!editor_->dirty() && !writer_) return;
  draft_result_.reset();  // this one says how it stands
  auto result = JournalResult::Failed;
  try {
    if (!writer_) writer_ = platform::DraftFile::create(draft_root_);
    if (writer_) {
      DraftOrigin origin;
      if (recovered_from_) {
        origin = *recovered_from_;
      } else if (!path_.empty()) {
        origin.path = platform::win32::from_utf16(platform::win32::to_win_path(to_utf8(path_)));
        origin.disk = saved_disk_;
      }
      const auto store = [file = writer_.get(), wait = draft_wait_ms_, fails = draft_fails_](bool full, const RecoveryJournal::Emit& emit) {
        if (full && wait) ::Sleep(wait);
        return !(full && fails) && file->commit(full, emit);
      };
      result = editor_->buffer().size() < kDraftBehindBytes ? journal_->sync(origin, store)
                                                            : journal_->sync_behind(origin, store, kFindSnapshotBytes, [window = hwnd_] { ::PostMessageW(window, kDraftDone, 0, 0); });
    }
  } catch (const std::bad_alloc&) {
    journal_->reset();
  }
  if (result == JournalResult::Pending && !::SetTimer(hwnd_, kDraftTimer, 50, nullptr)) {
    journal_->reset();  // nobody would collect it
    result = JournalResult::Failed;
  }
  draft_written(result);
}

void MainWindow::collect_draft() {
  // Edits are written also while one of our dialogs is open. Only what may show a message waits until it is closed.
  if (journal_ && journal_->pending())
    if (const auto result = journal_->poll(); result != JournalResult::Pending) draft_result_ = result;
  const bool pending = journal_ && journal_->pending();
  if (!pending && (!draft_result_ || ::IsWindowEnabled(hwnd_))) {
    ::KillTimer(hwnd_, kDraftTimer);
    if (const auto result = std::exchange(draft_result_, std::nullopt)) draft_written(*result);
  }
}

void MainWindow::draft_written(JournalResult result) {
  if (result == JournalResult::Pending || result == JournalResult::Unchanged) return;
  if (result != JournalResult::Failed) {
    draft_failed_ = false;
    forget(recovery_);  // The replacement has been committed, even if the original no longer exists.
  } else if (!draft_failed_) {
    draft_failed_ = true;
    message(L"本地草稿写入失败，最新修改可能无法恢复。请手动保存，并检查可用空间和权限。");
  }
}

void MainWindow::check_drafts(bool startup) try {
  if (!startup) leave_reading();  // at the start a file may be on its way back to it
  if (!journal_) return;
  auto ids = platform::DraftFile::list(draft_root_);
  if (!ids) {
    message(L"无法访问本地草稿目录。请检查权限并及时手动保存。");
    return;
  }
  bool found = false;
  for (const auto& id : *ids) {
    if ((writer_ && writer_->id() == id) || (recovery_ && recovery_->id() == id)) continue;
    auto claimed = platform::DraftFile::claim(draft_root_, id);
    if (!claimed) {
      if (claimed.error() == platform::DraftAccess::Unavailable) {
        found = true;
        message(L"无法访问一份本地草稿，已保留记录。请稍后重试。");
      }
      continue;
    }
    found = true;
    auto& file = *claimed;
    auto source = file->open_source();
    if (!source) {
      message(L"无法读取本地草稿，记录可能已变化或正在使用。请稍后重试。");
      continue;
    }
    auto draft = recover_draft(std::move(source));
    if (!draft && draft.error() != DraftError::Invalid) {
      message(L"读取草稿失败或可用内存不足，已保留记录。请稍后重试。");
      continue;
    }
    const auto discard = [&] {
      if (message(L"永久删除这份本地草稿？删除后将无法再从它恢复。",
                  MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES) forget(file);
    };
    if (!draft) {
      if (message(L"这份草稿没有完整的底本，无法恢复。\n" + to_wide(file->path()) +
                  L"\n是否放弃这份记录？", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES)
        discard();
      continue;
    }

    const auto& origin = draft->origin;
    std::wstring prompt = L"发现未保存的本地草稿。\n";
    if (origin.path.empty()) {
      prompt += L"未命名文档";
    } else {
      const auto now = platform::file_version(origin.path);
      prompt += to_wide(origin.path);
      if (now.state == platform::FileState::Missing) prompt += L"\n原文件已删除或移走。";
      else if (now.state != platform::FileState::Present) prompt += L"\n无法核对原文件。";
      else if (!origin.disk.matches(now)) prompt += L"\n原文件已变化。";
    }
    prompt += L"\n可恢复 " + std::to_wstring(draft->source->size()) + L" 字节，草稿 " + to_wide(id.substr(0, 8));
    if (file->has_unpublished_replacement())
      prompt += L"\n另有未完成的草稿更新。当前恢复的是上次保存的草稿，可能缺少最近的修改。";
    if (draft->tail == DraftTail::Truncated) prompt += L"\n记录尾部被截断，只能恢复到最后一次完整记录。";
    if (draft->tail == DraftTail::Damaged) prompt += L"\n记录尾部损坏，只能恢复到最后一次完整记录。";
    prompt += L"\n\n是否恢复为未保存副本？原文件将保持不变。\n选择“否”可放弃草稿，选择“取消”稍后处理。";
    int answer = message(prompt, MB_YESNOCANCEL | MB_ICONQUESTION | MB_DEFBUTTON3);
    if (answer == IDNO) discard();
    if (answer != IDYES) continue;
    if (!confirm_discard()) return;
    leave_reading();
    if (!editor_->restore(*draft)) {
      message(L"无法载入草稿。原文档和草稿均已保留。");
      return;
    }
    path_.clear();
    saved_disk_ = {};
    notified_disk_.reset();
    clear_drafts();
    recovered_from_ = std::move(draft->origin);
    recovery_ = std::move(file);
    view_.scroll_to_line(0);
    view_.reset_preferred_x();
    after_edit();
    return;
  }
  if (!startup && !found) message(L"没有待恢复的本地草稿。", MB_ICONINFORMATION);
} catch (const std::bad_alloc&) {
  message(L"可用内存不足，无法完成草稿检查。请稍后重试。");
}

// ---- files -------------------------------------------------------------------------------------

bool MainWindow::confirm_discard() {
  if (!editor_->dirty() && !notified_disk_) return true;
  const std::wstring q = L"是否保存对“" + document_name() + L"”的更改？";
  switch (message(q, MB_YESNOCANCEL | MB_ICONQUESTION)) {
    case IDYES: return save();
    case IDNO: return true;
    default: return false;
  }
}

void MainWindow::cmd_new() {
  if (!blank() && !start_with({})) message(L"无法打开新窗口，请稍后重试。");
}

void MainWindow::cmd_open() {
  std::vector<wchar_t> buf(32768, L'\0');
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof ofn;
  ofn.hwndOwner = hwnd_;
  ofn.lpstrFilter = L"Markdown (*.md;*.markdown;*.txt)\0*.md;*.markdown;*.txt\0所有文件 (*.*)\0*.*\0";
  ofn.lpstrFile = buf.data();
  ofn.nMaxFile = static_cast<DWORD>(buf.size());
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;
  if (::GetOpenFileNameW(&ofn)) open_documents({buf.data()});
}

bool MainWindow::open_path(const std::wstring& path) {
  if (opening_) {
    ::MessageBeep(MB_ICONWARNING);
    return false;
  }
  cancel_find();
  if (!confirm_discard()) return false;
  // A relative path, from the command line, would not lead to the pictures.
  const auto absolute = platform::win32::full_path(path);
  const bool ok = load(absolute.empty() ? path : absolute);
  after_edit(false);  // the view is where it was in that file, even away from the caret
  return ok;
}

void MainWindow::text_error(const std::wstring& path, TextInputResult result) {
  const auto offset = std::to_wstring(result.offset);
  switch (result.error) {
    case TextInputError::UnsupportedEncoding:
      message(L"文件使用 UTF-16 或 UTF-32 编码，仅支持 UTF-8。\n" + path);
      break;
    case TextInputError::Binary:
      message(L"文件在字节偏移 " + offset + L" 处包含 NUL，未打开。\n" + path);
      break;
    case TextInputError::InvalidUtf8:
      message(L"文件在字节偏移 " + offset + L" 处包含无效 UTF-8，未打开。\n" + path);
      break;
    default:
      message(L"读取文件失败。\n" + path);
      break;
  }
}

void MainWindow::end_preview(bool adopt) {
  if (adopt && preview_) {
    editor_->set_caret(preview_->anchor(), false);
    editor_->set_caret(preview_->caret(), true);
  }
  if (!preview_ && !adopt) return;
  const float shift = view_.shift();
  view_.set_editor(editor_.get());
  if (adopt && preview_) view_.set_shift(shift);
  if (adopt && !preview_) view_.scroll_to_line(0);
  else if (adopt) view_.scroll_to_line(view_.top_line(), view_.top_row());
  else view_.scroll_to_line(previous_line_, previous_row_);
  view_.reset_preferred_x();
  preview_.reset();
  if (!adopt) show_styles();  // the same text as before; an adopted document has none yet
  if (dragging_) ::ReleaseCapture();
  dragging_ = false;
}

void MainWindow::cancel_open() {
  if (!opening_) return;
  opening_->cancel();
  cancelling_ = true;
  end_preview(false);
  after_edit(false);
}

void MainWindow::pump_open() {
  if (!opening_ || !::IsWindowEnabled(hwnd_) || HIWORD(::GetQueueStatus(QS_INPUT))) return;
  if (!preview_ && !cancelling_) {
    if (auto prefix = opening_->preview()) {
      try {
        auto doc = std::make_unique<Editor>([] { return std::make_unique<PieceTree>(); });
        if (doc->open(memory_source(*prefix))) {
          preview_ = std::move(doc);
          previous_line_ = view_.top_line();
          previous_row_ = view_.top_row();
          view_.set_editor(preview_.get());
          view_.scroll_to_line(0);
          view_.reset_preferred_x();
          after_edit(false);
          return;  // Allow WM_PAINT and input before the next poll, even for a fast copy.
        }
      } catch (const std::bad_alloc&) {
        // Preview is optional. Wait for the full document.
      }
    }
  }
  const auto result = opening_->poll();
  if (result.state == OpenState::Working) return;
  ::KillTimer(hwnd_, kOpenTimer);
  opening_.reset();
  auto path = std::move(pending_path_);
  opened_ = result.state == OpenState::Opened;
  // Whoever has moved in the preview already is where they want to be.
  const bool moved = preview_ && (view_.top_line() || view_.top_row() || preview_->has_selection() || preview_->caret_line() || preview_->caret_column());
  end_preview(opened_);
  if (opened_) {
    path_ = std::move(path);
    saved_disk_ = result.version;
    notified_disk_.reset();
    clear_drafts();
    if (!moved) go_to_saved_place();
  }
  after_edit(false);
  switch (result.state) {
    case OpenState::Opened:
    case OpenState::Cancelled: break;
    case OpenState::InvalidText: text_error(path, result.input); break;
    case OpenState::Changed: message(L"打开期间文件已变化，请重新打开。\n" + path); break;
    case OpenState::Stale: message(L"当前文档已修改，已停止打开。"); break;
    case OpenState::BudgetExceeded: message(L"文件索引超过内存预算，未打开。\n" + path); break;
    case OpenState::CopyFailed: message(L"无法创建编辑副本，请检查临时目录的可用空间。\n" + path); break;
    default: message(L"读取文件失败。\n" + path); break;
  }
  if (deferred_recovery_) {
    deferred_recovery_ = false;
    check_drafts(true);
  }
}

bool MainWindow::load(const std::wstring& path) {
  if (opening_) return false;
  cancel_find();
  save_place();
  leave_reading();
  high_surrogate_ = 0;
  if (dragging_) ::ReleaseCapture();
  dragging_ = false;
  const auto name = to_utf8(path);
  if (platform::file_version(name).size > (1u << 20)) {
    if (!::SetTimer(hwnd_, kOpenTimer, 15, nullptr)) {
      message(L"无法启动打开计时器。");
      return false;
    }
    try {
      pending_path_ = path;
      cancelling_ = opened_ = false;
      opening_.emplace(*editor_, name, 32ull << 20);
    } catch (const std::exception&) {
      ::KillTimer(hwnd_, kOpenTimer);
      pending_path_.clear();
      message(L"无法启动后台打开，请稍后重试。");
      return false;
    }
    update_title();
    return true;
  }
  const HCURSOR old = ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
  auto input = open_document_source(name);
  ::SetCursor(old);
  return adopt(path, std::move(input), true);
}

bool MainWindow::adopt(const std::wstring& path, DocumentSource input, bool return_to_place) {
  if (!input.source) {
    if (input.error == SourceError::CopyFailed)
      message(L"无法创建编辑副本，请检查文件读取权限和临时目录的可用空间。\n" + path);
    else if (input.error == SourceError::Changed)
      message(L"打开期间文件已变化，请重新打开。\n" + path);
    else
      message(L"无法打开文件：\n" + path);
    return false;
  }
  const bool ok = editor_->open(std::move(input.source));
  if (!ok) {
    text_error(path, editor_->last_open_result());
    return false;
  }
  path_ = path;
  saved_disk_ = input.version;
  clear_drafts();
  notified_disk_.reset();
  view_.scroll_to_line(0);
  view_.set_shift(0);
  view_.reset_preferred_x();
  after_edit(!return_to_place || !go_to_saved_place());  // the caret may have been left out of sight
  return true;
}

bool MainWindow::resolve_change(const platform::FileVersion& disk, bool saving) {
  // Remember only what we told the user, never grant permission to overwrite that version.
  notified_disk_ = disk;
  if (!editor_->dirty() && disk.state == platform::FileState::Present) {
    if (message(L"磁盘上的文件已经变化。是否重新加载？\n选择“否”将保留当前内容。\n" + path_,
                MB_YESNO | MB_ICONQUESTION) == IDYES)
      return load(path_) && !opening_;  // A queued reload cannot authorize dropping the old document.
    if (!saving) return false;
  }
  if (const auto moved = disk.state == platform::FileState::Present ? std::wstring() : platform::win32::moved_to(to_utf8(path_), saved_disk_);
      !moved.empty()) {
    if (message(L"原文件已改名或移动。是否改用新的位置？\n" + moved, MB_YESNO | MB_ICONQUESTION) == IDYES) {
      path_ = moved;
      notified_disk_.reset();
      update_title();
      if (saving && save()) return true;
      draft_revision_ = 0;  // the draft names the file
      sync_draft();
      return false;
    }
    if (!saving) return false;
  }
  const wchar_t* why = disk.state == platform::FileState::Missing ? L"原文件已删除或移走。"
                       : disk.state == platform::FileState::Unavailable ? L"无法核对原文件。"
                       : editor_->dirty() ? L"当前文档和磁盘文件都已修改。"
                                          : L"磁盘文件已经变化。";
  if (message(std::wstring(why) + L"\n已保留当前内容，是否另存为其他文件？\n" + path_,
              MB_YESNO | MB_ICONWARNING) == IDYES)
    return save_as();
  return false;
}

bool MainWindow::save() { return path_.empty() ? save_as() : save_to(path_); }

bool MainWindow::save_as() {
  if (quiet_ && !quiet_save_.empty()) return save_to(std::exchange(quiet_save_, {}));
  if (quiet_) {  // self-test: a modal dialog would block the run
    message(L"另存为需要对话框，自测中跳过。");
    return false;
  }
  std::vector<wchar_t> buf(32768, L'\0');
  const std::wstring name = path_.empty() ? L"未命名.md" : file_name(path_);
  wcsncpy(buf.data(), name.c_str(), buf.size() - 1);
  OPENFILENAMEW ofn{};
  ofn.lStructSize = sizeof ofn;
  ofn.hwndOwner = hwnd_;
  ofn.lpstrFilter = L"Markdown (*.md)\0*.md\0所有文件 (*.*)\0*.*\0";
  ofn.lpstrFile = buf.data();
  ofn.nMaxFile = static_cast<DWORD>(buf.size());
  ofn.lpstrDefExt = L"md";
  ofn.Flags = OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR;  // confirm after reading the version
  if (!::GetSaveFileNameW(&ofn)) return false;
  return save_to(buf.data());
}

namespace {
// Self-test: reading the text to be saved takes that long for each block, or fails at the third.
class SlowSource final : public ByteSource {
 public:
  SlowSource(std::shared_ptr<const ByteSource> text, DWORD ms, bool fails) : text_(std::move(text)), ms_(ms), fails_(fails) {}
  uint64_t size() const override { return text_->size(); }
  bool read_at(uint64_t at, std::span<char> out) const override {
    ::Sleep(ms_);
    return !(fails_ && at >= (2u << 20)) && text_->read_at(at, out);
  }

 private:
  std::shared_ptr<const ByteSource> text_;
  DWORD ms_;
  bool fails_;
};

constexpr int kSaveNote = 100;

// DWLP_USER is set as long as it may be cancelled.
INT_PTR CALLBACK save_proc(HWND panel, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_INITDIALOG) {
    ::SetWindowLongPtrW(panel, DWLP_USER, l);
    return TRUE;
  }
  if (m != WM_COMMAND || LOWORD(w) != IDCANCEL) return FALSE;
  if (auto* job = reinterpret_cast<DocumentSave*>(::GetWindowLongPtrW(panel, DWLP_USER))) job->cancel();
  return TRUE;
}
}  // namespace

// Saves from a snapshot on another thread. Meanwhile our windows take no input, so the text stays as it is, but they are
// painted, and after half a second a dialog shows how far it is. Nothing if that is not possible.
std::optional<DocumentSave::Result> MainWindow::save_behind(const std::string& target, const platform::FileVersion& expected, uint8_t accepted, uint64_t extra) {
  std::optional<DocumentSave> job;
  try {
    auto view = editor_->detached_snapshot(kFindSnapshotBytes);
    if (!view) return std::nullopt;
    if (save_wait_ms_ || save_fails_) view->source = std::make_shared<SlowSource>(std::move(view->source), save_wait_ms_, save_fails_);
    job.emplace(target, std::move(view->source), expected, accepted, extra);
  } catch (const std::exception&) {
    return std::nullopt;
  }
  saving_ = true;
  const bool dragging = dragging_;  // disabling the window ends that
  const HWND focus = ::GetFocus();
  std::vector<HWND> disabled;
  for (const HWND w : {hwnd_, find_dlg_, stats_dlg_})
    if (w && ::IsWindowEnabled(w)) ::EnableWindow(w, FALSE), disabled.push_back(w);
  HWND panel = nullptr;
  bool tried = false;
  std::optional<int> quit;
  std::wstring shown;
  for (const auto start = ::GetTickCount64(); !job->ready();) {
    ::MsgWaitForMultipleObjectsEx(0, nullptr, 15, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
    for (MSG msg; ::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE);) {
      const bool key = msg.message >= WM_KEYFIRST && msg.message <= WM_KEYLAST;
      if (msg.message == WM_QUIT) {
        quit = static_cast<int>(msg.wParam);
      } else if (key && (!panel || msg.wParam != VK_ESCAPE)) {
        // Who types on after Ctrl+S must not press "取消" with a space.
      } else if (!panel || !::IsDialogMessageW(panel, &msg)) {
        ::TranslateMessage(&msg);
        ::DispatchMessageW(&msg);
      }
    }
    if (!tried && ::GetTickCount64() - start >= 500) {
      tried = true;
      DlgBuilder d;
      d.dword(DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION);
      d.dword(0);
      d.v.push_back(2);  // items
      d.v.insert(d.v.end(), {0, 0, 180, 46});
      d.v.push_back(0);  // menu
      d.v.push_back(0);  // class
      d.str(L"正在保存");
      d.v.push_back(9);
      d.str(L"Microsoft YaHei UI");
      d.item(SS_LEFT | SS_NOPREFIX, 7, 7, 166, 10, kSaveNote, 0x0082, L"");
      d.item(BS_PUSHBUTTON | WS_TABSTOP, 123, 24, 50, 15, IDCANCEL, 0x0080, L"取消");
      panel = ::CreateDialogIndirectParamW(reinterpret_cast<HINSTANCE>(::GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE)),
                                           reinterpret_cast<LPCDLGTEMPLATEW>(d.v.data()), hwnd_, save_proc,
                                           reinterpret_cast<LPARAM>(&*job));
    }
    if (!panel) continue;
    const bool written = job->written() == job->size();
    const auto percent = (written ? job->compared() : job->written()) * 100 / std::max<uint64_t>(written ? job->size() - extra : job->size(), 1);
    const auto note = (written ? L"已写入，正在核对… " : L"正在写入… ") + std::to_wstring(percent) + L"%";
    if (note == shown) continue;
    if (written && ::GetWindowLongPtrW(panel, DWLP_USER)) {  // the file is being replaced
      ::SetWindowLongPtrW(panel, DWLP_USER, 0);
      ::EnableWindow(::GetDlgItem(panel, IDCANCEL), FALSE);
    }
    ::SetDlgItemTextW(panel, kSaveNote, note.c_str());
    if (std::exchange(shown, note).empty()) ::ShowWindow(panel, SW_SHOW);
    if (!save_meanwhile_.empty()) {
      test_while_saving(panel, written);
      if (const auto ms = ::GetTickCount64() - start; ms < 500) save_heard_ += " after " + std::to_string(ms) + " ms";
    }
  }
  auto result = job->finish();
  for (const HWND w : disabled) ::EnableWindow(w, TRUE);  // before the dialog goes, or another program comes to the front
  if (panel) ::DestroyWindow(panel);
  if (focus) ::SetFocus(focus);
  const int button = ::GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;  // the key state is that of the real one
  if (dragging && button_down_.value_or(::GetForegroundWindow() == hwnd_ && ::GetAsyncKeyState(button) < 0)) {
    ::SetCapture(hwnd_);
    dragging_ = true;
  }
  saving_ = false;
  if (quit) ::PostQuitMessage(*quit);
  return result;
}

// Self-test: what the user or Windows does once the dialog is there, or after the text has been written ("late-…").
void MainWindow::test_while_saving(HWND panel, bool written) {
  const bool late = save_meanwhile_.starts_with("late-");
  if (late != written) return;
  const auto what = std::exchange(save_meanwhile_, {}).substr(late ? 5 : 0);
  save_heard_ = what + (::IsWindowVisible(panel) && !::IsWindowEnabled(hwnd_) ? " shown" : " hidden");
  save_heard_ += ::IsWindowEnabled(::GetDlgItem(panel, IDCANCEL)) ? " cancel" : " fixed";
  if (what == "cancel") ::SendMessageW(panel, WM_COMMAND, IDCANCEL, 0);
  if (what == "escape") ::PostMessageW(::GetDlgItem(panel, IDCANCEL), WM_KEYDOWN, VK_ESCAPE, 0);
  if (what == "close") ::SendMessageW(hwnd_, WM_CLOSE, 0, 0);
  if (what == "endsession") save_heard_ += ::SendMessageW(hwnd_, WM_QUERYENDSESSION, 0, ENDSESSION_LOGOFF) ? " agreed" : " refused";
  if (what == "type") ::SendMessageW(hwnd_, WM_CHAR, L'z', 0), ::SendMessageW(hwnd_, WM_IME_CHAR, L'字', 0), ::SendMessageW(hwnd_, WM_COMMAND, ID_FILE_SAVE, 0), ::SendMessageW(hwnd_, WM_COMMAND, ID_EDIT_UNDO, 0);
  if (what == "space")
    for (const UINT m : {WM_KEYDOWN, WM_KEYUP}) ::PostMessageW(::GetDlgItem(panel, IDCANCEL), m, VK_SPACE, 0);
  if (what == "activate") ::SendMessageW(hwnd_, WM_ACTIVATEAPP, TRUE, 0);
  if (what == "quit") ::PostQuitMessage(7);
}

bool MainWindow::save_to(const std::wstring& path) {
  const auto target = to_utf8(path);
  const auto disk = platform::file_version(target);
  if (recovered_from_ && !recovered_from_->path.empty() &&
      (same_path(path, to_wide(recovered_from_->path)) || disk.same_file(recovered_from_->disk) ||
       disk.same_file(platform::file_version(recovered_from_->path)))) {
    message(L"为保留原件，请把恢复副本保存到其他位置。");
    return false;
  }
  const bool bound = !path_.empty() && (same_path(path, path_) || disk.same_file(saved_disk_) ||
                                         disk.same_file(platform::file_version(to_utf8(path_))));
  if (bound && !saved_disk_.matches(disk)) return resolve_change(disk, true);
  if (!bound && open_elsewhere(platform::win32::full_path(path))) {
    message(L"此文件正在另一个 markdow 窗口中打开，没有保存。\n请选择其他位置，或先关闭那个窗口。\n" + path);
    return false;
  }
  if (!bound && disk.state == platform::FileState::Present &&
      message(L"此文件已存在。是否替换？\n" + path, MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
    return false;

  const TextBuffer& b = editor_->buffer();
  const auto revision = editor_->revision();
  platform::SaveResult r;
  platform::FileVersion written;
  const auto extra = platform::extra_bytes(target);
  for (uint8_t accepted = 0;; accepted |= r.lost) {
    if (auto behind = b.size() + extra >= kSaveBehindBytes ? save_behind(target, bound ? saved_disk_ : disk, accepted, extra) : std::nullopt) {
      if (behind->cancelled) return false;
      r = std::move(behind->save);
      if (editor_->revision() == revision) written = behind->written;  // else it is not the text of the file
    } else {
      const HCURSOR old = ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
      r = platform::save_file(target, b.size(), [&](uint64_t off, std::span<char> out) { return b.read_exact(off, out); },
                              bound ? saved_disk_ : disk, accepted);
      if (r.error == platform::SaveError::None) written = verified_version(target, b);
      ::SetCursor(old);
    }
    if (r.error != platform::SaveError::Unkept) break;
    if (message(L"保存后无法保留原文件的下列内容。\n" + path + L"\n\n" + to_wide(r.detail) +
                L"\n\n仍要保存吗？" + (r.lost & platform::kLostAccess ? L"保存后的文件使用所在文件夹的权限，能访问它的人可能变多。" : L""), MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES)
      return false;
    if (editor_->revision() != revision) return bound && !editor_->dirty();  // the session was to end meanwhile: saved then, but to its own file
  }
  if (r.error == platform::SaveError::Conflict && bound)
    return resolve_change(platform::file_version(to_utf8(path_)), true);
  if (r.error != platform::SaveError::None) {
    // ADR-0004 §5: the original stays unchanged and the document stays unsaved; offer Save As.
    const std::wstring why = to_wide(r.detail);
    if (message(L"保存失败，原文件未改动：\n" + path + L"\n\n" + why + L"\n\n要另存为其他位置吗？",
                MB_YESNO | MB_ICONERROR) == IDYES && !quiet_)
      return save_as();
    return false;
  }
  if (written.state != platform::FileState::Present) {
    message(L"文件已写入，但无法确认磁盘内容与当前文档一致。已保留编辑状态，请核对文件或另存为。\n" + path);
    return false;
  }
  if (!same_path(path, path_)) save_place();  // of the file that this window leaves, also for a hard link to it
  path_ = path;
  saved_disk_ = written;
  notified_disk_.reset();
  // Saving changes the revision but not the text: a reading view of that text stays current.
  const bool reading_current = reading_ && editor_->revision() == reading_revision_;
  editor_->mark_saved();
  if (reading_current) reading_revision_ = editor_->revision();
  if (styled_revision_ + 1 == editor_->revision()) styled_revision_ = editor_->revision();
  if (stats_revision_ + 1 == editor_->revision()) stats_revision_ = editor_->revision();
  if (drag_editor_ == editor_.get() && drag_revision_ + 1 == editor_->revision()) drag_revision_ = editor_->revision();
  clear_drafts();
  update_title();
  ::InvalidateRect(hwnd_, nullptr, FALSE);
  return true;
}

// ---- clipboard ---------------------------------------------------------------------------------

void MainWindow::cmd_copy(bool cut) {
  const Editor& shown = displayed();  // reading text in reading mode; cut never gets here then
  if (!shown.has_selection()) return;
  if (shown.sel_end() - shown.sel_start() > kMaxPasteBytes) {
    message(L"选区超过 64 MiB，无法放入剪贴板。");
    return;
  }
  const std::wstring w = to_wide(shown.selected_text());
  if (!::OpenClipboard(hwnd_)) return;
  ::EmptyClipboard();
  HGLOBAL g = ::GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
  if (g) {
    if (auto* p = static_cast<wchar_t*>(::GlobalLock(g))) {
      std::copy(w.begin(), w.end(), p);
      p[w.size()] = 0;
      ::GlobalUnlock(g);
      if (::SetClipboardData(CF_UNICODETEXT, g)) g = nullptr;
    }
    if (g) ::GlobalFree(g);
  }
  ::CloseClipboard();
  if (cut && g) {  // the clipboard did not take the text: keep it in the document
    message(L"无法写入剪贴板，未剪切。");
    return;
  }
  if (cut) {
    std::string ignored;
    editor_->cut(&ignored);
  }
}

constexpr wchar_t kImageLimit[] = L"图片超过上限（文件 8 MiB、每边 8192 像素、共约 839 万像素）";

std::string MainWindow::image_name() const {
  SYSTEMTIME t;
  ::GetLocalTime(&t);
  char name[40];
  std::snprintf(name, sizeof name, "image-%04u%02u%02u-%02u%02u%02u", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
  return name;
}

// Pictures live beside the document, so it needs a place first. False: the user gave none.
bool MainWindow::place_for_images() {
  if (!path_.empty()) return true;
  message(L"图片保存在文档所在的文件夹中，请先保存文档。", MB_ICONINFORMATION);
  return save_as() && !path_.empty();
}

// The link to a new file, or why there is none. The file stays when the edit is undone: it is the user's from now on.
std::expected<std::string, std::wstring> MainWindow::store_link(std::span<const char> bytes, const std::string& name,
                                                                const std::string& alt) {
  const auto stored = store_image(to_utf8(path_), name, bytes);
  if (stored) return image_link(alt, *stored);
  const std::wstring detail = to_wide(stored.error().detail);
  switch (stored.error().error) {
    case StoreError::Limit: return std::unexpected(kImageLimit);
    case StoreError::Directory: return std::unexpected(L"无法在文档所在的文件夹中使用 assets 文件夹");
    case StoreError::Write: return std::unexpected(L"无法写入图片" + (detail.empty() ? L"" : L"（" + detail + L"）"));
    case StoreError::Unreadable:
      return std::unexpected(L"此位置的图片无法在阅读模式中打开（例如 U 盘、网络位置，或 assets 是链接）");
    case StoreError::Kept: return std::unexpected(L"图片已存为 " + detail + L"，但无法读回核对，没有插入链接");
    case StoreError::Format: break;
  }
  return std::unexpected(L"不是可用的 PNG 或 JPEG 图片");
}

// Every link to a new picture goes in here, so that on_drop() knows that the user may still see the text without it.
void MainWindow::insert_links(const std::string& links, std::optional<uint64_t> offset) {
  if (offset) editor_->set_caret(*offset, false);
  if (editor_->insert(links) == EditResult::Rejected) message(L"无法插入图片链接；图片已在 assets 文件夹中。");
  images_unseen_ = true;
}

// Copies the files and puts their links at `offset`, else in place of the selection. False: the text is as it was.
bool MainWindow::insert_image_files(const std::vector<std::wstring>& files, std::optional<uint64_t> offset) {
  if (files.size() > 20) {  // the window does not answer meanwhile
    message(L"一次最多插入 20 个图片文件，没有插入。");
    return false;
  }
  if (!place_for_images()) return false;
  std::string links;
  std::wstring failures;
  size_t failed = 0;
  const HCURSOR old = ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
  for (const auto& file : files) {
    const std::filesystem::path path(file);
    const std::string name = to_utf8(path.stem().wstring());
    std::expected<std::string, std::wstring> link = std::unexpected(L"无法读取");
    try {
      const auto source = platform::open_file_source(to_utf8(file));
      if (!source) {
      } else if (source->size() > md::ImageLimits{}.bytes) {
        link = std::unexpected(kImageLimit);
      } else if (std::string bytes(static_cast<size_t>(source->size()), '\0'); source->read_at(0, bytes)) {
        if (win32::sound_picture(bytes)) link = store_link(bytes, name, name);
        else link = std::unexpected(L"不是可用的 PNG 或 JPEG 图片");
      }
    } catch (const std::bad_alloc&) {
      link = std::unexpected(L"内存不足");
    }
    if (link) {
      links += (links.empty() ? "" : " ") + *link;
    } else if (++failed <= 10) {
      failures += L"\n" + path.filename().wstring() + L"：" + link.error();
    }
  }
  ::SetCursor(old);
  if (!links.empty()) insert_links(links, offset);
  if (failed > 10) failures += L"\n……另有 " + std::to_wstring(failed - 10) + L" 个";
  if (failed) message(L"有 " + std::to_wstring(failed) + L" 个文件没有插入：" + failures);
  return !links.empty();
}

namespace {
std::vector<std::wstring> files_of(HDROP drop) {
  std::vector<std::wstring> files(::DragQueryFileW(drop, 0xffffffff, nullptr, 0));
  for (UINT i = 0; i < files.size(); ++i) {
    files[i].resize(::DragQueryFileW(drop, i, nullptr, 0) + 1);
    files[i].resize(::DragQueryFileW(drop, i, files[i].data(), static_cast<UINT>(files[i].size())));
  }
  return files;
}

bool is_image(const std::wstring& file) {
  const std::wstring ext = std::filesystem::path(file).extension().wstring();
  for (const wchar_t* known : {L".png", L".jpg", L".jpeg"})
    if (::CompareStringOrdinal(ext.c_str(), -1, known, -1, TRUE) == CSTR_EQUAL) return true;
  return false;
}
}  // namespace

bool MainWindow::blank() const {
  const auto history = editor_->history_bytes();
  return path_.empty() && expected_path_.empty() && !opening_ && !reading_ && !find_dlg_ && !editor_->dirty() &&
         editor_->buffer().size() == 0 && !history.undo && !history.redo && ::IsWindowEnabled(hwnd_);
}

// The rules of save_to(). A file replaced on disk is still the one under our path.
bool MainWindow::has(const FileRequest& file) const {
  const bool known = file.disk.state == platform::FileState::Present;  // else do not touch our disk
  const auto is = [&](const std::wstring& path) {
    return !path.empty() &&
           (same_path(file.path, path) || (known && file.disk.same_file(platform::file_version(to_utf8(path)))));
  };
  return is(path_) || is(pending_path_) || is(expected_path_) || (!path_.empty() && file.disk.same_file(saved_disk_));
}

void MainWindow::show_up() {
  if (::IsIconic(hwnd_)) ::ShowWindow(hwnd_, SW_RESTORE);
  ::SetForegroundWindow(::GetLastActivePopup(hwnd_));  // its dialog, if one is open
  check_disk();  // no WM_ACTIVATEAPP when it was in front already
}

void MainWindow::check_disk() {
  if (opening_ || saving_ || path_.empty() || !::IsWindowEnabled(hwnd_)) return;
  const auto disk = platform::file_version(to_utf8(path_));
  if (saved_disk_.matches(disk)) notified_disk_.reset();
  else if (notified_disk_ != disk) resolve_change(disk, false);
}

bool MainWindow::on_request(const COPYDATASTRUCT& data) {
  const auto request = parse_request(data);
  if (!request) return false;
  if (request->ask == Ask::Take) {
    if (!blank() || !::IsWindowVisible(hwnd_) || !::PostMessageW(hwnd_, kOpenExpected, 0, 0)) return false;
    expected_path_ = request->path;  // the sender does not wait for the reading, or for a message about it
  } else if (!has(*request)) {
    return false;
  }
  if (request->ask == Ask::Have) return true;
  // After the answer: coming to the front can ask our user about a changed file, and the sender must not wait for that.
  ::PostMessageW(hwnd_, kShowUp, 0, 0);
  return true;
}

bool MainWindow::claim(const std::wstring& path) {
  expected_path_ = path;  // before waiting: from now on we answer for it, and are not blank
  const OpenLock lock;
  if (!hand_over(path, false)) return true;
  expected_path_.clear();
  return false;
}

void MainWindow::open_documents(std::vector<std::wstring> files) {
  if (files.size() > kMaxFiles) {
    message(L"一次最多打开 20 份文档，没有打开。");
    return;
  }
  for (auto& file : files)
    if (const auto full = platform::win32::full_path(file); !full.empty()) file = full;
  // The first one is for this window if that is blank. It is claimed before the others start, since they would take this
  // window, and read after that: a message about it must not keep them waiting.
  const bool here = !files.empty() && blank();
  const bool ours = here && claim(files[0]);
  const auto failed = start_with_each(files, here ? 1 : 0);  // each new process asks everyone, us included
  if (ours) open_path(files[0]);
  if (here) expected_path_.clear();
  if (!failed.empty()) message(failed);
}

void MainWindow::open_expected() {
  const auto path = std::exchange(expected_path_, {});
  if (path.empty()) return;
  if (blank()) {
    expected_path_ = path;  // ours while a message about it is open
    open_path(path);
    expected_path_.clear();
  } else if (!start_with(path)) {  // something was typed, or a dialog opened, in between
    message(L"无法打开文件：\n" + path);
  }
}

void MainWindow::on_drop(HDROP drop) {
  if (!drop) return;
  const auto files = files_of(drop);
  POINT at{};
  const bool inside = ::DragQueryPoint(drop, &at);  // else on the frame, in screen coordinates
  ::DragFinish(drop);
  if (!::IsWindowEnabled(hwnd_)) {  // a dialog is open: its answer must meet the document it asked about
    ::MessageBeep(MB_ICONWARNING);
    return;
  }
  std::vector<std::wstring> documents;
  std::ranges::remove_copy_if(files, std::back_inserter(documents), is_image);
  if (!documents.empty() && !opening_) {
    open_documents(std::move(documents));
  } else if (opening_ || reading_ || arriving_) {
    ::MessageBeep(MB_ICONWARNING);
  } else if (!files.empty()) {
    cancel_find();
    // While pictures are copied the window keeps its old image. What was let go over that one came for a place that
    // may now be inside a new link: it goes behind the last pictures.
    const bool late = images_unseen_ || (images_seen_ && ::GetTickCount64() - images_seen_ < 500);
    uint64_t offset = editor_->caret();
    if (inside && !late && !::IsIconic(hwnd_) && view_.status_at(at.x, at.y) == TextView::StatusPart::None) {
      ::RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);  // lay out the text as it is now
      const auto end = view_.row_end();
      offset = view_.offset_at_point(at.x, at.y);
      view_.set_row_end(end);  // the caret is not there yet
    }
    if (insert_image_files(files, offset)) view_.reset_preferred_x(), after_edit();
  }
}

void MainWindow::cmd_paste() {
  if (!::OpenClipboard(hwnd_)) return;
  std::string text;
  bool too_big = false;
  if (HANDLE h = ::GetClipboardData(CF_UNICODETEXT)) {
    // Each UTF-16 unit is at least one UTF-8 byte: refuse before converting anything over the edit limit.
    const SIZE_T units = ::GlobalSize(h) / sizeof(char16_t);
    if (units > kMaxPasteBytes + 1) {
      too_big = true;
    } else if (const auto* p = static_cast<const char16_t*>(::GlobalLock(h))) {
      size_t n = 0;  // up to the terminator, never past the block
      while (n < units && p[n] != 0) ++n;
      text = encode_utf8(std::u16string_view(p, n));
      ::GlobalUnlock(h);
    }
  }
  std::expected<std::string, md::ResourceError> image = std::unexpected(md::ResourceError::Unavailable);
  std::vector<std::wstring> files;
  if (text.empty() && !too_big) {  // text comes first, then files
    if (HANDLE h = ::GetClipboardData(CF_HDROP)) files = files_of(static_cast<HDROP>(h));
    if (!std::ranges::all_of(files, is_image)) files.clear();
  }
  if (text.empty() && !too_big && files.empty()) {
    const HCURSOR old = ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
    image = win32::clipboard_png();
    ::SetCursor(old);
  }
  ::CloseClipboard();
  if (too_big) {
    message(L"粘贴内容超过 64 MiB，已拒绝。");
    return;
  }
  if (!files.empty()) {
    insert_image_files(files);
    return;
  }
  if (image) {
    if (!place_for_images()) return;
    const HCURSOR old = ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
    const auto link = store_link(*image, quiet_ ? "image" : image_name(), "图片");
    ::SetCursor(old);
    if (link) insert_links(*link, std::nullopt);
    else message(L"没有插入图片：" + link.error() + L"。");
    return;
  }
  if (image.error() == md::ResourceError::Limit) message(L"没有插入图片：" + std::wstring(kImageLimit) + L"。");
  else if (image.error() != md::ResourceError::Unavailable) message(L"无法读取剪贴板中的图片。");
  if (text.empty()) return;
  if (editor_->insert(text) == EditResult::Rejected) message(L"粘贴内容超过 64 MiB，已拒绝。");
}

// ---- find / go to ------------------------------------------------------------------------------

UINT_PTR CALLBACK MainWindow::search_hook(HWND dialog, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_INITDIALOG) {
    const auto* fr = reinterpret_cast<const FINDREPLACEW*>(l);
    ::SetPropW(dialog, L"markdow.owner", reinterpret_cast<HANDLE>(fr->lCustData));
  } else if (m == WM_COMMAND && ((HIWORD(w) == EN_CHANGE && (LOWORD(w) == edt1 || LOWORD(w) == edt2)) ||
                                 (HIWORD(w) == BN_CLICKED && LOWORD(w) == chx2))) {
    auto* owner = static_cast<MainWindow*>(::GetPropW(dialog, L"markdow.owner"));
    if (owner) owner->cancel_find();
  } else if (m == WM_DESTROY) {
    ::RemovePropW(dialog, L"markdow.owner");
  }
  return 0;
}

void MainWindow::cmd_find_dialog(bool replace) {
  stay_in_source();
  if (find_dlg_ && replace_dialog_ != replace)
    ::SendDlgItemMessageW(find_dlg_, IDCANCEL, BM_CLICK, 0, 0);
  if (find_dlg_) {
    ::SetFocus(::GetDlgItem(find_dlg_, edt1));
    return;
  }
  replace_dialog_ = replace;
  auto query = to_wide(find_utf8_);
  const auto to = to_wide(replace_utf8_);
  if (editor_->has_selection() && editor_->sel_end() - editor_->sel_start() < 200) {
    const std::wstring sel = to_wide(editor_->selected_text());
    if (sel.find_first_of(L"\r\n") == std::wstring::npos) query = sel;
  }
  // Keep the common dialog's in/out buffers separate from the validated defaults.
  find_buf_[0] = replace_buf_[0] = 0;
  fr_ = FINDREPLACEW{};
  fr_.lStructSize = sizeof fr_;
  fr_.hwndOwner = hwnd_;
  fr_.lpstrFindWhat = find_buf_;
  fr_.wFindWhatLen = static_cast<WORD>(std::size(find_buf_));
  fr_.Flags = FR_DOWN | FR_HIDEWHOLEWORD | (find_match_case_ ? FR_MATCHCASE : 0);
  if (replace) {
    fr_.Flags |= FR_ENABLEHOOK;
    fr_.lCustData = reinterpret_cast<LPARAM>(this);
    fr_.lpfnHook = search_hook;
    fr_.lpstrReplaceWith = replace_buf_;
    fr_.wReplaceWithLen = static_cast<WORD>(std::size(replace_buf_));
  }
  find_dlg_ = replace ? ::ReplaceTextW(&fr_) : ::FindTextW(&fr_);
  if (!find_dlg_) {
    message(L"无法打开查找或替换窗口。");
    return;
  }
  // Some implementations also convert the initial buffers through ANSI. Set the controls directly.
  if (replace) {
    for (int id : {edt1, edt2}) ::SendDlgItemMessageW(find_dlg_, id, EM_SETLIMITTEXT, 32767, 0);
  }
  if (!::SetDlgItemTextW(find_dlg_, edt1, query.c_str()) ||
      (replace && !::SetDlgItemTextW(find_dlg_, edt2, to.c_str()))) {
    ::SendDlgItemMessageW(find_dlg_, IDCANCEL, BM_CLICK, 0, 0);
    message(L"无法填入查找或替换内容。");
    return;
  }
  ::ShowWindow(find_dlg_, SW_SHOW);
  ::SetFocus(::GetDlgItem(find_dlg_, edt1));
  ::SendDlgItemMessageW(find_dlg_, edt1, EM_SETSEL, 0, -1);
}

void MainWindow::cancel_find() {
  if (!find_timer_) return;
  find_cancelled_ = true;
  if (replacing_) update_title();
  tasks_->cancel(TaskKind::Search);  // Keep the timer until the snapshot has been returned.
}

void MainWindow::cmd_find_next(bool forward, std::optional<std::string_view> replacement, bool all) {
  if (opening_) return;
  if (reading_) {
    ::MessageBeep(MB_ICONWARNING);
    return;
  }
  cancel_find();
  if (find_utf8_.empty()) {
    cmd_find_dialog();
    return;
  }
  try {
    if (!tasks_) tasks_.emplace(*editor_, kFindSnapshotBytes);
    const DocumentTasks::Disk saved = path_.empty() ? std::nullopt : DocumentTasks::Disk(saved_disk_);
    const bool accepted = replacement
        ? tasks_->request_replace(saved, find_utf8_, *replacement, find_match_case_, all,
                                  [this](ReplaceResult r) noexcept { replace_result_ = r; })
        : tasks_->request_find(saved, find_utf8_, find_match_case_, forward,
                               [this](FindState state) noexcept { find_result_ = state; });
    if (!accepted) {
      message(replacement ? L"无法提交替换，请检查内容和可用内存。" : L"查找内容无效或过长。");
      return;
    }
  } catch (const std::exception&) {
    message(L"无法启动后台查找或替换，请稍后重试。");
    return;
  }
  if (!start_task_timer()) {
    tasks_->cancel(TaskKind::Search);
    message(L"无法启动查找计时器。");
    return;
  }
  find_cancelled_ = false;
  find_timer_ = true;
  replacing_ = replacement.has_value();
  replace_all_ = all;
  if (replacing_) update_title();
  pump_tasks();
}

bool MainWindow::start_task_timer() {
  if (!task_timer_) task_timer_ = ::SetTimer(hwnd_, kTaskTimer, 15, nullptr) != 0;
  return task_timer_;
}

// Each terminal event names its kind; the other kind's work stays queued or running.
void MainWindow::pump_tasks() {
  if (!task_timer_ || !::IsWindowEnabled(hwnd_) || HIWORD(::GetQueueStatus(QS_INPUT))) return;
  DocumentTasks::Disk disk;
  // Colours ignore the disk, so typing never waits for a slow one.
  if (!path_.empty() && (find_timer_ || reading_pending_)) disk = platform::file_version(to_utf8(path_));
  const auto event = tasks_->pump(false, disk);
  const bool terminal = event.kind && event.state != TaskState::Started && event.state != TaskState::Working;
  // Like find: reading ends once nothing of its kind is queued or running. A cancelled view's event is
  // dropped while a newer request still waits, and a request cancelled while queued has no event at all.
  const bool reading_done = reading_pending_ && !tasks_->busy(TaskKind::Parse);
  const bool find_done = find_timer_ && !tasks_->busy(TaskKind::Search);
  if (reading_done) reading_pending_ = false;
  if (find_done) find_timer_ = false;
  const bool styles_done = styling_ && !tasks_->busy(TaskKind::Style);
  if (styles_done) styling_ = false;
  const bool stats_done = counting_ && !tasks_->busy(TaskKind::Count);
  if (stats_done) counting_ = false;
  // Stop polling before a handler can show a message box and run a nested message loop.
  if (!find_timer_ && !reading_pending_ && !styling_ && !counting_) {
    ::KillTimer(hwnd_, kTaskTimer);
    task_timer_ = false;
  }
  if (stats_done) finish_stats(terminal && *event.kind == TaskKind::Count ? event : TaskEvent{TaskState::Cancelled});
  if (styles_done) finish_styles(terminal && *event.kind == TaskKind::Style ? event : TaskEvent{TaskState::Cancelled});
  if (reading_done)
    finish_reading(terminal && *event.kind == TaskKind::Parse ? event : TaskEvent{TaskState::Cancelled});
  // A search dropped while queued has no event of its own; only a cancelled one is dropped that way.
  if (find_done) finish_find(terminal && *event.kind == TaskKind::Search ? event : TaskEvent{TaskState::Cancelled});
}

// Colours cover the editor's own text only: reading text has its runs, and a preview has none.
void MainWindow::show_styles() {
  if (!reading_ && &displayed() == editor_.get()) view_.set_source_runs(style_runs_);
}

// Called after every change of the text. Its colours move along with one known edit; after anything else, such as
// another document, they no longer fit.
void MainWindow::sync_styles() {
  const auto now = editor_->revision();
  if (now == styled_revision_) return;
  const auto& edit = editor_->last_edit();
  const bool moved = edit && now == styled_revision_ + 1 && editor_->buffer().size() <= md::Limits{}.bytes;
  if (moved) md::shift_runs(style_runs_, edit->start, edit->removed, edit->inserted);
  else std::vector<md::StyleRun>().swap(style_runs_);
  styled_revision_ = now;
  show_styles();
  style_timer_ = ::SetTimer(hwnd_, kStyleTimer, edit ? kStyleDelayMs : 1, nullptr) != 0;
}

void MainWindow::request_styles() {
  if (opening_) return;  // The timer goes on: the text is still the editor's if the open is cancelled.
  ::KillTimer(hwnd_, kStyleTimer);
  style_timer_ = false;
  if (editor_->buffer().size() > md::Limits{}.bytes) return;
  // Without memory or a thread the text just stays as it is: colours are optional.
  try {
    if (!tasks_) tasks_.emplace(*editor_, kFindSnapshotBytes);
    styling_ = tasks_->request(TaskKind::Style, {},
                               [this](const ByteSource& source, const std::atomic_bool& stop) -> DocumentTasks::Publish {
                                 const auto doc = md::parse(source, stop);
                                 auto runs = doc ? md::source_runs(doc.document, stop) : std::unexpected(doc.error);
                                 if (!runs) runs.emplace();
                                 return [this, r = std::move(*runs)]() mutable noexcept { style_result_ = std::move(r); };
                               }) &&
               start_task_timer();
    if (styling_) pump_tasks();
  } catch (const std::exception&) {
    styling_ = false;
  }
}

void MainWindow::finish_styles(const TaskEvent& event) {
  if (event.state == TaskState::Published) {
    style_runs_ = std::move(style_result_);
    style_result_ = {};
    show_styles();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
  } else if (event.state == TaskState::Stale && !style_timer_) {
    // Saved meanwhile, or changed by an edit that is about to be synced: parse again.
    style_timer_ = ::SetTimer(hwnd_, kStyleTimer, kStyleDelayMs, nullptr) != 0;
  } else if (event.state != TaskState::Stale) {
    std::vector<md::StyleRun>().swap(style_runs_);
    show_styles();
    ::InvalidateRect(hwnd_, nullptr, FALSE);
  }
}

void MainWindow::finish_find(const TaskEvent& event) {
  if (find_cancelled_) return;
  if (replacing_) {
    update_title();
    if (event.state == TaskState::Stale) {
      message(L"文件已变化或无法核对，替换已停止。");
    } else if (event.state == TaskState::SnapshotFailed) {
      message(L"无法创建替换快照，请检查内存预算。");
    } else if (event.state != TaskState::Published) {
      message(L"后台替换失败，原文未改动。");
    } else {
      switch (replace_result_.state) {
        case ReplaceState::Replaced:
          view_.reset_preferred_x();
          after_edit();
          if (replace_all_) message(L"已替换 " + std::to_wstring(replace_result_.count) + L" 处。", MB_ICONINFORMATION);
          break;
        case ReplaceState::Unchanged: message(L"内容无变化。", MB_ICONINFORMATION); break;
        case ReplaceState::NotFound: message(L"找不到“" + to_wide(find_utf8_) + L"”。", MB_ICONINFORMATION); break;
        case ReplaceState::SelectionChanged: break;
        case ReplaceState::ReadFailed: message(L"读取失败，原文未改动。"); break;
        case ReplaceState::BudgetExceeded: message(L"替换超过内存预算，原文未改动。"); break;
        case ReplaceState::Failed: message(L"无法完成替换，原文未改动。"); break;
      }
    }
    return;
  }
  if (event.state == TaskState::Stale) {
    message(L"文件已变化或无法核对，查找已停止。");
  } else if (event.state == TaskState::SnapshotFailed) {
    message(event.error == SnapshotError::BudgetExceeded ? L"查找快照超过内存预算，查找已停止。"
                                                       : L"无法创建查找快照，请稍后重试。");
  } else if (event.state == TaskState::Failed) {
    message(L"后台查找失败，请重试。");
  } else if (event.state == TaskState::Published) {
    if (find_result_ == FindState::Found) {
      view_.reset_preferred_x();
      after_edit();
    } else if (find_result_ == FindState::NotFound) {
      message(L"找不到“" + to_wide(find_utf8_) + L"”。", MB_ICONINFORMATION);
    } else if (find_result_ == FindState::ReadFailed) {
      message(L"读取文档失败，查找已停止。");
    }
  }
}

void MainWindow::cmd_goto_line() {
  GotoState st{editor_->caret_line() + 1, editor_->buffer().line_count()};
  DlgBuilder d;
  d.dword(DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU);
  d.dword(0);
  d.v.push_back(4);  // items
  d.v.insert(d.v.end(), {0, 0, 180, 62});
  d.v.push_back(0);  // menu
  d.v.push_back(0);  // class
  d.str(L"转到行");
  d.v.push_back(9);
  d.str(L"Microsoft YaHei UI");
  d.item(SS_LEFT, 7, 7, 166, 10, 100, 0x0082, L"");
  d.item(ES_AUTOHSCROLL | ES_NUMBER | WS_BORDER | WS_TABSTOP, 7, 19, 166, 13, 101, 0x0081, L"");
  d.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 69, 40, 50, 15, IDOK, 0x0080, L"转到");
  d.item(BS_PUSHBUTTON | WS_TABSTOP, 123, 40, 50, 15, IDCANCEL, 0x0080, L"取消");
  if (::DialogBoxIndirectParamW(reinterpret_cast<HINSTANCE>(::GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE)),
                                reinterpret_cast<LPCDLGTEMPLATEW>(d.v.data()), hwnd_, goto_proc,
                                reinterpret_cast<LPARAM>(&st)) != IDOK)
    return;
  if (!editor_->goto_line(st.result)) {
    message(L"行号超出范围。", MB_ICONINFORMATION);
    return;
  }
  view_.reset_preferred_x();
  after_edit();
}

// ---- reading mode (MKD-23) ---------------------------------------------------------------------

void MainWindow::on_status_click(TextView::StatusPart part) {
  if (part == TextView::StatusPart::Badge) ::SendMessageW(hwnd_, WM_COMMAND, ID_VIEW_READING, 0);  // as Ctrl+/
  if (part == TextView::StatusPart::Position) show_stats();
}

void MainWindow::show_context_menu(LPARAM at) {
  if (opening_) {
    last_context_ = "none";
    return;
  }
  struct Item {
    const wchar_t* text;
    UINT id;
    bool editing;  // greyed in reading mode
  };
  const Item items[] = {
      {L"撤销\tCtrl+Z", ID_EDIT_UNDO, true},       {L"重做\tCtrl+Y", ID_EDIT_REDO, true},
      {L"剪切\tCtrl+X", ID_EDIT_CUT, true},        {L"复制\tCtrl+C", ID_EDIT_COPY, false},
      {L"粘贴\tCtrl+V", ID_EDIT_PASTE, true},      {L"全选\tCtrl+A", ID_EDIT_SELECT_ALL, false},
      {L"查找…\tCtrl+F", ID_EDIT_FIND, true},      {L"替换…\tCtrl+H", ID_EDIT_REPLACE, true},
      {L"大纲…\tCtrl+Shift+O", ID_VIEW_OUTLINE, false},
      {reading_ ? L"返回源码\tCtrl+/" : L"阅读模式\tCtrl+/", ID_VIEW_READING, false}};
  const auto enabled = [&](const Item& it) { return !(reading_ && it.editing); };
  if (quiet_) {
    last_context_.clear();
    UINT chosen = 0;
    for (const auto& it : items) {
      last_context_ += (last_context_.empty() ? "" : "|") + std::string(enabled(it) ? "" : "-") + to_utf8(it.text);
      if (!quiet_pick_.empty() && quiet_pick_ == it.text && enabled(it)) chosen = it.id;
    }
    quiet_pick_.clear();
    quiet_picked_ = chosen != 0;
    if (chosen) ::SendMessageW(hwnd_, WM_COMMAND, chosen, 0);
    return;
  }
  HMENU menu = ::CreatePopupMenu();
  if (!menu) return;
  for (size_t i = 0; i < std::size(items); ++i) {
    if (i == 2 || i == 6 || i == 8) ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING | (enabled(items[i]) ? 0 : MF_GRAYED), items[i].id, items[i].text);
  }
  POINT p{GET_X_LPARAM(at), GET_Y_LPARAM(at)};
  if (at == -1) {  // from the keyboard: under the caret
    p = view_.caret_point_px();
    p.y += static_cast<LONG>(view_.line_height_px());
    ::ClientToScreen(hwnd_, &p);
  }
  const UINT id = static_cast<UINT>(
      ::TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, p.x, p.y, 0, hwnd_, nullptr));
  ::DestroyMenu(menu);
  if (id) ::SendMessageW(hwnd_, WM_COMMAND, id, 0);
}

namespace {
constexpr WORD kStatsNote = 200, kStatsLabels = 201, kStatsValues = 202;
std::wstring grouped(uint64_t n) {
  std::wstring s = std::to_wstring(n);
  for (size_t i = s.size(); i > 3;) s.insert(i -= 3, 1, L',');
  return s;
}
}  // namespace

bool MainWindow::pre_translate(MSG& msg) {
  if (find_dlg_ && ::IsDialogMessageW(find_dlg_, &msg)) return true;
  if (::TranslateAcceleratorW(hwnd_, accel_, &msg)) return true;
  return stats_dlg_ && ::IsDialogMessageW(stats_dlg_, &msg);  // it has nothing to type in: Ctrl+S there saves the document
}

INT_PTR CALLBACK MainWindow::stats_proc(HWND panel, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_INITDIALOG) {
    ::SetWindowLongPtrW(panel, DWLP_USER, l);
    return TRUE;
  }
  if (m != WM_COMMAND) return FALSE;
  auto* self = reinterpret_cast<MainWindow*>(::GetWindowLongPtrW(panel, DWLP_USER));
  if (LOWORD(w) == IDOK) {
    self->count_stats();
  } else if (LOWORD(w) == IDCANCEL) {
    self->stats_dlg_ = nullptr;
    self->stats_current_ = false;
    if (self->counting_) self->tasks_->cancel(TaskKind::Count);
    ::DestroyWindow(panel);
  } else {
    return FALSE;
  }
  return TRUE;
}

void MainWindow::cmd_stats() {
  if (stats_dlg_) {
    ::SetFocus(::GetDlgItem(stats_dlg_, IDOK));
    if (!stats_current_) count_stats();
    return;
  }
  DlgBuilder d;
  d.dword(DS_MODALFRAME | DS_SETFONT | WS_POPUP | WS_CAPTION | WS_SYSMENU);
  d.dword(0);
  d.v.push_back(5);  // items
  d.v.insert(d.v.end(), {0, 0, 210, 122});
  d.v.push_back(0);  // menu
  d.v.push_back(0);  // class
  d.str(L"文档统计");
  d.v.push_back(9);
  d.str(L"Microsoft YaHei UI");
  d.item(SS_LEFT | SS_NOPREFIX | SS_ENDELLIPSIS, 7, 7, 196, 10, kStatsNote, 0x0082, L"");
  d.item(SS_LEFT, 7, 22, 50, 74, kStatsLabels, 0x0082, L"中文字符\n英文单词\n总字符\n行数\n字节\n编码\n换行符");
  d.item(SS_RIGHT, 57, 22, 146, 74, kStatsValues, 0x0082, L"");
  d.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 93, 100, 56, 15, IDOK, 0x0080, L"重新统计");
  d.item(BS_PUSHBUTTON | WS_TABSTOP, 153, 100, 50, 15, IDCANCEL, 0x0080, L"关闭");
  stats_dlg_ = ::CreateDialogIndirectParamW(reinterpret_cast<HINSTANCE>(::GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE)),
                                            reinterpret_cast<LPCDLGTEMPLATEW>(d.v.data()), hwnd_, stats_proc,
                                            reinterpret_cast<LPARAM>(this));
  if (!stats_dlg_) {
    message(L"无法打开统计窗口。");
    return;
  }
  // Over the lower right corner of the text, away from where a line starts.
  RECT text, size;
  ::GetClientRect(hwnd_, &text);
  ::MapWindowPoints(hwnd_, nullptr, reinterpret_cast<POINT*>(&text), 2);
  ::GetWindowRect(stats_dlg_, &size);
  const LONG gap = ::MulDiv(32, static_cast<int>(::GetDpiForWindow(hwnd_)), 96);
  const LONG wide = size.right - size.left, high = size.bottom - size.top;
  LONG x = std::max(text.left, text.right - gap - wide), y = std::max(text.top, text.bottom - gap - high);
  MONITORINFO monitor{sizeof monitor, {}, {}, 0};
  if (::GetMonitorInfoW(::MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor)) {
    const RECT& work = monitor.rcWork;
    x = std::max(work.left, std::min(x, work.right - wide));
    y = std::max(work.top, std::min(y, work.bottom - high));
  }
  ::SetWindowPos(stats_dlg_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
  count_stats();
  ::ShowWindow(stats_dlg_, SW_SHOW);
}

void MainWindow::set_stats(const std::wstring& note, const std::wstring& values) {
  if (!stats_dlg_) return;
  ::SetDlgItemTextW(stats_dlg_, kStatsNote, note.c_str());
  ::SetDlgItemTextW(stats_dlg_, kStatsValues, values.empty() ? L"—\n—\n—\n—\n—\n—\n—" : values.c_str());
}

void MainWindow::count_stats() {
  if (opening_) return (void)::MessageBeep(MB_ICONWARNING);
  stats_current_ = false;
  bool queued = false;
  try {
    if (!tasks_) tasks_.emplace(*editor_, kFindSnapshotBytes);
    queued = tasks_->request(TaskKind::Count, {},
                             [this, start = editor_->content_start()](const ByteSource& source, const std::atomic_bool& stop)
                                 -> DocumentTasks::Publish {
                               const auto result = count_text(source, start, stop);
                               return [this, result]() noexcept { stats_result_ = result; };
                             }) &&
             start_task_timer();
  } catch (const std::exception&) {
  }
  if (!queued) {
    if (tasks_) tasks_->cancel(TaskKind::Count);
    set_stats(L"无法统计，请稍后重试");
    return;
  }
  counting_ = stats_current_ = true;
  stats_revision_ = editor_->revision();
  set_stats(L"正在统计…");
}

void MainWindow::finish_stats(const TaskEvent& event) {
  if (!stats_dlg_ || !stats_current_) return;
  // It gave way to other work, or the text was only saved: still wanted.
  if ((event.state == TaskState::Cancelled || event.state == TaskState::Stale) && stats_revision_ == editor_->revision())
    return count_stats();
  if (event.state == TaskState::Stale) return check_stats();
  if (event.state != TaskState::Published || !stats_result_) {
    stats_current_ = false;
    set_stats(event.error == SnapshotError::BudgetExceeded ? L"超过内存预算，无法统计"
              : event.state == TaskState::Published       ? L"读取文档失败，无法统计"
                                                          : L"无法统计，请稍后重试");
    return;
  }
  const TextStats& n = *stats_result_;
  const Editor& e = *editor_;
  set_stats(L"统计完成", grouped(n.han) + L"\n" + grouped(n.words) + L"\n" + grouped(n.chars) + L"\n" +
                             grouped(e.buffer().line_count()) + L"\n" + grouped(e.buffer().size()) + L"\n" +
                             (e.content_start() > 0 ? L"UTF-8（有 BOM）" : L"UTF-8") + L"\n" +
                             (n.crlf && n.lf ? L"混合：CRLF " + grouped(n.crlf) + L"，LF " + grouped(n.lf)
                              : e.line_ending() == LineEnding::CrLf ? std::wstring(L"CRLF") : std::wstring(L"LF")));
}

void MainWindow::check_stats() {
  if (stats_opening_ != opening_.has_value()) {  // the window shows the other document while the editor has this one
    stats_opening_ = opening_.has_value();
    stats_current_ = false;
    if (counting_) tasks_->cancel(TaskKind::Count);
    set_stats(stats_opening_ ? L"正在打开文档…" : L"请重新统计");
  }
  if (!stats_dlg_ || !stats_current_ || stats_revision_ == editor_->revision()) return;
  stats_current_ = false;
  if (counting_) tasks_->cancel(TaskKind::Count);
  set_stats(L"内容已变化，请重新统计");
}

void MainWindow::show_stats() {
  if (opening_) return (void)::MessageBeep(MB_ICONWARNING);
  struct Item {
    std::wstring text;
    UINT id;  // 0: shown greyed, for reading only
  };
  const Editor& e = *editor_;  // the source, also in reading mode
  std::vector<Item> items = {
      {e.content_start() > 0 ? L"UTF-8（有 BOM）" : L"UTF-8", 0},
      {e.line_ending() == LineEnding::CrLf ? L"CRLF" : L"LF", 0},
      {std::to_wstring(e.buffer().size()) + L" 字节", 0},
      {std::to_wstring(e.buffer().line_count()) + L" 行", 0},
      {view_.wrap() && view_.precise() ? L"自动换行" : L"不换行", 0}};
  if (reading_) {
    items.push_back({L"Ctrl+/ 返回源码", 0});
    items.push_back({L"Ctrl+单击或回车打开链接", 0});
  } else {
    items.push_back({L"转到行…\tCtrl+G", ID_EDIT_GOTO});
  }
  items.push_back({L"文档统计…", ID_VIEW_STATS});
  if (quiet_) {
    last_stats_.clear();
    for (const auto& it : items) last_stats_ += (last_stats_.empty() ? "" : "|") + std::string(it.id ? "" : "-") + to_utf8(it.text);
    return;
  }
  HMENU menu = ::CreatePopupMenu();
  if (!menu) return;
  for (size_t i = 0; i < items.size(); ++i) {
    if (i == 5) ::AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    ::AppendMenuW(menu, MF_STRING | (items[i].id ? 0 : MF_GRAYED), items[i].id, items[i].text.c_str());
  }
  const TextView::Status st = view_.status();
  const float k = static_cast<float>(::GetDpiForWindow(hwnd_)) / 96.0f;
  POINT p{static_cast<LONG>(st.right_rect.right * k), static_cast<LONG>(st.bar.top * k)};
  ::ClientToScreen(hwnd_, &p);
  const UINT id = static_cast<UINT>(::TrackPopupMenu(
      menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTALIGN | TPM_BOTTOMALIGN, p.x, p.y, 0, hwnd_, nullptr));
  ::DestroyMenu(menu);
  if (id) ::SendMessageW(hwnd_, WM_COMMAND, id, 0);
}

void MainWindow::cmd_reading() {
  if (reading_) return leave_reading();
  if (reading_pending_ && !reading_cancelled_ && !outline_wanted_) return cancel_reading();
  request_reading();  // after a cancel too: the new request replaces the old one in the Parse slot
}

void MainWindow::request_reading() {
  try {
    if (!tasks_) tasks_.emplace(*editor_, kFindSnapshotBytes);
    const DocumentTasks::Disk saved = path_.empty() ? std::nullopt : DocumentTasks::Disk(saved_disk_);
    reading_result_.reset();
    returning_.reset();
    reading_revision_ = editor_->revision();
    const bool queued = tasks_->request(
        TaskKind::Parse, saved,
        [this, path = path_.empty() ? std::string() : to_utf8(path_)](
            const ByteSource& source, const std::atomic_bool& stop) -> DocumentTasks::Publish {
          // Local pictures of a saved document (ADR-0014, 2026-12-22): at most 64, with 64 MiB of pixels in all.
          // The remaining pixels bound each decode; 128 loads bound the reads of failing references. A reference the
          // policy refuses opens no file and does not count.
          std::vector<md::Picture> pictures;
          uint32_t pixels_left = 16u << 20, loads = 0;
          const md::FigureRows rows = [&](const md::Document& doc, uint32_t node) -> uint32_t {
            if (path.empty() || pictures.size() >= 64 || pixels_left == 0 || loads >= 128) return 0;
            md::ImageLimits limits;
            limits.pixels = std::min(limits.pixels, pixels_left);
            auto picture = win32::load_local_image(doc, node, path, stop, limits);
            using E = md::ResourceError;
            if (picture || (picture.error() != E::Blocked && picture.error() != E::OutsideRoot &&
                            picture.error() != E::InvalidTarget && picture.error() != E::NoDirectory))
              ++loads;
            if (!picture || picture->bgra.empty() || picture->bgra.size() > pixels_left) return 0;
            pixels_left -= static_cast<uint32_t>(picture->bgra.size());
            const auto size = picture->size;
            pictures.push_back(std::move(*picture));
            return md::figure_rows(size);
          };
          auto reading = md::make_reading(source, stop, 8u << 20, rows);
          auto runs = reading ? md::style_runs(*reading, stop)
                              : std::expected<std::vector<md::StyleRun>, md::Error>(std::unexpected(reading.error()));
          if (!reading) pictures.clear();
          return [this, r = ReadingResult{std::move(reading), std::move(runs), std::move(pictures)}]() mutable noexcept {
            reading_result_.emplace(std::move(r));
          };
        });
    if (!queued || !start_task_timer()) {
      tasks_->cancel(TaskKind::Parse);
      pending_anchor_.clear();
      message(L"无法启动阅读视图，请稍后重试。");
      return;
    }
  } catch (const std::exception&) {
    pending_anchor_.clear();
    message(L"无法启动阅读视图，请稍后重试。");
    return;
  }
  reading_pending_ = true;
  reading_cancelled_ = outline_wanted_ = false;
  update_title();
  pump_tasks();
}

// The outline shares the Parse slot and its bookkeeping with the reading view: the later request wins.
void MainWindow::cmd_outline() {
  if (reading_) {
    try {
      show_outline(md::outline(*reading_info_));
    } catch (const std::bad_alloc&) {
      message(L"内存不足，无法生成大纲。");
    }
    return;
  }
  pending_anchor_.clear();
  returning_.reset();
  bool queued = false;
  try {
    if (!tasks_) tasks_.emplace(*editor_, kFindSnapshotBytes);
    const DocumentTasks::Disk saved = path_.empty() ? std::nullopt : DocumentTasks::Disk(saved_disk_);
    outline_result_ = {};
    reading_revision_ = editor_->revision();
    queued = tasks_->request(TaskKind::Parse, saved,
                             [this](const ByteSource& source, const std::atomic_bool& stop) -> DocumentTasks::Publish {
                               const auto reading = md::make_reading(source, stop);
                               std::expected<std::vector<md::OutlineItem>, md::Error> items;
                               if (reading) items = md::outline(*reading);
                               else items = std::unexpected(reading.error());
                               return [this, r = std::move(items)]() mutable noexcept { outline_result_ = std::move(r); };
                             }) &&
             start_task_timer();
  } catch (const std::exception&) {
  }
  if (!queued) {
    if (tasks_) tasks_->cancel(TaskKind::Parse);
    message(L"无法生成大纲，请稍后重试。");
    return;
  }
  reading_pending_ = outline_wanted_ = true;
  reading_cancelled_ = false;
  update_title();
  pump_tasks();
}

void MainWindow::finish_outline(const TaskEvent& event) {
  switch (event.state) {
    case TaskState::Published: break;
    case TaskState::Stale:
      if (editor_->revision() != reading_revision_) return cmd_outline();
      message(L"文件在磁盘上已变化或无法核对，已停止生成大纲。");
      return;
    case TaskState::SnapshotFailed:
      message(event.error == SnapshotError::BudgetExceeded ? L"文档超过大纲的内存预算。"
                                                         : L"无法创建大纲快照，请稍后重试。");
      return;
    default: message(L"生成大纲失败，请重试。"); return;
  }
  const auto result = std::exchange(outline_result_, {});
  if (result) return show_outline(*result);
  switch (result.error()) {
    case md::Error::Cancelled: return;
    case md::Error::Limit: message(L"文档超过大纲的 8 MiB 正文或结构上限。"); return;
    case md::Error::InvalidText: message(L"文档含有无法解析的文字，无法生成大纲。"); return;
    case md::Error::ReadFailed: message(L"读取文档失败，无法生成大纲。"); return;
    default: message(L"内存不足，无法生成大纲。"); return;
  }
}

void MainWindow::show_outline(const std::vector<md::OutlineItem>& items) {
  if (items.empty()) {
    message(L"文档中没有标题。", MB_ICONINFORMATION);
    return;
  }
  const bool shown = reading_ != nullptr;
  const auto start = [&](const md::OutlineItem& it) { return shown ? it.visible : it.source; };
  const uint64_t revision = editor_->revision(), caret = displayed().caret();
  std::vector<std::wstring> rows;
  int current = 0;
  INT_PTR answer = -1;
  try {
    rows.reserve(items.size());
    for (size_t i = 0; i < items.size(); ++i) {
      if (start(items[i]) <= caret) current = static_cast<int>(i);
      std::wstring title = to_wide(items[i].title);
      std::ranges::replace(title, L'\t', L' ');
      if (title.find_first_not_of(L' ') == std::wstring::npos) title = L"（无标题）";
      if (title.size() > 200) {  // never split a surrogate pair
        title.resize(title[199] >= 0xD800 && title[199] < 0xDC00 ? 199 : 200);
        title += L'…';
      }
      rows.push_back(std::wstring((items[i].level - 1) * 2, L' ') + title);
    }
    DlgBuilder d;
    d.dword(DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    d.dword(0);
    d.v.push_back(3);  // items
    d.v.insert(d.v.end(), {0, 0, 240, 200});
    d.v.push_back(0);  // menu
    d.v.push_back(0);  // class
    d.str(L"大纲");
    d.v.push_back(9);
    d.str(L"Microsoft YaHei UI");
    d.item(LBS_NOTIFY | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 7, 7, 226, 164, kOutlineList, 0x0083, L"");
    d.item(BS_DEFPUSHBUTTON | WS_TABSTOP, 129, 178, 50, 15, IDOK, 0x0080, L"转到");
    d.item(BS_PUSHBUTTON | WS_TABSTOP, 183, 178, 50, 15, IDCANCEL, 0x0080, L"取消");
    if (quiet_ && outline_keys_.empty()) outline_keys_ = "escape";
    OutlineState st{rows, current, quiet_ ? &outline_keys_ : nullptr, &last_outline_};
    answer = ::DialogBoxIndirectParamW(reinterpret_cast<HINSTANCE>(::GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE)),
                                       reinterpret_cast<LPCDLGTEMPLATEW>(d.v.data()), hwnd_, outline_proc,
                                       reinterpret_cast<LPARAM>(&st));
    current = st.selected;
  } catch (const std::bad_alloc&) {
  }
  if (answer == -1) {
    message(L"内存不足，无法显示大纲。");
    return;
  }
  // The dialog blocks editing; should the text still have changed, the positions no longer hold.
  if (answer != IDOK || editor_->revision() != revision || (reading_ != nullptr) != shown) return;
  displayed().set_caret(start(items[static_cast<size_t>(current)]), false);
  view_.reset_preferred_x();
  after_edit();
}

void MainWindow::cancel_reading() {
  pending_anchor_.clear();  // a later view, even of this document, must not inherit it
  returning_.reset();
  arriving_ = false;
  if (!reading_pending_ || reading_cancelled_) return;
  reading_cancelled_ = true;  // Keep polling until the worker has returned the snapshot.
  tasks_->cancel(TaskKind::Parse);
  update_title();
}

void MainWindow::finish_reading(const TaskEvent& event) {
  const bool cancelled = reading_cancelled_;
  reading_cancelled_ = false;
  const bool arriving = std::exchange(arriving_, false);
  auto anchor = std::move(pending_anchor_);  // only this view may follow it
  pending_anchor_.clear();
  update_title();
  if (cancelled || event.state == TaskState::Cancelled) {
    reading_result_.reset();
    return;
  }
  if (outline_wanted_) return finish_outline(event);
  if (returning_ && !still_returning()) {
    returning_.reset();
    reading_result_.reset();
    return;
  }
  const auto returning = std::exchange(returning_, std::nullopt);
  switch (event.state) {
    case TaskState::Published:
      enter_reading();
      if (reading_ && returning) {
        show_spot(*reading_, returning->reading, returning->same);
        after_edit(false);
      }
      if (reading_ && !anchor.empty()) {
        if (const auto heading = md::heading_for_anchor(*reading_info_, anchor)) {
          reading_->set_caret(reading_info_->visible[*heading].begin, false);
          view_.ensure_caret_visible();
          after_edit(false);
        } else {
          message(L"找不到标题“" + to_wide(anchor) + L"”。");
        }
      }
      return;
    case TaskState::Stale:
      // Edits made while it ran: start again on the new text. Otherwise the file on disk moved on.
      if (editor_->revision() != reading_revision_) {
        pending_anchor_ = std::move(anchor);
        request_reading();
        arriving_ = arriving && reading_pending_;
        return;
      }
      message(L"文件在磁盘上已变化或无法核对，已停止生成阅读视图。");
      return;
    case TaskState::SnapshotFailed:
      message(event.error == SnapshotError::BudgetExceeded ? L"文档超过阅读模式的内存预算，已保持源码模式。"
                                                         : L"无法创建阅读快照，请稍后重试。");
      return;
    default: message(L"生成阅读视图失败，已保持源码模式。"); return;
  }
}

void MainWindow::enter_reading() {
  if (!reading_result_) {
    message(L"生成阅读视图失败，已保持源码模式。");
    return;
  }
  auto result = std::move(*reading_result_);
  reading_result_.reset();
  const auto error = !result.reading ? result.reading.error() : !result.runs ? result.runs.error() : md::Error::None;
  switch (error) {
    case md::Error::None: break;
    case md::Error::Cancelled: return;
    case md::Error::Limit: message(L"文档超过阅读模式的 8 MiB 正文或结构上限，已保持源码模式。"); return;
    case md::Error::InvalidText: message(L"文档含有无法解析的文字，已保持源码模式。"); return;
    case md::Error::ReadFailed: message(L"读取文档失败，已保持源码模式。"); return;
    default: message(L"内存不足，无法生成阅读视图。"); return;
  }
  try {
    auto doc = std::make_unique<Editor>([] { return std::make_unique<PieceTree>(); });
    if (!doc->open(memory_source(std::string(result.reading->text)))) {
      message(L"无法显示阅读正文，已保持源码模式。");
      return;
    }
    reading_runs_ = std::move(*result.runs);
    reading_info_ = std::move(*result.reading);
    reading_pictures_ = std::move(result.pictures);
    reading_ = std::move(doc);
  } catch (const std::bad_alloc&) {
    message(L"内存不足，无法生成阅读视图。");
    return;
  }
  source_line_ = view_.top_line();
  source_row_ = view_.top_row();
  source_shift_ = view_.shift();
  source_unfilled_ = ::IsIconic(hwnd_) && filled_ && filled_->shown == editor_.get() && filled_->revision == editor_->revision();
  view_.set_editor(reading_.get());
  view_.set_reading(reading_runs_);
  view_.set_figures(reading_info_->figures, reading_pictures_);
  view_.scroll_to_line(0);
  view_.reset_preferred_x();
  ::CheckMenuItem(menu_, ID_VIEW_READING, MF_CHECKED);
  ::EnableMenuItem(menu_, ID_VIEW_NUMBERS, MF_GRAYED);
  after_edit(false);
}

void MainWindow::leave_reading() {
  cancel_reading();
  if (!reading_) return;
  view_.set_source();
  view_.set_editor(editor_.get());
  view_.set_source_runs(style_runs_);
  view_.scroll_to_line(source_line_, source_row_);
  view_.set_shift(source_shift_.value_or(0));
  if (!source_shift_) view_.show_caret_sideways();
  if (std::exchange(source_unfilled_, false)) view_.fill_page();
  view_.reset_preferred_x();
  reading_.reset();
  reading_runs_.clear();
  reading_info_.reset();
  reading_pictures_.clear();
  if (dragging_) ::ReleaseCapture();
  dragging_ = false;
  ::CheckMenuItem(menu_, ID_VIEW_READING, MF_UNCHECKED);
  ::EnableMenuItem(menu_, ID_VIEW_NUMBERS, MF_ENABLED);
  after_edit(false);
}

namespace {
std::wstring link_refusal(md::ResourceError error) {
  using E = md::ResourceError;
  switch (error) {
    case E::OutsideRoot: return L"链接指向文档目录之外，已拒绝。";
    case E::NoDirectory: return L"文档尚未保存，无法打开相对链接。";
    case E::Limit: return L"链接路径过长或层级过多，已拒绝。";
    case E::NoMemory: return L"内存不足，无法打开链接。";
    case E::Blocked:
    case E::InvalidTarget: return L"此链接的目标不允许打开。只支持 http、https、文内标题和文档目录内的 Markdown 文件。";
    default: return L"无法打开此链接。";
  }
}
}  // namespace

// ADR-0014 (2026-12-21): only a user gesture on the reading view of the current version activates a link.
bool MainWindow::activate_link(uint64_t offset) {
  if (!reading_ || !reading_info_ || offset > UINT32_MAX) return false;
  const auto node = md::link_at(*reading_info_, static_cast<uint32_t>(offset));
  if (!node) return false;
  if (editor_->revision() != reading_revision_) {
    message(L"阅读视图已过期，请按 Ctrl+/ 重新进入阅读模式。");
    return true;
  }
  const auto link = md::resolve_link(reading_info_->source, *node, md::LinkAction::Activate, !path_.empty());
  if (!link) {
    message(link_refusal(link.error()), MB_ICONWARNING);
    return true;
  }
  switch (link->kind) {
    case md::LinkKind::Web: {
      const auto url = to_wide(link->destination);
      if (message(L"是否在浏览器中打开以下网址？\n\n" + url, MB_YESNO | MB_ICONQUESTION) != IDYES) return true;
      if (quiet_) {  // self-test: record instead of starting a browser
        last_launch_ = link->destination;
        return true;
      }
      const auto started = reinterpret_cast<INT_PTR>(
          ::ShellExecuteW(hwnd_, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
      if (started <= 32) message(L"无法打开浏览器：\n" + url, MB_ICONWARNING);
      return true;
    }
    case md::LinkKind::Fragment: go_to_heading(link->anchor); return true;
    case md::LinkKind::Markdown: open_linked(link->destination, link->anchor); return true;
  }
  return true;
}

void MainWindow::go_to_heading(const std::string& anchor) {
  const auto heading = md::heading_for_anchor(*reading_info_, anchor);
  if (!heading) {
    message(L"找不到标题“" + to_wide(anchor) + L"”。");
    return;
  }
  reading_->set_caret(reading_info_->visible[*heading].begin, false);
  view_.ensure_caret_visible();
  view_.reset_preferred_x();
  after_edit(false);
}

// ADR-0014 (2026-12-22): read only the checked handle; use the name only after it proves to be the same file.
void MainWindow::open_linked(const std::string& relative, const std::string& anchor) {
  const auto target = [&] {
    std::wstring full = path_.substr(0, path_.find_last_of(L"\\/") + 1) + to_wide(relative);
    std::replace(full.begin(), full.end(), L'/', L'\\');
    return full;
  };
  const auto missing = [&] {
    message(L"无法打开链接的文档。它可能不存在、不是普通文件，或位于符号链接、快捷方式之后：\n" + to_wide(relative),
            MB_ICONWARNING);
  };
  // Only a target that passed the checks of ADR-0014 is asked for by name.
  platform::FileVersion opened;
  if (path_.empty() || !platform::open_document_resource(to_utf8(path_), relative, &opened)) return missing();
  if (has({Ask::Have, opened, 0, target()})) {  // this document
    if (!anchor.empty()) go_to_heading(anchor);
    return;
  }
  if (hand_over(target(), false) || !confirm_discard()) return;
  // Not claimed while the question was open: a refusal would have lost what others were told meanwhile.
  if (path_.empty() || !claim(target())) return;
  const struct Done {  // claimed until our path says it, or nothing was opened
    std::wstring& path;
    ~Done() { path.clear(); }
  } done{expected_path_};
  const auto live = platform::open_document_resource(to_utf8(path_), relative, &opened);
  if (!live) return missing();
  const std::wstring full = target();
  if (live->size() > (64ull << 20)) {
    message(L"链接的文档超过 64 MiB，请按 Ctrl+O 打开：\n" + full);
    return;
  }
  const auto changed = [&] { message(L"链接的文档在打开期间发生了变化，请重试：\n" + full, MB_ICONWARNING); };
  const auto before = platform::file_version(to_utf8(full));
  if (!before.same_file(opened) || before.size != live->size()) return changed();
  const HCURSOR old = ::SetCursor(::LoadCursorW(nullptr, IDC_WAIT));
  auto stable = stable_copy(*live);
  const auto after = platform::file_version(to_utf8(full));
  ::SetCursor(old);
  if (!stable) {
    message(L"无法创建编辑副本，请检查文件读取权限和临时目录的可用空间。\n" + full);
    return;
  }
  if (!after.matches(before)) return changed();
  cancel_find();
  save_place();
  leave_reading();
  high_surrogate_ = 0;
  if (dragging_) ::ReleaseCapture();
  dragging_ = false;
  // A refused text leaves the old document untouched (Editor::open is transactional): show it again.
  if (adopt(full, {std::move(stable), before}, false)) pending_anchor_ = anchor;
  request_reading();
  arriving_ = reading_pending_;
}

// ---- self-test (ADR-0005 §7) ---------------------------------------------------------------------

namespace {

// Self-test only. Check the packaged parser and decoder on a bounded editor snapshot.
std::string markdown_summary(const ByteSource& source, const std::string& path) {
  const std::atomic_bool stop{false};
  const auto parsed = md::parse(source, stop);
  if (!parsed) return "parse-error";
  const auto& doc = parsed.document;
  std::ostringstream out;
  int items = 0;
  for (size_t i = 0; i < doc.nodes.size(); ++i) {
    const auto& node = doc.nodes[i];
    if (node.kind != md::Kind::Heading && node.kind != md::Kind::Link && node.kind != md::Kind::Image) continue;
    if (++items > 16) return "sample-too-large";
    if (items > 1) out << ' ';
    if (node.kind == md::Kind::Heading) {
      out << 'h' << node.value;
    } else if (node.kind == md::Kind::Link) {
      const auto link = md::resolve_link(doc, i, md::LinkAction::Display, !path.empty());
      if (link != std::unexpected(md::ResourceError::Inactive)) return "unexpected-link";
      out << "inactive";
    } else {
      auto image = win32::load_local_image(doc, i, path, stop);
      if (image && !image->bgra.empty()) {
        out << image->size.width << 'x' << image->size.height << '=' << std::hex << image->bgra.front() << std::dec;
      } else if (image == std::unexpected(md::ResourceError::Blocked) ||
                 image == std::unexpected(md::ResourceError::OutsideRoot) ||
                 image == std::unexpected(md::ResourceError::InvalidTarget)) {
        out << "blocked";
      } else if (image == std::unexpected(md::ResourceError::Unavailable) ||
                 image == std::unexpected(md::ResourceError::NoDirectory)) {
        out << "unavailable";
      } else {
        out << "image-error";
      }
    }
  }
  return out.str();
}

std::string unescape(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '\\' && i + 1 < s.size()) {
      const char c = s[++i];
      out += c == 'n' ? '\n' : c == 'r' ? '\r' : c == 't' ? '\t' : c;
    } else {
      out += s[i];
    }
  }
  return out;
}

std::optional<WPARAM> quit_heard;  // by the self-test, which goes on

void pump(DWORD ms) {
  const DWORD end = ::GetTickCount() + ms;
  do {
    MSG msg;
    while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) quit_heard = msg.wParam;
      ::TranslateMessage(&msg);
      ::DispatchMessageW(&msg);
    }
    ::Sleep(10);
  } while (static_cast<LONG>(end - ::GetTickCount()) > 0);
}

}  // namespace

void MainWindow::run_self_test(const std::wstring& script, const std::wstring& log_path,
                               const std::string& local) {
  quiet_ = true;
  std::ifstream in(std::filesystem::path(script), std::ios::binary);
  std::ofstream log(std::filesystem::path(log_path), std::ios::binary);
  int failures = 0, steps = 0;
  std::string line;
  const auto fail = [&](const std::string& what) {
    ++failures;
    log << "FAIL " << line << " :: " << what << "\n";
  };
  uint64_t kept_top = 0;
  std::optional<RECT> before_dpi;
  std::optional<int> before_width;
  uint64_t kept_first = 0;
  bool keep_settings = false;
  uint64_t remembered_top = 0;
  float kept_pitch = 0, kept_height = 0;
  RECT started_rect;
  ::GetWindowRect(hwnd_, &started_rect);
  const SIZE started{started_rect.right - started_rect.left, started_rect.bottom - started_rect.top};
  bool hold_messages = false;
  auto await_reading = [&] {
    hold_messages = false;
    const auto start = ::GetTickCount64();
    while (reading_pending_ && ::GetTickCount64() - start < 10000) pump(10);
    if (reading_pending_) fail("reading view did not finish");
  };
  auto await_find = [&] {
    hold_messages = false;
    const auto start = ::GetTickCount64();
    while (find_timer_ && ::GetTickCount64() - start < 120000) pump(10);  // a file of 2 GiB takes its time
    if (find_timer_) fail("find did not finish");
  };
  // Until no colours are due or being parsed; while a file opens they are put off.
  auto settle_styles = [&] {
    const auto start = ::GetTickCount64();
    while ((style_timer_ || styling_) && !opening_ && ::GetTickCount64() - start < 10000) pump(10);
    if ((style_timer_ || styling_) && !opening_) fail("colours did not settle");
  };
  ULONGLONG requested = 0;
  auto await_open = [&] {
    hold_messages = false;
    const auto start = ::GetTickCount64();
    while (opening_ && ::GetTickCount64() - start < 120000) pump(10);
    if (opening_) fail("open timed out");
    log << "terminal ms " << ::GetTickCount64() - requested << "\n";
    return opened_;
  };
  pump(300);
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line.empty() || line[0] == '#') continue;
    const auto sp = line.find(' ');
    const std::string cmd = line.substr(0, sp);
    const std::string arg = sp == std::string::npos ? "" : unescape(line.substr(sp + 1));
    ++steps;
    const size_t failures_before = static_cast<size_t>(failures);
    // These steps look at one worker's progress, and colours still due would take its place. Not while other work is
    // under way: then the step is about interrupting it.
    if ((cmd == "begin-find" || cmd == "begin-replace" || cmd == "begin-reading" || cmd == "begin-outline" ||
         cmd == "expect-markdown") &&
        !reading_pending_ && !find_timer_)
      settle_styles();
    if (cmd == "raise-exception") {
      log << "raising 0xE042BDA7" << std::endl;
      ::RaiseException(0xE042BDA7, EXCEPTION_NONCONTINUABLE, 0, nullptr);
      fail("exception unexpectedly returned");
    } else if (cmd == "start-recovery") {
      start_recovery(local);
    } else if (cmd == "begin-open") {
      hold_messages = true;
      requested = ::GetTickCount64();
      if (!open_path(to_wide(arg)) || !opening_) {
        fail("expected pending open");
        break;
      }
    } else if (cmd == "expect-preview") {
      while (opening_ && !opening_->preview() && !opening_->ready() && ::GetTickCount64() - requested < 10000)
        ::Sleep(1);
      // Input waiting to be handled puts the preview off until the next timer, also a mere move of the mouse. Windows makes one
      // when a window appears under the pointer, and reports it some ms before it can be taken from the queue.
      DWORD queued = 0;
      for (const auto start = ::GetTickCount64();; ::Sleep(1)) {
        for (MSG input; ::PeekMessageW(&input, nullptr, 0, 0, PM_REMOVE | PM_QS_INPUT);) ::TranslateMessage(&input), ::DispatchMessageW(&input);
        queued = HIWORD(::GetQueueStatus(QS_INPUT));
        ::SendMessageW(hwnd_, WM_TIMER, kOpenTimer, 0);
        if (preview_ || !opening_ || !queued || ::GetTickCount64() - start > 2000) break;
      }
      ::UpdateWindow(hwnd_);
      log << "preview paint ms " << ::GetTickCount64() - requested << "\n";
      if (!preview_ || preview_->buffer().size() > 65536 || preview_->buffer().read(0, arg.size()) != arg ||
          view_.max_visible_layout_width() <= 0)
        fail("missing visible preview; " + std::string(!opening_ ? "open ended" : preview_ ? "wrong text or no paint" : "none") +
             ", queued input " + std::to_string(queued));
    } else if (cmd == "wheel-sideways") {  // notches to the right; "shift N": with the usual wheel
      const bool shift = arg.starts_with("shift ");
      const int notches = std::stoi(shift ? arg.substr(6) : arg);
      if (shift) ::SendMessageW(hwnd_, WM_MOUSEWHEEL, MAKEWPARAM(MK_SHIFT, -notches * WHEEL_DELTA), 0);
      else ::SendMessageW(hwnd_, WM_MOUSEHWHEEL, MAKEWPARAM(0, notches * WHEEL_DELTA), 0);
      pump(30);
    } else if (cmd == "wheel-small") {  // "N DELTA": N small steps of a touchpad, without a paint in between
      std::istringstream in(arg);
      int n = 0, delta = 0;
      for (in >> n >> delta; n > 0; --n) ::SendMessageW(hwnd_, WM_MOUSEHWHEEL, MAKEWPARAM(0, delta), 0);
      pump(30);
    } else if (cmd == "drag-sideways") {  // N: from the caret beyond the left (N < 0) or right edge, in |N| moves
      const POINT p = view_.caret_point_px();
      RECT rc;
      ::GetClientRect(hwnd_, &rc);
      const int n = std::stoi(arg), y = p.y + 2;
      ::SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(p.x, y));
      for (int i = 0; i < std::abs(n); ++i) {
        ::SendMessageW(hwnd_, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(n < 0 ? -5 : rc.right + 5, y));
        pump(5);
      }
      ::SendMessageW(hwnd_, WM_LBUTTONUP, 0, MAKELPARAM(p.x, y));
    } else if (cmd == "word-drag") {  // "A|B|...": a double click inside the first A, then the pointer moves to each of the others
      // "<A" means the left edge of A, ".A" a single click, "=A" a triple one, "^A" one whose third has Shift,
      // "~A" one with a Q typed before the third, "_A" and "-A" ones with the view a line further down or up by then, "@A" one in the other
      // view by then, ">A" one behind A; "!x" types x,
      // "/" goes to the reading view, "$" saves, "$-" too, and the button is let go meanwhile, "%" disables the window for a moment, as a
      // message box does. All but "$" end the drag; "$-" only if the window was disabled.
      ::PostMessageW(hwnd_, WM_NULL, 0, 0);  // brings the message time up to now
      pump(20);
      const std::string shown = displayed().buffer().read(0, displayed().buffer().size());
      std::istringstream in(arg);
      bool first = true, ends = false;
      for (std::string text; std::getline(in, text, '|');) {
        const char kind = text[0];
        if (kind == '!') {
          ::SendMessageW(hwnd_, WM_CHAR, static_cast<WPARAM>(text[1]), 0);
          ends = true;
          continue;
        }
        if (text == "%") {
          ::EnableWindow(hwnd_, FALSE);
          ::EnableWindow(hwnd_, TRUE);
          ends = true;
          continue;
        }
        if (text == "$-") {
          button_down_ = false;
          ::SendMessageW(hwnd_, WM_COMMAND, ID_FILE_SAVE, 0);
          ends = true;
          continue;
        }
        if (text == "$" || text == "/") {
          button_down_ = true;
          ::SendMessageW(hwnd_, WM_COMMAND, text == "$" ? ID_FILE_SAVE : ID_VIEW_READING, 0);
          for (int i = 0; text == "/" && !reading_ && i < 100; ++i) pump(20);
          ends = ends || text == "/";
          continue;
        }
        if (std::string_view("<>.=^~_-@").contains(kind)) text.erase(0, 1);
        const auto at = shown.find(text);
        if (at == std::string::npos) {
          fail("text not shown");
          break;
        }
        const auto anchor = displayed().anchor(), caret = displayed().caret();
        displayed().set_caret(kind == '<' ? at : kind == '>' ? at + text.size() : at + 1, false);
        view_.reset_preferred_x();
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        ::UpdateWindow(hwnd_);
        const POINT p = view_.caret_point_px();
        displayed().set_caret(anchor, false);
        displayed().set_caret(caret, true);
        const LPARAM where = MAKELPARAM(p.x + 1, p.y + static_cast<int>(view_.line_height_px() / 2));
        if (first && kind == '.') ::SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, where);
        else if (first)
          for (const UINT m : {WM_LBUTTONDOWN, WM_LBUTTONUP, WM_LBUTTONDBLCLK}) ::SendMessageW(hwnd_, m, m == WM_LBUTTONUP ? 0 : MK_LBUTTON, where);
        if (first && std::string_view(">=^~_-@").contains(kind)) {
          ::SendMessageW(hwnd_, WM_LBUTTONUP, 0, where);
          if (kind == '~') ::SendMessageW(hwnd_, WM_CHAR, L'Q', 0);
          if (kind == '_' || kind == '-') view_.scroll_to_line(view_.top_line() + (kind == '_' ? 1 : -1)), ::UpdateWindow(hwnd_);
          if (kind == '@') {
            const bool was = reading_ != nullptr;
            ::SendMessageW(hwnd_, WM_COMMAND, ID_VIEW_READING, 0);
            for (int i = 0; (reading_ != nullptr) == was && i < 100; ++i) pump(1);
            drag_revision_ = displayed().revision();  // two texts may well have the same
            ::UpdateWindow(hwnd_);
          }
          ::SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON | (kind == '^' ? MK_SHIFT : 0), where);
        }
        ::SendMessageW(hwnd_, WM_MOUSEMOVE, MK_LBUTTON, where);
        first = false;
      }
      button_down_.reset();
      if (ends != !dragging_ || ends != (::GetCapture() != hwnd_)) fail(ends ? "still dragging" : "the drag has ended");
      ::SendMessageW(hwnd_, WM_LBUTTONUP, 0, 0);
    } else if (cmd == "expect-at-row-end") {  // after expect-row-ends; nothing to see under Wine
      if (view_.wrapped_pitch() > 0 && view_.row_end() != displayed().caret()) fail("the caret is not at a row's end");
    } else if (cmd == "expect-row-ends") {
      // In the first line on screen, over that many wrapped rows (nothing to see under Wine, which does not wrap): a
      // click right of a row's end leads behind its last character with the caret in the row, and selects nothing when
      // the hand moves; drags from the row's start to there, back, and Shift+click select all of it; Down and Up from there go row by row and back to the same place.
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      ::UpdateWindow(hwnd_);
      Editor& e = displayed();
      const float pitch = view_.wrapped_pitch() * view_.dpi() / 96.0f;
      const int rows = pitch > 0 ? std::stoi(arg) : 0, right = static_cast<int>((view_.text_left() + view_.text_width() + view_.char_width()) * view_.dpi() / 96.0f),  // a space may hang over the edge
                left = static_cast<int>(view_.text_left() * view_.dpi() / 96.0f) + 1;
      const auto row = [&] { uint32_t r = 0; view_.side_of(e.caret(), &r); return static_cast<int>(r); };
      const auto mouse = [&](UINT m, int x, int r) { ::SendMessageW(hwnd_, m, m == WM_LBUTTONUP ? 0 : MK_LBUTTON, MAKELPARAM(x, static_cast<int>((r + 0.5f) * pitch))); };
      const std::string where = " of row ";
      uint64_t line_from = 0;
      for (int r = 0; r < rows; ++r) {
        last_double_.reset();
        mouse(WM_LBUTTONDOWN, left, r);
        const auto from = e.caret();
        mouse(WM_LBUTTONUP, left, r);
        mouse(WM_LBUTTONDOWN, left, r + 1);
        const auto next = e.caret();
        if (row() != r + 1) fail("a click at the start" + where + std::to_string(r + 1) + " leads to row " + std::to_string(row()));
        mouse(WM_LBUTTONUP, left, r + 1);
        mouse(WM_LBUTTONDOWN, left, r);
        mouse(WM_MOUSEMOVE, right, r);
        mouse(WM_LBUTTONUP, right, r);
        if (e.sel_start() != from || e.sel_end() != next) fail("a drag selects " + std::to_string(e.sel_start()) + "-" + std::to_string(e.sel_end()) + where + std::to_string(r));
        mouse(WM_LBUTTONDOWN, right, r);
        mouse(WM_MOUSEMOVE, right - 1, r);
        mouse(WM_LBUTTONUP, right - 1, r);
        if (e.caret() != next) fail("a click right of the end" + where + std::to_string(r) + " leads to " + std::to_string(e.caret()) + ", not " + std::to_string(next));
        if (view_.caret_point_px().x < left + 20) fail("the caret is drawn at the left edge" + where + std::to_string(r));
        if (row() != r) fail("a click right of the end" + where + std::to_string(r) + " leads to row " + std::to_string(row()));
        if (e.has_selection()) fail("a click right of the end" + where + std::to_string(r) + " selects");
        mouse(WM_LBUTTONDOWN, right, r);
        mouse(WM_MOUSEMOVE, left, r);
        mouse(WM_LBUTTONUP, left, r);
        if (e.sel_start() != from || e.sel_end() != next) fail("a drag back selects " + std::to_string(e.sel_start()) + "-" + std::to_string(e.sel_end()) + where + std::to_string(r));
        mouse(WM_LBUTTONDOWN, left, r);
        mouse(WM_LBUTTONUP, left, r);
        ::SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON | MK_SHIFT, MAKELPARAM(right, static_cast<int>((r + 0.5f) * pitch)));
        mouse(WM_LBUTTONUP, right, r);
        if (e.sel_start() != from || e.sel_end() != next) fail("Shift+click selects " + std::to_string(e.sel_start()) + "-" + std::to_string(e.sel_end()) + where + std::to_string(r));
        ::SendMessageW(hwnd_, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(right, static_cast<int>((r + 0.5f) * pitch)));
        mouse(WM_LBUTTONUP, right, r);
        if (!e.has_selection() || e.sel_start() >= next || e.sel_end() <= from) fail("a double click selects " + std::to_string(e.sel_start()) + "-" + std::to_string(e.sel_end()) + where + std::to_string(r));
        mouse(WM_LBUTTONDOWN, right, r);  // the third
        mouse(WM_LBUTTONUP, right, r);
        if (r == 0) line_from = from;
        if (e.sel_start() != line_from || e.sel_end() <= next) fail("a triple click selects " + std::to_string(e.sel_start()) + "-" + std::to_string(e.sel_end()) + where + std::to_string(r));
        ::SendMessageW(hwnd_, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(right, static_cast<int>((r + 0.5f) * pitch)));
        mouse(WM_LBUTTONUP, right, r);
        --drag_revision_;  // as if the text had changed: a single click then
        mouse(WM_LBUTTONDOWN, right, r);
        mouse(WM_LBUTTONUP, right, r);
        if (e.has_selection() || e.caret() != next || row() != r) fail("a third click after a change leads to " + std::to_string(e.caret()) + where + std::to_string(r));
        ::SendMessageW(hwnd_, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(right, static_cast<int>((r + 0.5f) * pitch)));
        mouse(WM_LBUTTONUP, right, r);
        double_at_ = e.buffer().size() + 1;  // as if it had been in another line
        mouse(WM_LBUTTONDOWN, right, r);
        mouse(WM_LBUTTONUP, right, r);
        if (e.has_selection() || e.caret() != next || row() != r) fail("a third click elsewhere leads to " + std::to_string(e.caret()) + where + std::to_string(r));
        ::SendMessageW(hwnd_, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(left, static_cast<int>((r + 1.5f) * pitch)));
        mouse(WM_MOUSEMOVE, right, r);
        mouse(WM_LBUTTONUP, right, r);
        if (e.sel_start() >= next || e.sel_end() <= next) fail("a drag by words up from the next row selects " + std::to_string(e.sel_start()) + "-" + std::to_string(e.sel_end()) + where + std::to_string(r));
      }
      for (int start = 0; start + 1 < rows; ++start) {
        mouse(WM_LBUTTONDOWN, right, start);
        mouse(WM_LBUTTONUP, right, start);
        const auto from = e.caret();
        for (int r = start + 1; r < rows; ++r)
          if (::SendMessageW(hwnd_, WM_KEYDOWN, VK_DOWN, 0), row() != r) fail("Down leads to row " + std::to_string(row()) + ", not " + std::to_string(r));
        for (int r = rows - 1; r-- > start;)
          if (::SendMessageW(hwnd_, WM_KEYDOWN, VK_UP, 0), row() != r) fail("Up leads to row " + std::to_string(row()) + ", not " + std::to_string(r));
        if (start == 0) {  // leaving the row's end and coming back leads to the next row's start
          if (row() != 0) fail("not at the row's end");
          ::SendMessageW(hwnd_, WM_KEYDOWN, VK_RIGHT, 0), ::SendMessageW(hwnd_, WM_KEYDOWN, VK_LEFT, 0);
          if (row() != 1) fail("Right and Left lead to row " + std::to_string(row()));
          mouse(WM_LBUTTONDOWN, right, start);
          mouse(WM_LBUTTONUP, right, start);
        }
        if (e.caret() != from) fail("Up leads back to " + std::to_string(e.caret()) + ", not " + std::to_string(from));
      }
    } else if (cmd == "expect-sideways") {  // characters that the text is moved by, or "some"
      const float by = view_.shift() / view_.char_width();
      if (arg == "some" ? by < 1 : std::abs(by - std::stof(arg)) > 0.6f) fail("moved by " + std::to_string(by));
    } else if (cmd == "expect-caret-in-view") {  // where it is painted, a click leads back to it; the numbers stay
      pump(50);
      const POINT p = view_.caret_point_px();
      RECT rc;
      ::GetClientRect(hwnd_, &rc);
      if (p.x < 0 || p.x >= rc.right || std::ranges::none_of(std::array{0, -2, 2}, [&](int dx) { return view_.offset_at_point(p.x + dx, p.y + 2) == displayed().caret(); }))
        fail("a click at " + std::to_string(p.x) + " leads to " + std::to_string(view_.offset_at_point(p.x, p.y + 2)) + ", the caret is at " + std::to_string(displayed().caret()));
      for (const auto& n : view_.drawn_numbers())
        if (n.left < 0 || n.right > view_.text_left()) fail("number " + std::to_string(n.line) + " is at " + std::to_string(n.left));
    } else if (cmd == "expect-scrolled") {
      if (!view_.top_line()) fail("expected a scrolled viewport");
    } else if (cmd == "await-open") {
      if (await_open() != (arg == "1")) fail("unexpected open result");
    } else if (cmd == "open" || cmd == "expect-open-fails") {
      requested = ::GetTickCount64();
      const bool accepted = open_path(to_wide(arg));
      const bool ok = accepted && (!opening_ || await_open());
      if (ok != (cmd == "open")) fail("unexpected open result: " + to_utf8(last_message_));
    } else if (cmd == "new") {  // the next case starts here; the menu command opens another window
      cancel_find();
      leave_reading();
      if (confirm_discard()) {
        editor_->new_document();
        clear_drafts();
        path_.clear();
        saved_disk_ = {};
        notified_disk_.reset();
        view_.scroll_to_line(0);
      }
      after_edit();
    } else if (cmd == "slow-box") {  // the next message box stays open for that many milliseconds
      box_ms_ = static_cast<DWORD>(std::stoul(arg));
    } else if (cmd == "slow-draft") {  // MS [fail]: writing the whole text of a draft begins that much later, or fails then
      draft_wait_ms_ = static_cast<DWORD>(std::stoul(arg));
      draft_fails_ = arg.ends_with(" fail");
    } else if (cmd == "slow-save") {  // MS [fail]: for each MiB read while a large text is saved; or that fails
      save_wait_ms_ = static_cast<DWORD>(std::stoul(arg));
      save_fails_ = arg.ends_with(" fail");
    } else if (cmd == "save-meanwhile") {  // see test_while_saving()
      save_meanwhile_ = arg;
      save_heard_.clear();
    } else if (cmd == "expect-save-meanwhile") {
      if (save_heard_ != arg || !save_meanwhile_.empty()) fail("it was: " + save_heard_);
      if (saving_ || !::IsWindowEnabled(hwnd_) || ::GetFocus() != hwnd_) fail("the window is not back");
    } else if (cmd == "expect-quit") {  // our own loop would have ended there
      pump(20);
      if (quit_heard != std::stoull(arg)) fail("no such message");
    } else if (cmd == "forget-message") {
      last_message_.clear();
    } else if (cmd == "expect-meanwhile") {  // windows when it closed
      if (windows_meanwhile_ != std::stoull(arg)) fail("there were " + std::to_string(windows_meanwhile_));
    } else if (cmd == "ask-meanwhile") {  // what another process hears while the next question is open, for "expect-asked"
      asking_ = to_wide(arg);
      asked_.clear();
    } else if (cmd == "expect-asked") {
      if (asked_ != arg) fail("the answer was '" + asked_ + "'");
    } else if (cmd == "expect-dialogs") {  // message boxes of all our processes, after the time that one needs to come
      pump(1500);
      size_t shown = 0;
      for (HWND w = nullptr; (w = ::FindWindowExW(nullptr, w, L"#32770", kAppName)) != nullptr;) shown += ::IsWindowVisible(w) != 0;
      if (shown != std::stoull(arg)) fail("there are " + std::to_string(shown));
    } else if (cmd == "open-dialog") {  // as after a choice in the dialog of Ctrl+O
      open_documents({to_wide(arg)});
    } else if (cmd == "expect-max-layout-width") {
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(100);
      const float w = view_.max_visible_layout_width();
      if (w > std::stof(arg)) fail("widest layout is " + std::to_string(w));
    } else if (cmd == "answer") {  // reply to later save prompts
      quiet_confirm_delete_ = arg == "no-yes";
      quiet_answer_ = arg == "yes" ? IDYES : arg == "cancel" ? IDCANCEL : IDNO;
    } else if (cmd == "expect-endsession") {  // "1": the session may end; "0": blocked by the user
      const LRESULT r = ::SendMessageW(hwnd_, WM_QUERYENDSESSION, 0, ENDSESSION_LOGOFF);
      if ((r != 0) != (arg == "1")) fail("WM_QUERYENDSESSION returned " + std::to_string(r));
    } else if (cmd == "expect-close") {
      ::SendMessageW(hwnd_, WM_CLOSE, 0, 0);
      const bool closed = !::IsWindow(hwnd_);
      if (closed != (arg == "1")) fail("unexpected close result");
      if (closed) break;  // Leave WM_QUIT for the main message loop.
    } else if (cmd == "type-split") {
      const auto w = to_wide(arg);
      if (w.size() != 2) {
        fail("expected a surrogate pair");
      } else {
        ::SendMessageW(hwnd_, WM_CHAR, w[0], 0);
        await_find();  // Let the timer collect any ready result between the two input messages.
        ::SendMessageW(hwnd_, WM_CHAR, w[1], 0);
      }
    } else if (cmd == "type") {  // as from the keyboard, but its breaks are Shift+Enter, which adds nothing; see "enter"
      const std::wstring w = to_wide(arg);
      for (wchar_t c : w) {
        test_mods_ = c == L'\n' ? 2 : 0;
        ::SendMessageW(hwnd_, WM_CHAR, c == L'\n' ? L'\r' : c, 0);
      }
      test_mods_ = 0;
    } else if (cmd == "enter") {  // the real key message, or with "shift": the message loop makes the character of it
      test_mods_ = arg == "shift" ? 2 : 0;
      ::PostMessageW(hwnd_, WM_KEYDOWN, VK_RETURN, 0x001C0001);
      for (int i = arg == "held" ? 5 : 0; i > 0; --i) ::PostMessageW(hwnd_, WM_KEYDOWN, VK_RETURN, 0x401C0001);
      if (arg == "twice") {  // pressed again at once, and typed on
        ::PostMessageW(hwnd_, WM_KEYDOWN, VK_RETURN, 0x001C0001);
        ::PostMessageW(hwnd_, WM_CHAR, L'y', 0);
        ::PostMessageW(hwnd_, WM_KEYDOWN, VK_DELETE, 0x01530001);
        ::PostMessageW(hwnd_, WM_COMMAND, ID_EDIT_CODE_BLOCK, 0);
      }
      pump(30);
      test_mods_ = 0;
    } else if (cmd == "compose") {  // an input method starts; "ime" is what it commits
      if (arg == "key") ::SendMessageW(hwnd_, WM_KEYDOWN, VK_PROCESSKEY, 0x00310001);  // all that some send before the text
      else ::SendMessageW(hwnd_, WM_IME_STARTCOMPOSITION, 0, 0);
    } else if (cmd == "menu-opens") {
      ::SendMessageW(hwnd_, WM_ENTERMENULOOP, TRUE, 0);
      ::SendMessageW(hwnd_, WM_EXITMENULOOP, TRUE, 0);
    } else if (cmd == "ime") {  // text that an input method commits
      for (wchar_t c : to_wide(arg)) ::SendMessageW(hwnd_, WM_IME_CHAR, c, 1);
      if (!hold_messages) pump(30);
    } else if (cmd == "tab") {  // likewise; "ctrl" is Ctrl+I, whose character is a tab too
      test_mods_ = arg == "shift" ? 2 : arg == "ctrl" ? 1 : 0;
      if (arg == "ctrl") ::PostMessageW(hwnd_, WM_CHAR, L'\t', 0x00170001);
      else ::PostMessageW(hwnd_, WM_KEYDOWN, VK_TAB, 0x000F0001);
      pump(30);
      test_mods_ = 0;
    } else if (cmd == "key") {  // e.g. "key ctrl+shift+end"
      test_mods_ = 0;
      std::string k = arg;
      for (;;) {
        if (k.rfind("ctrl+", 0) == 0) test_mods_ |= 1, k = k.substr(5);
        else if (k.rfind("shift+", 0) == 0) test_mods_ |= 2, k = k.substr(6);
        else break;
      }
      static const std::pair<const char*, WPARAM> keys[] = {
          {"escape", VK_ESCAPE}, {"left", VK_LEFT}, {"right", VK_RIGHT}, {"up", VK_UP},     {"down", VK_DOWN},     {"home", VK_HOME},
          {"end", VK_END},   {"pgup", VK_PRIOR},  {"pgdn", VK_NEXT}, {"back", VK_BACK},     {"delete", VK_DELETE},
          {"return", VK_RETURN}};
      bool found = false;
      for (const auto& [name, vk] : keys)
        if (k == name) ::SendMessageW(hwnd_, WM_KEYDOWN, vk, 0), found = true;
      test_mods_ = 0;
      if (!found) fail("unknown key");
    } else if (cmd == "cmd") {
      static const std::pair<const char*, int> cmds[] = {
          {"code-block", ID_EDIT_CODE_BLOCK}, {"undo", ID_EDIT_UNDO},       {"redo", ID_EDIT_REDO},         {"cut", ID_EDIT_CUT},
          {"copy", ID_EDIT_COPY},       {"paste", ID_EDIT_PASTE},       {"selectall", ID_EDIT_SELECT_ALL},
          {"save", ID_FILE_SAVE},       {"findnext", ID_EDIT_FIND_NEXT}, {"findprev", ID_EDIT_FIND_PREV},
          {"wrap", ID_VIEW_WRAP}, {"numbers", ID_VIEW_NUMBERS},       {"zoomin", ID_VIEW_ZOOM_IN},    {"zoomreset", ID_VIEW_ZOOM_RESET},
          {"zoomout", ID_VIEW_ZOOM_OUT}, {"defaults", ID_VIEW_DEFAULTS}, {"theme-system", ID_VIEW_THEME_SYSTEM},
          {"theme-light", ID_VIEW_THEME_LIGHT}, {"theme-dark", ID_VIEW_THEME_DARK},
          {"spacing-100", ID_VIEW_SPACING}, {"spacing-125", ID_VIEW_SPACING + 1}, {"spacing-150", ID_VIEW_SPACING + 2},
          {"spacing-200", ID_VIEW_SPACING + 3}, {"width-0", ID_VIEW_WIDTH}, {"width-60", ID_VIEW_WIDTH + 1},
          {"width-80", ID_VIEW_WIDTH + 2}, {"width-100", ID_VIEW_WIDTH + 3},
          {"new", ID_FILE_NEW}, {"recover", ID_FILE_RECOVER}, {"forget-places", ID_FILE_FORGET}, {"stats", ID_VIEW_STATS}};
      bool found = false;
      for (const auto& [name, id] : cmds)
        if (arg == name) ::SendMessageW(hwnd_, WM_COMMAND, id, 0), found = true;
      if (!found) fail("unknown command");
    } else if (cmd == "clip") {
      const std::wstring w = to_wide(arg);
      if (::OpenClipboard(hwnd_)) {
        ::EmptyClipboard();
        HGLOBAL g = ::GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
        auto* p = static_cast<wchar_t*>(::GlobalLock(g));
        std::copy(w.begin(), w.end(), p);
        p[w.size()] = 0;
        ::GlobalUnlock(g);
        ::SetClipboardData(CF_UNICODETEXT, g);
        ::CloseClipboard();
      } else {
        fail("cannot open clipboard");
      }
    } else if (cmd == "next-save") {  // the path that the next save dialog gives
      quiet_save_ = to_wide(arg);
    } else if (cmd == "clip-nothing") {
      if (::OpenClipboard(hwnd_)) ::EmptyClipboard(), ::CloseClipboard();
    } else if (cmd == "expect-path-start") {
      if (!to_utf8(path_).starts_with(arg)) fail("path is " + to_utf8(path_));
    } else if (cmd == "cd") {
      if (!::SetCurrentDirectoryW(to_wide(arg).c_str())) fail("cannot change the directory");
    } else if (cmd == "expect-image-name") {  // the real one; pasting uses a fixed name here
      SYSTEMTIME t;
      ::GetLocalTime(&t);
      const auto name = image_name();
      unsigned y = 0, mo = 0, d = 0, h = 0, mi = 0, s = 0;
      int end = 0;
      if (std::sscanf(name.c_str(), "image-%4u%2u%2u-%2u%2u%2u%n", &y, &mo, &d, &h, &mi, &s, &end) != 6 || end != 21 ||
          name.size() != 21 || y < t.wYear - 1u || y > t.wYear || mo < 1 || mo > 12 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 59)
        fail("name is " + name);
    } else if (cmd.starts_with("drop") || cmd == "clip-files") {
      // "a|b": as Explorer gives them. "drop TEXT a|b" before that text, "drop - a|b" on the status bar, "drop + a|b"
      // on the title bar. "-twice": again at the same point before anything is drawn; "-stale": behind an edit that
      // is not drawn yet; "-pasted": behind a paste that is not drawn yet, "-slow": and longer ago than the rule for that; "-disabled": while a dialog holds the window;
      // "-minimized".
      const bool drop = cmd != "clip-files";
      std::string_view rest = arg;
      DROPFILES head{sizeof(DROPFILES), {}, FALSE, TRUE};
      if (drop) {
        if (!hold_messages) pump(600);  // no longer the drop that came during the last one
        const std::string text = arg.substr(0, arg.find(' '));
        rest.remove_prefix(text.size() + 1);
        RECT rc;
        ::GetClientRect(hwnd_, &rc);
        const std::string shown = displayed().buffer().read(0, displayed().buffer().size());
        if (text == "-") {
          head.pt = {rc.right / 2, rc.bottom - 3};
        } else if (text == "+") {
          ::GetWindowRect(hwnd_, &rc);
          head.pt = {rc.left + 60, rc.top + 10};
          head.fNC = TRUE;
        } else if (shown.contains(text)) {
          const auto anchor = displayed().anchor(), caret = displayed().caret();
          displayed().set_caret(shown.find(text), false);
          pump(50);
          head.pt = view_.caret_point_px();
          head.pt.x += 2, head.pt.y += static_cast<int>(view_.line_height_px() / 2);
          displayed().set_caret(anchor, false);
          displayed().set_caret(caret, true);
        } else {
          fail("text not shown");
        }
      }
      std::wstring names = to_wide(std::string(rest));
      std::replace(names.begin(), names.end(), L'/', L'\\');
      std::replace(names.begin(), names.end(), L'|', L'\0');
      names.append(2, L'\0');
      const auto data = [&] {
        const HGLOBAL g = ::GlobalAlloc(GMEM_MOVEABLE, sizeof head + names.size() * sizeof(wchar_t));
        auto* p = static_cast<char*>(::GlobalLock(g));
        std::memcpy(p, &head, sizeof head);
        std::memcpy(p + sizeof head, names.data(), names.size() * sizeof(wchar_t));
        ::GlobalUnlock(g);
        return g;
      };
      last_message_.clear();
      if (drop) {
        if (cmd == "drop-stale") editor_->set_caret(0, false), editor_->insert("x\n");
        if (cmd == "drop-pasted" || cmd == "drop-slow") ::SendMessageW(hwnd_, WM_COMMAND, ID_EDIT_PASTE, 0);
        if (cmd == "drop-slow") ::Sleep(700);  // as saving a large document takes
        if (cmd == "drop-minimized") ::ShowWindow(hwnd_, SW_MINIMIZE);
        if (cmd == "drop-disabled") ::EnableWindow(hwnd_, FALSE);
        for (int i = cmd == "drop-twice" ? 2 : 1; i > 0; --i)
          ::SendMessageW(hwnd_, WM_DROPFILES, reinterpret_cast<WPARAM>(data()), 0);
        if (cmd == "drop-disabled") ::EnableWindow(hwnd_, TRUE);
        if (cmd == "drop-minimized") ::ShowWindow(hwnd_, SW_RESTORE);
        if (opening_ && !hold_messages) await_open();
      } else if (::OpenClipboard(hwnd_)) {
        ::EmptyClipboard();
        ::SetClipboardData(CF_HDROP, data());
        ::CloseClipboard();
      } else {
        fail("cannot open clipboard");
      }
    } else if (cmd == "expect-same-file") {  // "a|b"
      const auto bar = arg.find('|');
      const auto read = [](const std::string& path) {
        std::ifstream f(std::filesystem::path(to_wide(path)), std::ios::binary);
        return f ? std::string(std::istreambuf_iterator<char>(f), {}) : std::string("no file");
      };
      const auto a = read(arg.substr(0, bar));
      if (a == "no file" || a != read(arg.substr(bar + 1))) fail("files differ");
    } else if (cmd == "clip-image") {  // "<width> <height> [png|torn-png|bad-png|text|file PATH|text-file PATH]": a bitmap, and with it a real PNG of half the size, one with damaged pixels, a broken one or text
      std::istringstream in(arg);
      int w = 0, h = 0;
      std::string with;
      in >> w >> h >> with;
      const auto global = [](std::string_view bytes) {
        HGLOBAL g = ::GlobalAlloc(GMEM_MOVEABLE, bytes.size());
        std::memcpy(::GlobalLock(g), bytes.data(), bytes.size());
        ::GlobalUnlock(g);
        return g;
      };
      const auto bitmap = [](int width, int height) {
        const HDC screen = ::GetDC(nullptr);
        const HBITMAP b = ::CreateCompatibleBitmap(screen, width, height);
        ::ReleaseDC(nullptr, screen);
        return b;
      };
      const UINT png = ::RegisterClipboardFormatW(L"PNG");
      if (!::OpenClipboard(hwnd_)) {
        fail("cannot open clipboard");
      } else {
        ::EmptyClipboard();
        ::SetClipboardData(CF_BITMAP, bitmap(w, h));
        if (with == "png" || with == "torn-png") {
          const HBITMAP half = bitmap(w / 2, h / 2);
          auto bytes = win32::encode_png(half);
          if (bytes && with == "torn-png") (*bytes)[bytes->find("IDAT") + 4] = '\xff';
          ::DeleteObject(half);
          if (bytes) ::SetClipboardData(png, global(*bytes + "padding"));
          else fail("cannot encode");
        }
        if (with == "bad-png") ::SetClipboardData(png, global("\x89PNG\r\n\x1a\n and no more"));
        if (with.starts_with("text")) ::SetClipboardData(CF_UNICODETEXT, global(std::string_view("\x57\x5b\0\0", 4)));  // 字
        std::string file;
        if (with.ends_with("file") && std::getline(in >> std::ws, file)) {
          std::wstring name = to_wide(file);
          std::replace(name.begin(), name.end(), L'/', L'\\');
          name.append(2, L'\0');
          DROPFILES head{sizeof(DROPFILES), {}, FALSE, TRUE};
          ::SetClipboardData(CF_HDROP, global(std::string(reinterpret_cast<char*>(&head), sizeof head) +
                                              std::string(reinterpret_cast<const char*>(name.data()), name.size() * sizeof(wchar_t))));
        }
        ::CloseClipboard();
      }
    } else if (cmd == "expect-clip") {
      std::string got;
      if (::OpenClipboard(hwnd_)) {
        if (HANDLE h = ::GetClipboardData(CF_UNICODETEXT)) {
          got = encode_utf8(static_cast<const char16_t*>(::GlobalLock(h)));
          ::GlobalUnlock(h);
        }
        ::CloseClipboard();
      }
      if (got != arg) fail("clipboard is '" + got + "'");
    } else if (cmd == "replace-prefilled") {
      ::SendMessageW(hwnd_, WM_COMMAND, ID_EDIT_REPLACE, 0);
      if (!find_dlg_ || !::SetDlgItemTextW(find_dlg_, edt2, to_wide(arg).c_str())) {
        fail("cannot set replacement");
      } else {
        ::SendDlgItemMessageW(find_dlg_, psh2, BM_CLICK, 0, 0);
        await_find();
        ::SendDlgItemMessageW(find_dlg_, IDCANCEL, BM_CLICK, 0, 0);
      }
    } else if (cmd == "expect-replace-fields") {
      ::SendMessageW(hwnd_, WM_COMMAND, ID_EDIT_REPLACE, 0);
      wchar_t query[1024]{}, replacement[1024]{};
      if (find_dlg_) {
        if (!::IsWindowVisible(find_dlg_)) fail("replacement dialog not visible");
        ::GetDlgItemTextW(find_dlg_, edt1, query, 1024);
        ::GetDlgItemTextW(find_dlg_, edt2, replacement, 1024);
        ::SendDlgItemMessageW(find_dlg_, IDCANCEL, BM_CLICK, 0, 0);
      }
      if (to_utf8(query) + "|" + to_utf8(replacement) != arg) fail("unexpected Unicode dialog fields");
    } else if (cmd == "replace-all" || cmd == "replace-case" || cmd == "replace-one" ||
               cmd == "begin-replace" || cmd == "replace-next" || cmd == "replace-oversize" ||
               cmd == "replace-invalid") {
      last_message_.clear();
      BYTE keys[256]{};
      ::GetKeyboardState(keys);
      const auto old = keys[VK_CONTROL];
      keys[VK_CONTROL] = 0x80;
      ::SetKeyboardState(keys);
      MSG hotkey{hwnd_, WM_KEYDOWN, 'H', 1, 0, {}};
      const bool sent = ::TranslateAcceleratorW(hwnd_, accel_, &hotkey);
      keys[VK_CONTROL] = old;
      ::SetKeyboardState(keys);
      const auto bar = arg.find('|');
      if (!sent || !find_dlg_ || !::GetDlgItem(find_dlg_, edt2) || bar == std::string::npos) {
        fail("Ctrl+H did not open the replacement dialog or missing |");
        break;
      }
      ::CheckDlgButton(find_dlg_, chx2, cmd == "replace-case" ? BST_CHECKED : BST_UNCHECKED);
      const auto to = cmd == "replace-oversize" ? std::wstring(512, L'x')
                      : cmd == "replace-invalid" ? std::wstring(1, 0xd83d) : to_wide(arg.substr(bar + 1));
      if (!::SetDlgItemTextW(find_dlg_, edt1, to_wide(arg.substr(0, bar)).c_str()) ||
          !::SetDlgItemTextW(find_dlg_, edt2, to.c_str())) fail("cannot set fields");
      const int button = cmd == "replace-one" ? psh1 : cmd == "replace-next" ? IDOK : psh2;
      ::SendDlgItemMessageW(find_dlg_, button, BM_CLICK, 0, 0);
      if (!find_timer_ && last_message_.empty()) fail("dialog did not queue a command");
      hold_messages = cmd == "begin-replace";
      if (!hold_messages) {
        await_find();
        ::SendDlgItemMessageW(find_dlg_, IDCANCEL, BM_CLICK, 0, 0);
        if (find_dlg_) fail("replacement dialog still open");
      }
    } else if (cmd == "change-replacement") {
      if (!find_dlg_ || !::SetDlgItemTextW(find_dlg_, edt2, to_wide(arg).c_str())) fail("cannot edit replacement");
    } else if (cmd == "close-dialog") {
      if (find_dlg_) ::SendDlgItemMessageW(find_dlg_, IDCANCEL, BM_CLICK, 0, 0);
      if (find_dlg_) fail("dialog still open");
    } else if (cmd == "find-dialog") {
      last_message_.clear();
      ::SendMessageW(hwnd_, WM_COMMAND, ID_EDIT_FIND, 0);
      if (!find_dlg_ || !::SetDlgItemTextW(find_dlg_, edt1, to_wide(arg).c_str())) {
        fail("cannot enter query in Find dialog");
      } else {
        ::SendDlgItemMessageW(find_dlg_, IDOK, BM_CLICK, 0, 0);
        if (!find_timer_) fail("dialog did not queue a search");
        await_find();
        ::SendDlgItemMessageW(find_dlg_, IDCANCEL, BM_CLICK, 0, 0);
        if (find_dlg_) fail("dialog still open");
      }
    } else if (cmd == "find" || cmd == "begin-find") {
      last_message_.clear();
      hold_messages = cmd == "begin-find";
      find_utf8_ = arg;
      find_match_case_ = false;
      cmd_find_next(true);
      if (hold_messages && !find_timer_) fail("find was not queued");
      if (!hold_messages) await_find();
    } else if (cmd == "find-ready") {
      const auto start = ::GetTickCount64();
      // Opening a modeless dialog can queue input ahead of the timer. Allow dispatch but not publication.
      while (tasks_ && tasks_->pending() && ::GetTickCount64() - start < 5000) {
        MSG input;
        if (::PeekMessageW(&input, nullptr, 0, 0, PM_REMOVE | PM_QS_INPUT)) {
          ::TranslateMessage(&input);
          ::DispatchMessageW(&input);
        }
        pump_tasks();
      }
      while (tasks_ && !tasks_->ready() && ::GetTickCount64() - start < 5000) ::Sleep(1);
      if (!tasks_ || !tasks_->ready()) fail("no result waiting to be published");
    } else if (cmd == "await-find") {
      await_find();
    } else if (cmd == "reading" || cmd == "begin-reading") {
      last_message_.clear();
      ::SendMessageW(hwnd_, WM_COMMAND, ID_VIEW_READING, 0);
      if (cmd == "reading") await_reading();
      else hold_messages = true;
    } else if (cmd == "outline-keys") {  // what the next outline dialog receives
      last_outline_.clear();
      outline_keys_ = arg;
    } else if (cmd == "outline" || cmd == "begin-outline") {  // with the input for its real dialog
      last_message_.clear();
      last_outline_.clear();
      outline_keys_ = arg;
      ::SendMessageW(hwnd_, WM_COMMAND, ID_VIEW_OUTLINE, 0);
      if (cmd == "outline") await_reading();
      else hold_messages = true;
    } else if (cmd == "expect-outline") {  // the rows the last dialog showed; nothing: it did not open
      if (last_outline_ != arg) fail("outline is '" + last_outline_ + "'");
    } else if (cmd == "expect-outline-menu") {
      wchar_t text[64]{};
      ::GetMenuStringW(menu_, ID_VIEW_OUTLINE, text, 64, MF_BYCOMMAND);
      if (to_utf8(text) != arg) fail("menu item is '" + to_utf8(text) + "'");
    } else if (cmd == "begin-return") {  // open a file that was left in reading mode, and stop before its view is there
      hold_messages = true;
      if (!open_path(to_wide(arg)) || !reading_pending_) fail("not on the way to the reading view");
    } else if (cmd == "reading-caret") {
      if (reading_) reading_->set_caret(std::stoull(arg), false);
      else fail("not reading");
    } else if (cmd == "expect-reading-caret") {
      if (!reading_ || std::to_string(reading_->caret()) != arg)
        fail("reading caret is " + (reading_ ? std::to_string(reading_->caret()) : std::string("absent")));
    } else if (cmd == "await-reading") {
      await_reading();
    } else if (cmd == "reading-ready") {  // the worker is done but nothing is collected yet
      const auto start = ::GetTickCount64();
      while (tasks_ && !tasks_->ready() && ::GetTickCount64() - start < 5000) ::Sleep(1);
      if (!tasks_ || !tasks_->ready()) fail("no reading result waiting");
    } else if (cmd == "expect-idle") {
      settle_styles();
      if (reading_pending_ || find_timer_ || task_timer_) fail("still polling background work");
    } else if (cmd == "click" || cmd == "ctrl-click" || cmd == "ctrl-click-end" || cmd == "ctrl-click-before") {
      // A real mouse click on the first shown <text>: inside its first character, or for "-end" inside the right
      // half of its last character, for "-before" 4 px left of its first character.
      last_message_.clear();
      last_launch_.clear();
      const std::string shown = displayed().buffer().read(0, displayed().buffer().size());
      const auto at = shown.find(arg);
      if (at == std::string::npos) {
        fail("text not shown");
      } else {
        const bool end = cmd == "ctrl-click-end";
        displayed().set_caret(end ? at + arg.size() : at, false);
        view_.ensure_caret_visible();
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        pump(50);
        const POINT p = view_.caret_point_px();
        const int dx = end ? -2 : cmd == "ctrl-click-before" ? -4 : 2;
        const LPARAM where = MAKELPARAM(p.x + dx, p.y + static_cast<int>(view_.line_height_px() / 2));
        const WPARAM mods = cmd == "click" ? 0 : MK_CONTROL;
        ::SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON | mods, where);
        ::SendMessageW(hwnd_, WM_LBUTTONUP, mods, where);
      }
    } else if (cmd == "expect-launch") {
      const std::string got = last_launch_.empty() ? "none" : last_launch_;
      if (got != arg) fail("launch is " + got);
    } else if (cmd == "expect-caret-at") {
      const std::string shown = displayed().buffer().read(0, displayed().buffer().size());
      if (displayed().caret() != shown.find(arg)) fail("caret is at " + std::to_string(displayed().caret()));
    } else if (cmd == "expect-mode") {
      const std::string mode = reading_ ? "reading" : "source";
      if (mode != arg) fail("mode is " + mode);
    } else if (cmd == "expect-figures") {  // "<count> [<w>x<h>...]": the pictures the reading view drew
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(50);
      std::string got = std::to_string(view_.drawn_figures().size());
      for (const auto& d : view_.drawn_figures())
        got += ' ' + std::to_string(d.size.width) + 'x' + std::to_string(d.size.height) + (d.fits ? "" : "!");
      if (got != arg) fail("drew " + got);
    } else if (cmd == "expect-pictures") {  // pictures the reading view holds, one per figure
      const auto figures = reading_info_ ? reading_info_->figures.size() : 0;
      if (figures != reading_pictures_.size() || std::to_string(figures) != arg)
        fail("holds " + std::to_string(figures) + " figures and " + std::to_string(reading_pictures_.size()) + " pictures");
    } else if (cmd == "scroll-to") {
      view_.scroll_to_line(std::stoull(arg));
    } else if (cmd == "expect-shown") {
      const std::string got = displayed().buffer().read(0, displayed().buffer().size());
      if (got != arg) fail("shown text is '" + got + "'");
    } else if (cmd == "expect-status") {
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(50);
      if (view_.last_status().find(to_wide(arg)) == std::wstring::npos) fail("status is '" + to_utf8(view_.last_status()) + "'");
    } else if (cmd == "click-status" || cmd == "double-click-status") {
      // A real click where the bar is painted: "left" the mode badge, "right" the position entry, "bar" between.
      const auto part = arg == "left"    ? TextView::StatusPart::Badge
                        : arg == "right" ? TextView::StatusPart::Position
                        : arg == "bar"   ? TextView::StatusPart::Bar
                                         : TextView::StatusPart::None;
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      ::UpdateWindow(hwnd_);  // paint only: queued background results stay queued
      const POINT p = part == TextView::StatusPart::None ? POINT{-1, -1} : view_.status_point_px(part);
      if (p.x < 0) {
        fail("entry not shown");
      } else {
        last_message_.clear();
        last_stats_.clear();
        const LPARAM at = MAKELPARAM(p.x, p.y);
        ::SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, at);
        ::SendMessageW(hwnd_, WM_LBUTTONUP, 0, at);
        if (cmd == "double-click-status") {
          ::SendMessageW(hwnd_, WM_LBUTTONDBLCLK, MK_LBUTTON, at);
          ::SendMessageW(hwnd_, WM_LBUTTONUP, 0, at);
        }
        // Keep a view being generated observable until await-reading; never release an earlier hold.
        hold_messages = hold_messages || reading_pending_;
      }
    } else if (cmd == "expect-status-left" || cmd == "expect-status-right") {
      const auto st = view_.status();
      const std::string got = to_utf8(cmd == "expect-status-left" ? st.left : st.right);
      if (got != arg) fail("entry is '" + got + "'");
    } else if (cmd == "expect-menu-bar") {  // "0": no menu row; the client area starts under the caption
      const bool attached = ::GetMenu(hwnd_) != nullptr;
      RECT wr, cr;
      ::GetWindowRect(hwnd_, &wr);
      ::GetClientRect(hwnd_, &cr);
      RECT adj = cr;
      ::AdjustWindowRectExForDpi(&adj, static_cast<DWORD>(::GetWindowLongPtrW(hwnd_, GWL_STYLE)), attached,
                                 static_cast<DWORD>(::GetWindowLongPtrW(hwnd_, GWL_EXSTYLE)), ::GetDpiForWindow(hwnd_));
      if (attached != (arg == "1")) fail(std::string("menu bar is ") + (attached ? "attached" : "away"));
      else if (adj.bottom - adj.top != wr.bottom - wr.top) fail("client height leaves " + std::to_string((wr.bottom - wr.top) - (adj.bottom - adj.top)) + " px");
    } else if (cmd == "menu-key") {  // "alt", "f10", "space" or a letter with Alt: real system keys, ended by a timer
      menu_loop_ = menu_popup_ = -1;
      end_menu_soon();
      constexpr LPARAM alt = 1 | (1 << 29), up = alt | (1u << 30) | (1u << 31);
      if (arg == "alt") {
        ::SendMessageW(hwnd_, WM_SYSKEYDOWN, VK_MENU, alt);
        ::SendMessageW(hwnd_, WM_SYSKEYUP, VK_MENU, up);
      } else if (arg == "f10") {
        ::SendMessageW(hwnd_, WM_SYSKEYDOWN, VK_F10, 1);
        ::SendMessageW(hwnd_, WM_SYSKEYUP, VK_F10, 1 | (1u << 30) | (1u << 31));
      } else if (arg.size() == 1 || arg == "space") {
        const char ch = arg == "space" ? ' ' : arg[0];
        const WPARAM vk = ch == ' ' ? VK_SPACE : static_cast<WPARAM>(std::toupper(static_cast<unsigned char>(ch)));
        ::SendMessageW(hwnd_, WM_SYSKEYDOWN, VK_MENU, alt);
        ::SendMessageW(hwnd_, WM_SYSKEYDOWN, vk, alt);
        ::SendMessageW(hwnd_, WM_SYSCHAR, static_cast<WPARAM>(ch), alt);
        ::SendMessageW(hwnd_, WM_SYSKEYUP, vk, up);
        ::SendMessageW(hwnd_, WM_SYSKEYUP, VK_MENU, up);
      } else {
        fail("unknown key");
      }
    } else if (cmd == "expect-menu-seen") {  // "bar", "nobar" (a loop without the bar) or "none"
      const std::string got = menu_loop_ < 0 ? "none" : menu_loop_ ? "bar" : "nobar";
      if (got != arg) fail("menu loop: " + got);
    } else if (cmd == "expect-menu-popup") {  // index of the menu-bar menu opened, or "none"
      const std::string got = menu_popup_ < 0 ? "none" : std::to_string(menu_popup_);
      if (got != arg) fail("opened menu: " + got);
    } else if (cmd == "menu-item") {  // choose the item with that text, "\t" and key included, from the menu bar's menus
      UINT id = 0;
      for (int i = 0; i < ::GetMenuItemCount(menu_); ++i) {
        const HMENU popup = ::GetSubMenu(menu_, i);
        for (int k = 0; k < ::GetMenuItemCount(popup); ++k) {
          wchar_t text[128] = L"";
          ::GetMenuStringW(popup, static_cast<UINT>(k), text, 128, MF_BYPOSITION);
          if (to_wide(arg) == text) id = ::GetMenuItemID(popup, k);
        }
      }
      if (id) ::SendMessageW(hwnd_, WM_COMMAND, id, 0);
      else fail("no such item");
    } else if (cmd == "expect-menu-check") {  // "wrap|numbers|reading 0|1", read from the menu even while it is away
      const UINT id = arg.starts_with("wrap") ? ID_VIEW_WRAP : arg.starts_with("numbers") ? ID_VIEW_NUMBERS : ID_VIEW_READING;
      const UINT state = ::GetMenuState(menu_, id, MF_BYCOMMAND);
      const bool on = (state & MF_CHECKED) != 0;
      if (state == UINT(-1)) fail("no such item");
      else if (on != arg.ends_with("1")) fail(std::string("check mark is ") + (on ? "on" : "off"));
    } else if (cmd == "expect-menu-theme") {  // "system", "light" or "dark": that one is marked and no other
      const char* const names[] = {"system", "light", "dark"};
      for (UINT i = 0; i < 3; ++i) {
        const UINT state = ::GetMenuState(menu_, ID_VIEW_THEME_SYSTEM + i, MF_BYCOMMAND);
        if (state == UINT(-1) || ((state & MF_CHECKED) != 0) != (arg == names[i])) fail(std::string("wrong mark at ") + names[i]);
      }
    } else if (cmd == "expect-menu-spacing" || cmd == "expect-menu-width") {  // that value is marked and no other
      const bool spacing = cmd == "expect-menu-spacing";
      const char* const names[2][4] = {{"0", "60", "80", "100"}, {"100", "125", "150", "200"}};
      for (UINT i = 0; i < 4; ++i) {
        const UINT state = ::GetMenuState(menu_, (spacing ? ID_VIEW_SPACING : ID_VIEW_WIDTH) + i, MF_BYCOMMAND);
        if (state == UINT(-1) || ((state & MF_CHECKED) != 0) != (arg == names[spacing][i]))
          fail(std::string("wrong mark at ") + names[spacing][i]);
      }
    } else if (cmd == "source-font" || cmd == "reading-font") {  // the name chosen in the dialog; "=": confirmed as it opened; nothing: cancelled
      quiet_font_ = to_wide(arg);
      ::SendMessageW(hwnd_, WM_COMMAND, cmd == "source-font" ? ID_VIEW_SOURCE_FONT : ID_VIEW_READING_FONT, 0);
    } else if (cmd == "dialog-font") {  // the reading font, in the system's own dialog
      dialog_family = to_wide(arg);
      use_font_dialog_soon();
      ::SendMessageW(hwnd_, WM_COMMAND, ID_VIEW_READING_FONT, 0);
      dialog_family.clear();
      if (!dialog_answer.empty()) fail(dialog_answer);
    } else if (cmd == "expect-source-font" || cmd == "expect-reading-font") {  // chosen; "default": the first candidate again
      const bool source = cmd == "expect-source-font";
      const std::wstring& got = source ? view_.source_font() : view_.reading_font();
      if (got != (arg == "default" ? view_.default_font(source) : to_wide(arg))) fail("font is " + to_utf8(got));
    } else if (cmd == "expect-drawn-font") {  // "TEXT|FAMILY": as painted; "source" means the source font
      pump(50);
      const auto bar = arg.find('|');
      const std::string shown = displayed().buffer().read(0, displayed().buffer().size());
      const auto got = view_.drawn_family(shown.find(arg.substr(0, bar)));
      const std::string want = arg.substr(bar + 1);
      if (got.empty() || got != (want == "source" ? view_.source_font() : to_wide(want))) fail("drawn with " + to_utf8(got));
    } else if (cmd == "expect-stored-font") {  // "NAME FAMILY" or "NAME none"
      const auto space = arg.find(' ');
      wchar_t text[256] = {};
      DWORD size = sizeof text;
      const bool found = ::RegGetValueW(HKEY_CURRENT_USER, settings_key_, to_wide(arg.substr(0, space)).c_str(), RRF_RT_REG_SZ,
                                        nullptr, text, &size) == ERROR_SUCCESS;
      if ((found ? to_utf8(text) : "none") != arg.substr(space + 1)) fail("stored: " + to_utf8(text));
    } else if (cmd == "keep-pitch") {  // the distance of the first two painted lines
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(50);
      kept_pitch = view_.row_pitch(), kept_height = view_.line_height_px();
      if (kept_pitch <= 0) fail("fewer than two lines");
    } else if (cmd == "expect-pitch") {  // percent of the kept one, without asking for a paint
      pump(50);
      const float want = kept_pitch * std::stof(arg) / 100.0f;
      if (std::abs(view_.row_pitch() - want) > 0.1f) fail("rows are " + std::to_string(view_.row_pitch()) + " apart");
      if (std::abs(view_.line_height_px() - kept_height * std::stof(arg) / 100.0f) > 0.1f * view_.dpi() / 96.0f)  // the font's own row
        fail("a row is " + std::to_string(view_.line_height_px()) + " px high");
    } else if (cmd == "expect-wrapped-pitch") {  // percent of the kept one, between the rows of one line
      pump(50);
      const float got = view_.wrapped_pitch(), want = kept_pitch * std::stof(arg) / 100.0f;
      if (std::abs(got - want) > 0.1f) fail("wrapped rows are " + std::to_string(got) + " apart");
    } else if (cmd == "expect-bars") {  // so many painted table lines, their column separators below each other
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(50);
      const auto bars = view_.bars();
      if (bars.size() != std::stoull(arg)) fail("there are " + std::to_string(bars.size()) + " lines");
      for (size_t i = 1; i < bars.size(); ++i) {
        if (bars[i].size() != bars[0].size()) fail("line " + std::to_string(i) + " has " + std::to_string(bars[i].size()));
        for (size_t k = 0; k < std::min(bars[i].size(), bars[0].size()); ++k)
          if (std::abs(bars[i][k] - bars[0][k]) > 0.5f)
            fail("line " + std::to_string(i) + ", bar " + std::to_string(k) + ": " + std::to_string(bars[i][k]) + " instead of " + std::to_string(bars[0][k]));
      }
    } else if (cmd == "expect-text-box") {  // "N" characters wide and centred, or "full"; painted there already
      pump(50);
      if (view_.painted_left() != view_.text_left()) fail("not painted there");
      RECT rc;
      ::GetClientRect(hwnd_, &rc);
      const float all = static_cast<float>(rc.right) * 96.0f / view_.dpi(), left = view_.text_left(), wide = view_.text_width();
      if (arg == "full" ? wide < all - 30 - (reading_ ? 0 : 60)
                        : std::abs(wide - std::stof(arg) * view_.char_width()) > 0.5f || std::abs(2 * left + wide - all) > 1)
        fail("text from " + std::to_string(left) + ", " + std::to_string(wide) + " wide, in " + std::to_string(all));
    } else if (cmd == "expect-figure-box") {  // "W H": the first picture, in DIPs, and the text right below it
      pump(50);
      std::istringstream in(arg);
      float w = 0, h = 0;
      in >> w >> h;
      const auto& all = view_.drawn_figures();
      const auto below = all.empty() ? std::nullopt : view_.top_of(all[0].next);
      if (!below) fail("no picture, or no text below it");
      else if (std::abs(all[0].width - w) > 1 || std::abs(all[0].height - h) > 1 || *below < all[0].bottom - 0.1f || *below > all[0].bottom + 2)
        fail("picture " + std::to_string(all[0].width) + " x " + std::to_string(all[0].height) + ", its bottom at " +
             std::to_string(all[0].bottom) + ", text at " + std::to_string(*below));
    } else if (cmd == "focus") {
      ::SetForegroundWindow(hwnd_);
      ::SetFocus(hwnd_);
      if (::GetFocus() != hwnd_) fail("no keyboard focus");
    } else if (cmd == "expect-system-caret") {  // as high as the text; "edge": at the right end of the window
      GUITHREADINFO info{};
      info.cbSize = sizeof info;
      ::GetGUIThreadInfo(::GetCurrentThreadId(), &info);
      const LONG high = info.rcCaret.bottom - info.rcCaret.top;
      if (std::abs(static_cast<float>(high) - view_.natural_height_px()) > 1.5f) fail("system caret is " + std::to_string(high) + " px high");
      COMPOSITIONFORM form{};
      if (HIMC imc = ::ImmGetContext(hwnd_)) ::ImmGetCompositionWindow(imc, &form), ::ImmReleaseContext(hwnd_, imc);
      // Half of the added height is above the text, on the first line as on any other.
      const float above = (view_.line_height_px() - view_.natural_height_px()) / 2, k = static_cast<float>(view_.dpi()) / 96.0f;
      const float text = view_.top_of(displayed().caret_line()).value_or(-1.0e6f) * k + above;
      if (std::abs(static_cast<float>(form.ptCurrentPos.y) - text) > 1.5f)
        fail("the composition is at " + std::to_string(form.ptCurrentPos.y) + " px, the text at " + std::to_string(text));
      RECT rc;
      ::GetClientRect(hwnd_, &rc);
      if (static_cast<float>(form.ptCurrentPos.x) < (arg == "edge" ? static_cast<float>(rc.right) - 40 * k : std::floor(view_.text_left() * k)) || form.ptCurrentPos.x >= rc.right)
        fail("the composition is at " + std::to_string(form.ptCurrentPos.x) + " px of " + std::to_string(rc.right));
      CANDIDATEFORM list{};
      if (HIMC imc = ::ImmGetContext(hwnd_)) ::ImmGetCandidateWindow(imc, 0, &list), ::ImmReleaseContext(hwnd_, imc);
      if (list.ptCurrentPos.x != form.ptCurrentPos.x || std::abs(static_cast<float>(list.ptCurrentPos.y - form.ptCurrentPos.y) - view_.natural_height_px()) > 1.5f)
        fail("the candidates are at " + std::to_string(list.ptCurrentPos.x) + " " + std::to_string(list.ptCurrentPos.y) + " px");
    } else if (cmd == "expect-caret-steps") {  // Right goes through the line in that many visible steps, and a click at each leads there
      Editor& e = displayed();
      e.move_line_start(false);
      const auto line = e.caret_line();
      size_t steps = 0;
      for (POINT last{-1, -1};; ++steps) {
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        ::UpdateWindow(hwnd_);
        const auto at = e.caret();
        const POINT q = view_.caret_point_px();
        if (q.x == last.x && q.y == last.y) fail("the caret stays at " + std::to_string(q.x) + " px before byte " + std::to_string(at));
        last = q;
        // Where the direction changes, two places in the text share one on the screen: a little to either side tells them apart.
        const int middle = q.y + static_cast<int>(view_.natural_height_px() / 2);
        if (std::ranges::none_of(std::array{0, -2, 2}, [&](int dx) { return view_.offset_at_point(q.x + dx, middle) == at; }))
          fail("a click at byte " + std::to_string(at) + " leads to " + std::to_string(view_.offset_at_point(q.x, middle)));
        e.move_right(false);
        if (e.caret() == at || e.caret_line() != line) break;
      }
      if (steps != std::stoull(arg)) fail("there are " + std::to_string(steps));
    } else if (cmd == "click-at") {  // "X Y" in DIPs, whatever the view thinks is there
      std::istringstream in(arg);
      float x = 0, y = 0;
      in >> x >> y;
      const float k = view_.dpi() / 96.0f;
      const LPARAM where = MAKELPARAM(static_cast<int>(x * k), static_cast<int>(y * k));
      ::SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, where);
      ::SendMessageW(hwnd_, WM_LBUTTONUP, 0, where);
    } else if (cmd == "setting") {  // "NAME VALUE" as a number, or as text when it is not one
      const auto space = arg.find(' ');
      const std::wstring name = to_wide(arg.substr(0, space)), text = to_wide(arg.substr(space + 1));
      const bool number = !text.empty() && text.find_first_not_of(L"0123456789") == std::wstring::npos;
      const DWORD value = number ? static_cast<DWORD>(std::stoul(text)) : 0;
      if (::RegSetKeyValueW(HKEY_CURRENT_USER, settings_key_, name.c_str(), number ? REG_DWORD : REG_SZ,
                            number ? static_cast<const void*>(&value) : text.c_str(),
                            number ? sizeof value : static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t))))
        fail("cannot write the setting");
    } else if (cmd == "expect-setting") {  // "NAME VALUE" or "NAME none"
      const auto space = arg.find(' ');
      DWORD value = 0, size = sizeof value;
      const bool found = ::RegGetValueW(HKEY_CURRENT_USER, settings_key_, to_wide(arg.substr(0, space)).c_str(),
                                        RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS;
      const std::string got = found ? std::to_string(value) : "none";
      if (got != arg.substr(space + 1)) fail("stored: " + got);
    } else if (cmd == "expect-no-settings") {
      HKEY key = nullptr;
      if (::RegOpenKeyExW(HKEY_CURRENT_USER, settings_key_, 0, KEY_READ, &key) == ERROR_SUCCESS)
        ::RegCloseKey(key), fail("the key is still there");
    } else if (cmd == "keep-settings") {
      keep_settings = true;
    } else if (cmd == "expect-font-size") {
      if (static_cast<int>(view_.font_size()) != std::stoi(arg)) fail("font size is " + std::to_string(view_.font_size()));
    } else if (cmd == "expect-menu-grey") {  // "numbers 0|1"
      const UINT state = ::GetMenuState(menu_, ID_VIEW_NUMBERS, MF_BYCOMMAND);
      if (state == UINT(-1) || ((state & MF_GRAYED) != 0) != arg.ends_with("1")) fail("menu state is " + std::to_string(state));
    } else if (cmd == "expect-numbers" || cmd == "expect-numbers-now" || cmd == "expect-last-number") {
      if (cmd != "expect-numbers-now") ::InvalidateRect(hwnd_, nullptr, FALSE);  // "-now": what is on screen
      pump(50);
      const auto& numbers = view_.drawn_numbers();
      std::string got;
      float last_top = -1.0e6f;
      for (const auto& n : numbers) {
        got += (got.empty() ? "" : "|") + std::string(n.current ? "*" : "") + std::to_string(n.line);
        if (n.left < 0 || n.right <= n.left || n.right >= view_.text_left() || n.top <= last_top)
          fail("number " + std::to_string(n.line) + " touches the text, the edge or another one");
        last_top = n.top;
      }
      if (cmd != "expect-last-number" ? got != arg && !(got.empty() && arg == "none")
                                  : numbers.empty() || !numbers.back().current ||
                                        numbers.back().line != displayed().buffer().line_count())
        fail("numbers are " + got);
    } else if (cmd == "expect-number-columns") {
      if (view_.number_columns() != std::stoi(arg)) fail("columns: " + std::to_string(view_.number_columns()));
    } else if (cmd == "click-number") {  // 3 px from the window's edge, on the row of that number
      bool found = false;
      for (const auto& n : view_.drawn_numbers()) {
        if (std::to_string(n.line) != arg) continue;
        found = true;
        const LPARAM where = MAKELPARAM(3, static_cast<int>(n.top * view_.dpi() / 96.0f + view_.line_height_px() / 2));
        ::SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, where);
        for (int i = 1; i < 4; ++i) ::SendMessageW(hwnd_, WM_MOUSEMOVE, MK_LBUTTON, where + i % 2);  // the hand is not quite still
        ::SendMessageW(hwnd_, WM_LBUTTONUP, 0, where);
        break;
      }
      if (!found) fail("number not painted");
    } else if (cmd == "expect-caret-line") {
      const auto& e = displayed();
      if (e.caret_line() + 1 != std::stoull(arg) || e.caret() != *e.buffer().line_start(e.caret_line()))
        fail("caret is at line " + std::to_string(e.caret_line() + 1));
    } else if (cmd == "wrap-anyway") {
      view_.wrap_anyway(arg == "1");
      view_.set_wrap(view_.wrap());
    } else if (cmd == "type-words") {  // one line of that many short words: its rows end at other places for every width
      std::string words;
      for (int i = 0; i < std::stoi(arg); ++i) words += "w ";
      editor_->insert(words);
      after_edit();
    } else if (cmd == "scroll-rows") {
      view_.scroll_rows(std::stoll(arg));
      kept_first = view_.first_visible().value_or(0);
      if (static_cast<int64_t>(view_.top_row()) < std::stoll(arg)) fail("top row is " + std::to_string(view_.top_row()));
    } else if (cmd == "expect-top-kept") {  // the text of the top row, to the nearest row, since scroll-rows
      const auto now = view_.first_visible().value_or(0);
      const auto apart = now > kept_first ? now - kept_first : kept_first - now;
      RECT rc;
      ::GetClientRect(hwnd_, &rc);
      const float row = (static_cast<float>(rc.right) * 96.0f / view_.dpi()) / 7.5f;  // about one row of characters
      if (apart > row * 0.6f) fail("the top row starts " + std::to_string(apart) + " bytes away");
    } else if (cmd == "expect-top-line") {
      if (view_.top_line() != std::stoull(arg)) fail("top line is " + std::to_string(view_.top_line()));
    } else if (cmd == "expect-top-above") {
      if (view_.top_line() >= std::stoull(arg)) fail("top line is " + std::to_string(view_.top_line()));
    } else if (cmd == "type-lines") {  // that many line breaks as one edit
      editor_->insert(std::string(std::stoul(arg), '\n'));
      after_edit();
    } else if (cmd == "client-width") {  // in pixels; 0 goes back
      RECT frame, client;
      ::GetWindowRect(hwnd_, &frame);
      ::GetClientRect(hwnd_, &client);
      if (!before_width) before_width = frame.right - frame.left;
      const int width = arg == "0" ? *std::exchange(before_width, std::nullopt)
                                   : std::stoi(arg) + (frame.right - frame.left) - client.right;
      ::SetWindowPos(hwnd_, nullptr, 0, 0, width, frame.bottom - frame.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
      pump(50);
    } else if (cmd == "accel") {  // "ctrl+<key>" or "ctrl+shift+<key>" through the accelerator table, as the message loop does
      const char k = arg.empty() ? 0 : arg.back();
      const WPARAM vk = k == '/' ? VK_OEM_2 : static_cast<WPARAM>(std::toupper(static_cast<unsigned char>(k)));
      BYTE keys[256], saved[256];
      ::GetKeyboardState(saved);
      std::memcpy(keys, saved, sizeof keys);
      keys[VK_CONTROL] = keys[VK_LCONTROL] = 0x80;
      if (arg.starts_with("ctrl+shift+")) keys[VK_SHIFT] = keys[VK_LSHIFT] = 0x80;
      ::SetKeyboardState(keys);
      MSG msg{hwnd_, WM_KEYDOWN, vk, 1, 0, {}};
      const bool done = ::TranslateAcceleratorW(hwnd_, accel_, &msg) != 0;
      ::SetKeyboardState(saved);
      if (!done) fail("no accelerator");
    } else if (cmd == "context-menu") {  // Shift+F10; with an argument, choose that item
      quiet_pick_ = to_wide(arg);
      quiet_picked_ = false;
      last_context_.clear();
      ::SendMessageW(hwnd_, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(hwnd_), static_cast<LPARAM>(-1));
      if (!arg.empty() && !quiet_picked_) fail("item not available");
    } else if (cmd == "right-click") {  // a real right click just left of the caret, or at the start of its row ("line-start")
      last_context_.clear();
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      ::UpdateWindow(hwnd_);
      const POINT p = view_.caret_point_px();
      const LPARAM where = MAKELPARAM(arg == "line-start" ? 8 : p.x - 2,
                                      p.y + static_cast<int>(view_.line_height_px() / 2));
      ::SendMessageW(hwnd_, WM_RBUTTONDOWN, MK_RBUTTON, where);
      ::SendMessageW(hwnd_, WM_RBUTTONUP, 0, where);
      if (last_context_.empty()) fail("no context menu");
    } else if (cmd == "context-menu-at") {  // "caption", "scrollbar" or "status": WM_CONTEXTMENU at that screen point
      last_context_.clear();
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      ::UpdateWindow(hwnd_);
      POINT p{-1, -1};
      if (arg == "caption") {
        RECT wr;
        ::GetWindowRect(hwnd_, &wr);
        for (LONG y = wr.top; y < wr.top + 80 && p.x < 0; ++y)
          if (::SendMessageW(hwnd_, WM_NCHITTEST, 0, MAKELPARAM(wr.left + 100, y)) == HTCAPTION) p = {wr.left + 100, y};
      } else if (arg == "scrollbar") {
        SCROLLBARINFO sb{};
        sb.cbSize = sizeof sb;
        if (::GetScrollBarInfo(hwnd_, OBJID_VSCROLL, &sb))
          p = {(sb.rcScrollBar.left + sb.rcScrollBar.right) / 2, (sb.rcScrollBar.top + sb.rcScrollBar.bottom) / 2};
      } else if (arg == "status") {
        p = view_.status_point_px(TextView::StatusPart::Bar);
        if (p.x >= 0) ::ClientToScreen(hwnd_, &p);
      }
      if (arg == "keyboard32") {
        ::SendMessageW(hwnd_, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(hwnd_), static_cast<LPARAM>(0xFFFFFFFFu));
      } else if (p.x < 0 && arg != "caption") {
        fail("no such place");
      } else if (p.x < 0) {
        fail("caption not found");
      } else {
        end_menu_soon();  // the system menu the caption may open
        ::SendMessageW(hwnd_, WM_CONTEXTMENU, reinterpret_cast<WPARAM>(hwnd_), MAKELPARAM(p.x, p.y));
      }
    } else if (cmd == "expect-context") {
      if (last_context_ != arg) fail("context menu is '" + last_context_ + "'");
    } else if (cmd == "expect-drawn-left") {  // what a paint shows now, without forcing a repaint
      ::UpdateWindow(hwnd_);
      const std::string got = to_utf8(view_.drawn_status().left);
      if (got != arg) fail("painted badge is '" + got + "'");
    } else if (cmd == "expect-stats") {
      if (last_stats_ != arg) fail("stats are '" + last_stats_ + "'");
    } else if (cmd == "begin-stats" || cmd == "await-stats") {  // stop before the count is collected; wait for it
      hold_messages = cmd == "begin-stats";
      if (hold_messages) ::SendMessageW(hwnd_, WM_COMMAND, ID_VIEW_STATS, 0);
      const auto start = ::GetTickCount64();
      while (!hold_messages && counting_ && ::GetTickCount64() - start < 30000) pump(10);
      if (counting_ != hold_messages) fail(counting_ ? "still counting" : "not counting");
    } else if (cmd == "panel-key") {  // "tab", "enter", "esc" or "ctrl+s", as the message loop gets it with the focus in the panel
      const HWND focus = ::GetFocus();
      const bool ctrl = arg == "ctrl+s";
      BYTE keys[256] = {}, before[256] = {};
      ::GetKeyboardState(before);
      if (ctrl) keys[VK_CONTROL] = 0x80;
      ::SetKeyboardState(keys);
      MSG key{focus, WM_KEYDOWN, WPARAM(ctrl ? 'S' : arg == "tab" ? VK_TAB : arg == "enter" ? VK_RETURN : VK_ESCAPE), 1, 0, {}};
      if (!stats_dlg_ || !::IsChild(stats_dlg_, focus)) fail("the focus is not in the panel");
      else if (!pre_translate(key)) fail("not taken");
      ::SetKeyboardState(before);
    } else if (cmd == "panel-focus") {  // "recount" or "close"
      if (!stats_dlg_ || ::GetFocus() != ::GetDlgItem(stats_dlg_, arg == "close" ? IDCANCEL : IDOK)) fail("elsewhere");
    } else if (cmd == "expect-panel-on-screen") {  // with the window moved so that its lower right part is not
      RECT place, old;
      ::GetWindowRect(hwnd_, &old);
      MONITORINFO monitor{sizeof monitor, {}, {}, 0};
      ::GetMonitorInfoW(::MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor);
      const RECT& work = monitor.rcWork;
      ::SetWindowPos(hwnd_, nullptr, work.right - 200, work.bottom - 200, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      ::SendMessageW(hwnd_, WM_COMMAND, ID_VIEW_STATS, 0);
      ::GetWindowRect(stats_dlg_, &place);
      if (place.left < work.left || place.top < work.top || place.right > work.right || place.bottom > work.bottom)
        fail("it is at " + std::to_string(place.left) + ", " + std::to_string(place.top));
      ::SetWindowPos(hwnd_, nullptr, old.left, old.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    } else if (cmd == "stats-button") {  // "recount" or "close"
      if (!stats_dlg_) fail("no panel");
      else ::SendDlgItemMessageW(stats_dlg_, arg == "close" ? IDCANCEL : IDOK, BM_CLICK, 0, 0);
    } else if (cmd == "expect-panels") {
      size_t panels = 0;
      for (HWND p = nullptr; (p = ::FindWindowExW(nullptr, p, L"#32770", L"文档统计")) != nullptr;) panels += ::IsWindowVisible(p) != 0;
      if (panels != std::stoull(arg)) fail("there are " + std::to_string(panels));
    } else if (cmd == "expect-stats-panel" || cmd == "expect-stats-note") {  // the values with '|', "—" for none at all
      wchar_t text[512] = {};
      ::GetDlgItemTextW(stats_dlg_, cmd == "expect-stats-note" ? kStatsNote : kStatsValues, text, 512);
      std::string got = to_utf8(text);
      std::ranges::replace(got, '\n', '|');
      if (got == "—|—|—|—|—|—|—") got = "—";
      if (cmd == "expect-stats-note" ? got.find(arg) == std::string::npos : got != arg) fail("the panel shows '" + got + "'");
    } else if (cmd == "expect-stats-fit") {  // "[<value>]": also with that as the last value, no text is wider or higher than its place
      if (!arg.empty()) set_stats(L"内容已变化，请重新统计", L"1\n2\n3\n4\n5\n6\n" + to_wide(arg));
      for (const int id : {int{kStatsNote}, int{kStatsLabels}, int{kStatsValues}}) {
        const HWND item = ::GetDlgItem(stats_dlg_, id);
        wchar_t text[512] = {};
        ::GetWindowTextW(item, text, 512);
        RECT place, need{};
        ::GetClientRect(item, &place);
        const HDC dc = ::GetDC(item);
        const HGDIOBJ old = ::SelectObject(dc, reinterpret_cast<HGDIOBJ>(::SendMessageW(item, WM_GETFONT, 0, 0)));
        ::DrawTextW(dc, text, -1, &need, DT_CALCRECT | DT_NOPREFIX);
        ::SelectObject(dc, old);
        ::ReleaseDC(item, dc);
        if (need.right > place.right || need.bottom > place.bottom)
          fail(std::to_string(id) + " needs " + std::to_string(need.right) + " x " + std::to_string(need.bottom) + " of " +
               std::to_string(place.right) + " x " + std::to_string(place.bottom));
      }
    } else if (cmd == "expect-stats-has") {
      bool found = false;
      for (size_t at = 0; at <= last_stats_.size();) {
        size_t bar = last_stats_.find('|', at);
        if (bar == std::string::npos) bar = last_stats_.size();
        std::string item = last_stats_.substr(at, bar - at);
        if (!item.empty() && item[0] == '-') item.erase(0, 1);
        found = found || item == arg;
        at = bar + 1;
      }
      if (!found) fail("stats are '" + last_stats_ + "'");
    } else if (cmd == "width") {  // client width in DIPs
      const int want = ::MulDiv(std::stoi(arg), static_cast<int>(view_.dpi()), 96);
      RECT wr, cr;
      ::GetWindowRect(hwnd_, &wr);
      ::GetClientRect(hwnd_, &cr);
      ::SetWindowPos(hwnd_, nullptr, 0, 0, wr.right - wr.left - cr.right + want, wr.bottom - wr.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
      pump(50);
      ::GetClientRect(hwnd_, &cr);
      if (cr.right != want) fail("client width is " + std::to_string(cr.right) + " px");
    } else if (cmd == "theme") {  // "dark", "light" or "none": the setting, then the message Windows sends
      const DWORD light = arg == "light";
      if (arg == "none") ::RegDeleteKeyW(HKEY_CURRENT_USER, theme_key_);
      else if (::RegSetKeyValueW(HKEY_CURRENT_USER, theme_key_, L"AppsUseLightTheme", REG_DWORD, &light, sizeof light))
        fail("cannot write the test setting");
      ::SendMessageW(hwnd_, WM_SETTINGCHANGE, 0, reinterpret_cast<LPARAM>(L"ImmersiveColorSet"));
    } else if (cmd == "keep-top") {
      kept_top = view_.top_line();
      if (!kept_top) fail("not scrolled");
    } else if (cmd == "expect-kept-top") {
      if (view_.top_line() != kept_top) fail("top line went from " + std::to_string(kept_top) + " to " + std::to_string(view_.top_line()));
    } else if (cmd == "forget-restyled") {
      restyled_ = 0;
    } else if (cmd == "expect-no-flash") {  // first step: the window was shown in its theme at once
      if (restyled_shown_) fail("the theme changed after the window was shown");
    } else if (cmd == "ctrl-wheel") {  // notches
      ::SendMessageW(hwnd_, WM_MOUSEWHEEL, MAKEWPARAM(MK_CONTROL, std::stoi(arg) * WHEEL_DELTA), 0);
    } else if (cmd == "setting-bytes") {  // NAME: four bytes of 0 that are not a number
      const DWORD zero = 0;
      if (::RegSetKeyValueW(HKEY_CURRENT_USER, settings_key_, to_wide(arg).c_str(), REG_BINARY, &zero, sizeof zero))
        fail("cannot write the setting");
    } else if (cmd == "settings-subkey") {
      if (::RegSetKeyValueW(HKEY_CURRENT_USER, (std::wstring(settings_key_) + L"\\Sub").c_str(), L"x", REG_SZ, L"", 2))
        fail("cannot write the key");
    } else if (cmd == "expect-restyled") {  // since then, or since the last time asked
      if (std::to_string(restyled_) != arg) fail("restyled " + std::to_string(restyled_) + " times");
      restyled_ = 0;
    } else if (cmd == "expect-theme") {  // the painted colours, and their contrast (WCAG)
      pump(50);
      const auto lum = [](const D2D1_COLOR_F& c) {
        const auto f = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * f(c.r) + 0.7152f * f(c.g) + 0.0722f * f(c.b);
      };
      const auto ratio = [&](const D2D1_COLOR_F& a, const D2D1_COLOR_F& b) {
        return (std::max(lum(a), lum(b)) + 0.05f) / (std::min(lum(a), lum(b)) + 0.05f);
      };
      const auto p = view_.painted();
      if ((lum(p.back) < 0.2f) != (arg == "dark") || (lum(p.bar) < 0.2f) != (arg == "dark")) fail("wrong background");
      const std::tuple<const char*, float, float> pairs[] = {
          {"text", ratio(p.text, p.back), 4.5f},  {"code", ratio(p.code, p.back), 4.5f},
          {"link", ratio(p.link, p.back), 4.5f},  {"dim", ratio(p.dim, p.back), 4.5f},
          {"heading", ratio(p.heading, p.back), 4.5f}, {"quote", ratio(p.quote, p.back), 4.5f},
          {"code on its background", ratio(p.code, p.code_back), 4.5f},
          {"mark on a code background", ratio(p.dim, p.code_back), 4.0f},
          {"selected text", ratio(p.text, p.selection), 4.5f},
          {"selected code", ratio(p.code, p.selection), 3.0f}, {"selected link", ratio(p.link, p.selection), 3.0f},
          {"selected mark", ratio(p.dim, p.selection), 3.0f}, {"selected heading", ratio(p.heading, p.selection), 3.0f},
          {"selected quote", ratio(p.quote, p.selection), 3.0f}, {"status", ratio(p.bar_text, p.bar), 4.5f},
          {"caret", ratio(p.caret, p.back), 3.0f}};
      for (const auto& [name, got, least] : pairs)
        if (got < least) fail(std::string(name) + " contrast is " + std::to_string(got));
    } else if (cmd == "dpi") {  // WM_DPICHANGED with a suggested rectangle; 96 goes back to the first one
      RECT r;
      ::GetWindowRect(hwnd_, &r);
      if (!before_dpi) before_dpi = r;
      const int dpi = std::stoi(arg);
      if (dpi == 96) r = *std::exchange(before_dpi, std::nullopt);
      else r.right = r.left + 1200, r.bottom = r.top + 760;  // fits the test screen
      ::SendMessageW(hwnd_, WM_DPICHANGED, MAKEWPARAM(dpi, dpi), reinterpret_cast<LPARAM>(&r));
      RECT now;
      ::GetWindowRect(hwnd_, &now);
      if (!::EqualRect(&now, &r)) fail("the suggested rectangle was not used");
      if (view_.dpi() != static_cast<UINT>(dpi)) fail("the view kept its DPI");
    } else if (cmd == "expect-frame") {  // what was painted without being asked to covers the client area
      pump(50);
      RECT rc;
      ::GetClientRect(hwnd_, &rc);
      const float k = static_cast<float>(view_.dpi()) / 96.0f;
      const auto& bar = view_.drawn_status().bar;
      if (std::abs(bar.right * k - static_cast<float>(rc.right)) > 1 || std::abs(bar.bottom * k - static_cast<float>(rc.bottom)) > 1)
        fail("painted " + std::to_string(bar.right * k) + " x " + std::to_string(bar.bottom * k) + " px of " +
             std::to_string(rc.right) + " x " + std::to_string(rc.bottom));
    } else if (cmd == "expect-caret-clear") {  // the whole caret is in the text area, above the status bar
      pump(50);
      const POINT p = view_.caret_point_px();
      const float top = view_.drawn_status().bar.top * static_cast<float>(view_.dpi()) / 96.0f;
      if (p.x <= 0 || p.y < 0 || static_cast<float>(p.y) + view_.natural_height_px() > top + 1)
        fail("caret at " + std::to_string(p.y) + " px, status bar at " + std::to_string(top));
    } else if (cmd == "expect-initial-size") {  // "<dpi> <work width> <work height> <width> <height>"
      std::istringstream in(arg);
      UINT dpi = 0;
      SIZE work{}, want{};
      in >> dpi >> work.cx >> work.cy >> want.cx >> want.cy;
      const SIZE got = initial_size(dpi, work);
      if (got.cx != want.cx || got.cy != want.cy) fail(std::to_string(got.cx) + " x " + std::to_string(got.cy));
    } else if (cmd == "expect-fit" || cmd == "expect-workspace") {
      // "<rect> <dpi> <work area> <dpi> <rect>", or "<rect> <work area> <monitor> <rect>"
      std::istringstream in(arg);
      RECT r{}, a{}, b{}, want{};
      UINT from = 96, to = 96;
      const auto rect = [&](RECT& x) { in >> x.left >> x.top >> x.right >> x.bottom; };
      rect(r);
      if (cmd == "expect-fit") in >> from, rect(a), in >> to;
      else rect(a), rect(b);
      rect(want);
      const bool complete = !in.fail();
      RECT border{};  // optional
      rect(border);
      const RECT got = cmd == "expect-fit" ? fit_window(r, from, a, to, border) : from_workspace(r, a, b);
      if (!complete || !::EqualRect(&got, &want))
        fail(std::to_string(got.left) + " " + std::to_string(got.top) + " " + std::to_string(got.right) + " " + std::to_string(got.bottom));
    } else if (cmd == "move-window" || cmd == "expect-window") {  // "<left> <top> <width> <height>" on the screen
      std::istringstream in(arg);
      int x = 0, y = 0, w = 0, h = 0;
      in >> x >> y >> w >> h;
      if (cmd == "move-window") ::SetWindowPos(hwnd_, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
      RECT r;
      ::GetWindowRect(hwnd_, &r);
      if (r.left != x || r.top != y || r.right - r.left != w || r.bottom - r.top != h)
        fail(std::to_string(r.left) + " " + std::to_string(r.top) + " " + std::to_string(r.right - r.left) + " " + std::to_string(r.bottom - r.top));
    } else if (cmd == "expect-window-beside") {  // that size, a little lower and to the right
      std::istringstream in(arg);
      int x = 0, y = 0, w = 0, h = 0;
      in >> x >> y >> w >> h;
      RECT r;
      ::GetWindowRect(hwnd_, &r);
      if (r.left < x + 10 || r.left > x + 60 || r.left - x != r.top - y || r.right - r.left != w || r.bottom - r.top != h)
        fail(std::to_string(r.left) + " " + std::to_string(r.top) + " " + std::to_string(r.right - r.left) + " " + std::to_string(r.bottom - r.top));
    } else if (cmd == "end-session") {  // what Windows sends after everybody agreed (1) or somebody refused (0)
      ::SendMessageW(hwnd_, WM_ENDSESSION, arg == "1", 0);
    } else if (cmd == "expect-shown-in-place") {  // it did not move after it was shown
      RECT r;
      ::GetWindowRect(hwnd_, &r);
      if (!::EqualRect(&r, &start_rect_)) fail("shown at " + std::to_string(start_rect_.left) + " " + std::to_string(start_rect_.top));
    } else if (cmd == "request") {  // "<have|only|take|type> <0|1> <path>": what another process would be told; "type": and an "x" typed at once
      const auto path = to_wide(arg.substr(7));
      auto bytes = pack_request({arg.starts_with("have") ? Ask::Show : arg.starts_with("only") ? Ask::Have : Ask::Take, platform::file_version(arg.substr(7)), ::GetTickCount64() + 1000, path});
      COPYDATASTRUCT data{kFileRequest, static_cast<DWORD>(bytes.size()), bytes.data()};
      const bool yes = ::SendMessageW(hwnd_, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data)) != 0;
      if (yes != (arg[5] == '1')) fail(yes ? "answered yes" : "answered no");
      if (arg.starts_with("type")) ::SendMessageW(hwnd_, WM_CHAR, L'x', 0);
    } else if (cmd == "bad-request") {  // a blank window must not take any of these
      FileRequest request{Ask::Take, {}, ::GetTickCount64() + 1000, to_wide(arg.substr(arg.find(' ') + 1))};
      const auto kind = arg.substr(0, arg.find(' '));
      if (kind == "late") request.deadline = ::GetTickCount64() - 1;
      if (kind == "relative") request.path = file_name(request.path);
      if (kind == "embedded") request.path[request.path.size() - 2] = L'\0';
      auto bytes = pack_request(request);
      COPYDATASTRUCT data{kFileRequest, static_cast<DWORD>(bytes.size()), bytes.data()};
      if (kind == "unterminated") data.cbData -= 2;
      if (kind == "odd") data.cbData -= 1;
      if (kind == "short") data.cbData = 34;
      if (kind == "none") data = {kFileRequest, 0, nullptr};
      if (kind == "magic") data.dwData ^= 1;
      if (kind == "kind") bytes[0] = 3;  // for a window that has the file: it may not count as the other question
      if (::SendMessageW(hwnd_, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data)) || !expected_path_.empty()) fail("it was taken");
    } else if (cmd == "lock-and-ask") {  // "<0|1> <path>": as a new process that is ahead of a window waiting for the lock
      const OpenLock lock;
      log << "locked\n";
      log.flush();
      pump(2500);
      const auto start = ::GetTickCount64();
      const bool yes = hand_over(to_wide(arg.substr(2)), true);
      const auto ms = ::GetTickCount64() - start;
      if (yes != (arg[0] == '1') || ms > 1000) fail((yes ? "yes after " : "no after ") + std::to_string(ms) + " ms");
    } else if (cmd == "await-title") {  // of a visible window of another process, within 15 s
      const auto there = [&] {
        for (HWND w = nullptr; (w = ::FindWindowExW(nullptr, w, kClass, nullptr)) != nullptr;) {
          wchar_t t[512] = {};
          ::GetWindowTextW(w, t, 512);
          if (w != hwnd_ && ::IsWindowVisible(w) && to_utf8(t) == arg) return true;
        }
        return false;
      };
      for (const auto start = ::GetTickCount64(); !there() && ::GetTickCount64() - start < 15000;) pump(50);
      if (!there()) fail("no such window");
    } else if (cmd == "close-window") {  // of another process, by its title
      for (HWND w = nullptr; (w = ::FindWindowExW(nullptr, w, kClass, to_wide(arg).c_str())) != nullptr;)
        if (w != hwnd_) ::PostMessageW(w, WM_CLOSE, 0, 0);
    } else if (cmd == "places") {  // from now on places are stored, where the next process finds them
      places_key_ = L"Software\\markdow-self-test\\Places";
    } else if (cmd == "expect-places" || cmd == "damage-places" || cmd == "damage-place" || cmd == "expect-place-used") {
      // How many; or make all unreadable, or the one with that time; or "<used> <0|1>": is there one with that time?
      std::vector<std::wstring> names;
      bool used = false;
      wchar_t name[64];
      char data[sizeof(Place)];
      HKEY key = nullptr;
      if (::RegOpenKeyExW(HKEY_CURRENT_USER, places_key_, 0, KEY_READ, &key) == ERROR_SUCCESS) {
        for (DWORD length = 64, size = sizeof data; ::RegEnumValueW(key, static_cast<DWORD>(names.size()), name, &length, nullptr, nullptr,
                                                                   reinterpret_cast<BYTE*>(data), &size) == ERROR_SUCCESS;
             length = 64, size = sizeof data) {
          names.emplace_back(name);
          const auto place = decode_place({data, size});
          const bool that = place && place->used == std::strtoull(arg.c_str(), nullptr, 10);
          used |= that;
          if (that && cmd == "damage-place") ::RegSetKeyValueW(HKEY_CURRENT_USER, places_key_, name, REG_BINARY, "bad", 3);
        }
        ::RegCloseKey(key);
      }
      if (cmd == "expect-places" && names.size() != std::stoull(arg)) fail("there are " + std::to_string(names.size()));
      if (cmd == "expect-place-used" && used != arg.ends_with(" 1")) fail(used ? "there is one" : "there is none");
      if (cmd == "damage-places")
        for (const auto& n : names) ::RegSetKeyValueW(HKEY_CURRENT_USER, places_key_, n.c_str(), REG_BINARY, "bad", 3);
    } else if (cmd == "fill-places") {  // that many files, used at the times 1, 2 and so on
      for (Place place; place.used < std::stoull(arg);) {
        ++place.used;
        wchar_t name[17];
        swprintf(name, 17, L"%016llx", static_cast<unsigned long long>(place.used));
        const std::string bytes = encode_place(place);
        ::RegSetKeyValueW(HKEY_CURRENT_USER, places_key_, name, REG_BINARY, bytes.data(), static_cast<DWORD>(bytes.size()));
      }
    } else if (cmd == "expect-line-column") {  // "<line, from 1> <characters before the caret>"
      const std::string got = std::to_string(editor_->caret_line() + 1) + " " + std::to_string(editor_->caret_column());
      if (got != arg) fail("caret is at " + got);
    } else if (cmd == "remember-last-line") {  // the last one with all of its rows on screen
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(50);
      remembered_top = view_.last_whole_line();
    } else if (cmd == "expect-paged") {  // on by a page, and the remembered line is still there
      if (view_.top_line() > remembered_top || view_.top_line() + 2 < remembered_top)
        fail("line " + std::to_string(remembered_top) + " was the last, the top is now " + std::to_string(view_.top_line()));
    } else if (cmd == "remember-top") {
      remembered_top = view_.top_line();
    } else if (cmd == "expect-top-remembered") {
      if (view_.top_line() != remembered_top) fail("top line went from " + std::to_string(remembered_top) + " to " + std::to_string(view_.top_line()));
    } else if (cmd == "expect-page-filled") {  // text down to the bottom, or all of it
      const uint64_t line = view_.top_line();
      const uint32_t row = view_.top_row();
      if (line || row) {  // rows differ in height: with one more above, the end must no longer fit
        view_.scroll_rows(-1);
        if (view_.side_of(displayed().buffer().size()) == 0) fail("there is room above line " + std::to_string(line));
        view_.scroll_to_line(line, row);
      }
    } else if (cmd == "expect-top-row") {
      if (view_.top_row() != std::stoul(arg)) fail("top row is " + std::to_string(view_.top_row()));
    } else if (cmd == "no-message") {
      last_message_.clear();
    } else if (cmd == "expect-windows") {  // of all processes, within 15 s
      size_t shown = 0;
      for (const auto start = ::GetTickCount64(); ::GetTickCount64() - start < 15000; pump(100)) {
        shown = windows_shown();
        if (shown == std::stoull(arg)) break;
      }
      if (shown != std::stoull(arg)) fail("there are " + std::to_string(shown));
    } else if (cmd == "await-text") {  // from another process, within 15 s
      const auto text = [&] { return editor_->buffer().read(0, editor_->buffer().size()); };
      for (const auto start = ::GetTickCount64(); text() != arg && ::GetTickCount64() - start < 15000;) pump(50);
      if (text() != arg) fail("text is '" + text() + "'");
    } else if (cmd == "await-file") {  // the test script says that it is done
      const auto there = [&] { return std::filesystem::exists(std::filesystem::path(to_wide(arg))); };
      for (const auto start = ::GetTickCount64(); !there() && ::GetTickCount64() - start < 40000;) pump(50);
      if (!there()) fail("it never came");
    } else if (cmd == "enable") {  // "0": as while one of our dialogs is open
      ::EnableWindow(hwnd_, arg == "1");
    } else if (cmd == "open-find") {
      cmd_find_dialog();
      if (!find_dlg_) fail("no dialog");
    } else if (cmd == "close-find") {
      ::SendDlgItemMessageW(find_dlg_, IDCANCEL, BM_CLICK, 0, 0);
      if (find_dlg_) fail("still open");
    } else if (cmd == "hang") {  // answer nobody
      log.flush();
      ::Sleep(static_cast<DWORD>(std::stoul(arg)));
    } else if (cmd == "hold-lock") {  // others wait, and ask at the same moment afterwards
      OpenLock lock;
      log << "locked\n";
      log.flush();
      pump(static_cast<DWORD>(std::stoul(arg)));
    } else if (cmd == "expect-foreground") {
      if (::GetForegroundWindow() != hwnd_ || ::IsIconic(hwnd_)) fail("another window, or minimized");
    } else if (cmd == "show-window") {  // "max", "min" or "normal"
      ::ShowWindow(hwnd_, arg == "max" ? SW_SHOWMAXIMIZED : arg == "min" ? SW_MINIMIZE : SW_RESTORE);
      pump(50);
    } else if (cmd == "expect-zoomed") {
      if ((::IsZoomed(hwnd_) != FALSE) != (arg == "1") || ::IsIconic(hwnd_))
        fail("zoomed " + std::to_string(::IsZoomed(hwnd_)) + ", iconic " + std::to_string(::IsIconic(hwnd_)));
    } else if (cmd == "setting-window") {  // "<version> <dpi> <left> <top> <right> <bottom> <maximized> [<border>]"
      std::istringstream in(arg);
      LONG v[11] = {};
      for (int i = 0; i < 7; ++i) in >> v[i];
      const bool complete = !in.fail();
      for (int i = 7; i < 11 && in >> v[i];) ++i;
      if (!complete || ::RegSetKeyValueW(HKEY_CURRENT_USER, settings_key_, L"Window", REG_BINARY, v, sizeof v)) fail("cannot write the setting");
    } else if (cmd == "expect-initial-window") {  // what create() made on this screen
      const std::string got = std::to_string(started.cx) + " " + std::to_string(started.cy);
      if (got != arg) fail("started with " + got);
    } else if (cmd == "expect-status-fit") {  // both painted entries inside the bar, apart, and the badge whole
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      ::UpdateWindow(hwnd_);
      const auto& st = view_.drawn_status();
      const auto inside = [&](const D2D1_RECT_F& r) {
        return r.left >= st.bar.left && r.right <= st.bar.right && r.top >= st.bar.top && r.bottom <= st.bar.bottom;
      };
      if (!inside(st.left_rect) || !inside(st.right_rect)) fail("an entry leaves the bar");
      else if (!st.right.empty() && st.left_rect.right > st.right_rect.left) fail("entries overlap");
      else if (st.left_rect.right - st.left_rect.left < view_.status_text_width(st.left)) fail("badge is cut");
    } else if (cmd == "sweep-status-width") {
      // Narrow the window 10 DIP at a time until it will not shrink: at every width the painted entries fit,
      // and the right entry goes from "行 N，列 M" to "行 N" to nothing, in that order and never back.
      const int dpi = static_cast<int>(view_.dpi());
      int stage = 0;  // 0 full, 1 line only, 2 none
      bool seen[3] = {};
      for (int dip = dpi > 96 ? 600 : 1000; dip >= 60; dip -= 10) {  // the test screen is 1280 px wide
        const int want = ::MulDiv(dip, dpi, 96);
        RECT wr, cr;
        ::GetWindowRect(hwnd_, &wr);
        ::GetClientRect(hwnd_, &cr);
        ::SetWindowPos(hwnd_, nullptr, 0, 0, wr.right - wr.left - cr.right + want, wr.bottom - wr.top,
                       SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        ::GetClientRect(hwnd_, &cr);
        if (cr.right != want) break;  // the system minimum
        ::InvalidateRect(hwnd_, nullptr, FALSE);
        ::UpdateWindow(hwnd_);
        const auto& st = view_.drawn_status();
        const int now = st.right.empty() ? 2 : st.right.find(L"，列") == std::wstring::npos ? 1 : 0;
        const std::string at = " at " + std::to_string(dip) + " DIP";
        if (now < stage) { fail("right entry grew back" + at); break; }
        if (!st.right.empty() && st.left_rect.right > st.right_rect.left) { fail("entries overlap" + at); break; }
        if (st.left_rect.left < st.bar.left || st.right_rect.right > st.bar.right) { fail("an entry leaves the bar" + at); break; }
        if (st.left_rect.right - st.left_rect.left < view_.status_text_width(st.left)) { fail("badge is cut" + at); break; }
        stage = now;
        seen[now] = true;
      }
      if (!seen[0] || !seen[1] || !seen[2]) fail("stages seen: full " + std::to_string(seen[0]) + ", line " +
                                                std::to_string(seen[1]) + ", none " + std::to_string(seen[2]));
    } else if (cmd == "await-styles") {
      settle_styles();
    } else if (cmd == "expect-style-runs") {
      if (style_runs_.size() != std::stoull(arg)) fail("there are " + std::to_string(style_runs_.size()));
    } else if (cmd == "expect-format" || cmd == "expect-format-now") {
      // "<shown text>|bold,italic,strike,underline,mono,code,dim,large,link,heading,quote,back" or "...|plain"; "!code":
      // without it. "-now" takes what is on screen, without asking for a paint.
      if (!reading_ && !preview_ && !view_.shows(style_runs_)) fail("the view has other runs");
      if (cmd == "expect-format") ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(50);
      const auto bar = arg.find('|');
      const std::string shown = displayed().buffer().read(0, displayed().buffer().size());
      const auto at = shown.find(arg.substr(0, bar));
      const auto f = at == std::string::npos ? TextView::Format{} : view_.format_at(at);
      if (!f.found) fail("text not painted");
      std::stringstream wanted(arg.substr(bar + 1));
      for (std::string attr; std::getline(wanted, attr, ',');) {
        const bool without = attr.starts_with('!');
        if (without) attr.erase(0, 1);
        // Headings grow only with precise layout; the grid estimate must keep the body size instead.
        const bool have = attr == "bold" ? f.bold : attr == "italic" ? f.italic : attr == "strike" ? f.strike
                        : attr == "underline" ? f.underline : attr == "mono" ? f.mono : attr == "code" ? f.code
                        : attr == "dim" ? f.dim : attr == "link" ? f.link : attr == "heading" ? f.heading
                        : attr == "quote" ? f.quote : attr == "back" ? f.back
                        : attr == "plain" ? !(f.bold || f.italic || f.strike || f.underline || f.code || f.dim ||
                                              f.large || f.link || f.heading || f.quote || f.back)
                        : attr == "large" ? f.large == (view_.precise() || without) : without;
        if (attr == "large" && !view_.precise()) log << "note imprecise layout: heading checked at body size\n";
        if (attr == "mono" && !view_.precise()) log << "note imprecise layout: all reading text is fixed-pitch\n";
        if (have == without) fail((without ? "unwanted " : "missing ") + attr);
      }
    } else if (cmd == "goto") {
      if (!editor_->goto_line(std::stoull(arg))) fail("goto failed");
      after_edit();
    } else if (cmd == "saveas") {
      if (!save_to(to_wide(arg))) fail("save failed: " + to_utf8(last_message_));
    } else if (cmd == "activate") {
      last_message_.clear();
      ::SendMessageW(hwnd_, WM_ACTIVATEAPP, TRUE, 0);
      if (!last_message_.empty()) fail("asked before the window was active");
      pump(40);
    } else if (cmd == "expect-no-message") {
      if (!last_message_.empty()) fail("unexpected message: " + to_utf8(last_message_));
    } else if (cmd == "external-delete") {
      if (!::DeleteFileW(path_.c_str())) fail("could not remove original");
    } else if (cmd == "external-move") {  // FROM|TO, a file or a folder
      const auto bar = arg.find('|');
      if (!::MoveFileW(to_wide(arg.substr(0, bar)).c_str(), to_wide(arg.substr(bar + 1)).c_str())) fail("could not move it");
    } else if (cmd == "external-folder") {
      if (!::CreateDirectoryW(to_wide(arg).c_str(), nullptr)) fail("could not make the folder");
    } else if (cmd == "expect-missing") {
      if (platform::file_version(arg).state != platform::FileState::Missing) fail("file is not missing");
    } else if (cmd == "external-replace" || cmd == "external-binary") {
      const std::string bytes = cmd == "external-binary" ? std::string("a\0b", 3) : arg;
      const auto r = platform::save_file(to_utf8(path_), bytes.size(), [&](uint64_t off, std::span<char> out) {
        std::copy_n(bytes.data() + off, out.size(), out.data());
        return true;
      });
      if (r.error != platform::SaveError::None) fail("could not replace original");
    } else if (cmd == "external-write" || cmd == "truncate-candidate") {  // simulate a second writer on the open file
      const auto& target = cmd == "truncate-candidate" ? pending_path_ : path_;
      HANDLE h = ::CreateFileW(target.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (h == INVALID_HANDLE_VALUE) {
        fail("could not truncate open file");
      } else {
        DWORD written = 0;
        if (!::WriteFile(h, arg.data(), static_cast<DWORD>(arg.size()), &written, nullptr) || written != arg.size())
          fail("could not write external bytes");
        ::CloseHandle(h);
      }
    } else if (cmd == "expect-save-fails") {
      if (save_to(to_wide(arg))) fail("save unexpectedly succeeded");
    } else if (cmd == "expect-markdown") {
      const auto path = to_utf8(path_);
      const auto disk = path.empty() ? std::nullopt : DocumentTasks::Disk(saved_disk_);
      auto snapshot = editor_->snapshot(kFindSnapshotBytes, disk);
      if (opening_ || !snapshot) {
        fail("no stable editor snapshot");
      } else {
        try {
          auto job = std::async(std::launch::async, markdown_summary, std::cref(*snapshot->bytes().source), path);
          const auto got = job.get();
          if (!editor_->is_current(*snapshot, path.empty() ? std::nullopt : DocumentTasks::Disk(platform::file_version(path))))
            fail("stale Markdown result");
          else if (got != arg)
            fail("got " + got);
        } catch (const std::exception&) {
          fail("Markdown worker failed");
        }
      }
    } else if (cmd == "expect-text") {
      const std::string got = editor_->buffer().read(0, editor_->buffer().size());
      if (got != arg) fail("text is '" + got + "'");
    } else if (cmd == "expect-file") {  // "expect-file <path>|<content>"
      const auto bar = arg.find('|');
      std::ifstream f(std::filesystem::path(to_wide(arg.substr(0, bar))), std::ios::binary);
      std::stringstream ss;
      ss << f.rdbuf();
      if (!f || ss.str() != arg.substr(bar + 1)) fail("file holds '" + ss.str() + "'");
    } else if (cmd == "expect-dirty") {
      if (editor_->dirty() != (arg == "1")) fail("dirty is " + std::to_string(editor_->dirty()));
    } else if (cmd == "expect-caret") {
      if (editor_->caret() != std::stoull(arg)) fail("caret is " + std::to_string(editor_->caret()));
    } else if (cmd == "expect-selection") {
      const std::string got = editor_->selected_text();
      if (got != arg) fail("selection is '" + got + "'");
    } else if (cmd == "expect-message") {
      if (to_utf8(last_message_).find(arg) == std::string::npos) fail("last message is '" + to_utf8(last_message_) + "'");
    } else if (cmd == "expect-title") {
      wchar_t t[512];
      ::GetWindowTextW(hwnd_, t, 512);
      if (to_utf8(t) != arg) fail("title is '" + to_utf8(t) + "'");
    } else if (cmd == "shot") {  // test-gui.sh grabs the screen while we keep the window painted
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(200);
      log << "shot " << arg << "\n";
      log.flush();
      pump(2000);
    } else if (cmd == "pause") {
      ::InvalidateRect(hwnd_, nullptr, FALSE);
      pump(static_cast<DWORD>(std::stoul(arg)));
    } else if (cmd == "quit") {
      break;
    } else {
      fail("unknown step");
    }
    if (static_cast<size_t>(failures) == failures_before) log << "ok   " << line << "\n";
    log.flush();
    if (!hold_messages) pump(20);
  }
  log << (failures ? "FAIL" : "PASS") << ": " << steps << " steps, " << failures << " failed\n";
  log.close();
  ::RegDeleteKeyW(HKEY_CURRENT_USER, theme_key_);
  if (!keep_settings) ::RegDeleteTreeW(HKEY_CURRENT_USER, settings_key_);
  ::RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\markdow-self-test");  // fails while settings are kept in it
  exit_code_ = failures ? 1 : 0;
  editor_->mark_saved();  // never prompt at the end of a test
  if (::IsWindow(hwnd_)) ::DestroyWindow(hwnd_);
}

}  // namespace markdow::app
