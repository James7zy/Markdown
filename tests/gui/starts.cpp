// Starts of the real program next to its other windows (MKD-79, MKD-91): under Wine and in Windows alike.
//   markdow-starts.exe MARKDOW.EXE FOLDER
// FOLDER is for the sample files, in a new folder that is removed again. Exit code: 0 passed, 1 failed, 2 not run.
#define UNICODE
#include <windows.h>
#include <shlobj.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using Steps = std::vector<std::string>;

namespace {

std::string utf8(const std::wstring& w) {
  std::string s(static_cast<size_t>(::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
  ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
  return s;
}

struct Failure { std::string what; };
[[noreturn]] void fail(const std::string& what) { throw Failure{what}; }

struct Handle {
  HANDLE h = nullptr;
  explicit Handle(HANDLE handle = nullptr) : h(handle) {}
  Handle(Handle&& other) noexcept : h(std::exchange(other.h, nullptr)) {}
  Handle& operator=(Handle&& other) noexcept { std::swap(h, other.h); return *this; }
  ~Handle() { if (h) ::CloseHandle(h); }
};

bool until(int seconds, const std::function<bool()>& done) {
  for (const auto start = ::GetTickCount64(); ::GetTickCount64() - start < static_cast<ULONGLONG>(seconds) * 1000; ::Sleep(50)) {
    if (done()) return true;
  }
  return done();
}

void write(const fs::path& path, const std::string& bytes = "") {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!(f << bytes).flush()) fail("cannot write " + utf8(path.wstring()));
}

std::string read(const fs::path& path) {
  std::ifstream f(path, std::ios::binary);
  std::string s{std::istreambuf_iterator<char>(f), {}};
  std::erase(s, '\r');
  return s;
}

size_t count_lines(const std::string& text, const std::string& start, bool whole = false) {
  size_t n = 0;
  for (size_t at = 0; at < text.size();) {
    const auto end = std::min(text.find('\n', at), text.size());
    const auto line = std::string_view(text).substr(at, end - at);
    n += whole ? line == start : line.starts_with(start);
    at = end + 1;
  }
  return n;
}

// A window that the user has just clicked, as the one of Explorer is when it starts a program. Without such input Windows
// lets every program come to the front, and nobody would notice that ours forgot to pass on the permission.
class Clicked {
 public:
  Clicked() {
    static const ATOM type = [] {
      WNDCLASSW c{};
      c.lpfnWndProc = ::DefWindowProcW;
      c.hInstance = ::GetModuleHandleW(nullptr);
      c.lpszClassName = L"markdow.starts";
      return ::RegisterClassW(&c);
    }();
    window_ = ::CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, MAKEINTATOM(type), L"markdow starts", WS_POPUP | WS_VISIBLE, 0, 0, 60, 60, nullptr, nullptr, nullptr, nullptr);
    ::UpdateWindow(window_);
    POINT was{};
    ::GetCursorPos(&was);
    const bool front = until(10, [&] {
      ::SetCursorPos(30, 30);
      if (::WindowFromPoint({30, 30}) != window_) return wait(nullptr, 200), false;  // never click on another program
      INPUT click[2]{};
      click[0].type = click[1].type = INPUT_MOUSE;
      click[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
      click[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
      ::SendInput(2, click, sizeof(INPUT));
      return wait(nullptr, 200), ::GetForegroundWindow() == window_;
    });
    ::SetCursorPos(was.x, was.y);
    if (!front) {
      ::DestroyWindow(window_);
      fail("our own window does not come to the front by a click");
    }
  }
  ~Clicked() { ::DestroyWindow(window_); }
  // For a process, with our window alive meanwhile; whether it has ended.
  static bool wait(HANDLE process, DWORD ms) {
    const auto end = ::GetTickCount64() + ms;
    for (auto now = ::GetTickCount64(); now < end; now = ::GetTickCount64()) {
      const DWORD n = process ? 1 : 0;
      if (::MsgWaitForMultipleObjects(n, &process, FALSE, static_cast<DWORD>(end - now), QS_ALLINPUT) == WAIT_OBJECT_0 && n) return true;
      for (MSG msg; ::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE);) ::DispatchMessageW(&msg);
    }
    return false;
  }

 private:
  HWND window_;
};

// Everything that is started belongs to one job, with what it starts itself: only that is ever ended.
class Desk {
 public:
  Desk(fs::path exe, fs::path root) : exe_(std::move(exe)), root_(std::move(root)), docs_(root_ / L"文档") {
    new_job();
    fs::create_directories(docs_);
  }
  ~Desk() {
    ::TerminateJobObject(job_.h, 1);
    std::error_code ec;
    until(20, [&] { fs::remove_all(root_, ec); return !fs::exists(root_, ec); });
  }

  const fs::path& root() const { return root_; }
  const fs::path& docs() const { return docs_; }
  std::string dir() const { return utf8(root_.generic_wstring()); }     // in a step: forward slashes
  std::string doc(const std::string& name) const { return utf8(docs_.generic_wstring()) + "/" + name; }
  std::string raw(const std::string& name) const {                      // in a step: backslashes, escaped
    std::string s;
    for (const char c : utf8(docs_.wstring()) + "\\" + name) s += c == '\\' ? "\\\\" : std::string(1, c);
    return s;
  }
  std::string done(const std::string& which = "") const { return "await-file " + dir() + "/done" + which; }
  void signal(const std::wstring& which = L"") const { write(root_ / (L"done" + which)); }
  std::string log(const wchar_t* name = L"a.log") const { return read(root_ / name); }
  bool logs(const std::string& line, bool whole = false, int seconds = 20, size_t times = 1, const wchar_t* name = L"a.log") const {
    return until(seconds, [&] { return count_lines(log(name), line, whole) >= times; });
  }

  Handle start(const std::vector<std::wstring>& args, const fs::path& cwd = {}) {
    std::wstring line = L"\"" + exe_.wstring() + L"\"";
    for (const auto& a : args) line += L" \"" + a + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION p{};
    if (!::CreateProcessW(exe_.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, cwd.empty() ? nullptr : cwd.c_str(), &si, &p)) {
      fail("cannot start the program: " + std::to_string(::GetLastError()));
    }
    Handle process(p.hProcess), thread(p.hThread);
    if (!::AssignProcessToJobObject(job_.h, p.hProcess)) {
      ::TerminateProcess(p.hProcess, 1);
      fail("cannot keep the program in a job: " + std::to_string(::GetLastError()));
    }
    ::ResumeThread(p.hThread);
    return process;
  }
  Handle self_test(const wchar_t* script, const wchar_t* log, const Steps& steps) {
    std::string text;
    for (const auto& s : steps) text += s + "\n";
    write(root_ / script, text);
    write(root_ / log);
    return start({L"--self-test", (root_ / script).wstring(), (root_ / log).wstring()});
  }
  // The window that is there before; ready at its step "pause 1".
  void first(const Steps& steps) {
    fresh();
    first_ = self_test(L"a.txt", L"a.log", steps);
    if (!logs("ok   pause 1", true)) fail("the first window did not get ready");
  }
  void first_passes(const std::string& name) {
    signal();
    if (::WaitForSingleObject(first_.h, 90000) != WAIT_OBJECT_0) fail(name + ": no end");
    DWORD rc = 0;
    ::GetExitCodeProcess(first_.h, &rc);
    if (count_lines(log(), "PASS: ") != 1) fail(name + ": the first window ended with " + std::to_string(rc));
    std::printf("ok   %s\n", name.c_str());
  }
  // A second start that ends by itself, with success, from a program that the user has just clicked.
  void returns(const std::wstring& file, const fs::path& cwd = {}) {
    const Clicked explorer;
    const auto p = start({file}, cwd);
    DWORD rc = 1;
    if (!explorer.wait(p.h, 15000)) fail("a second start with " + utf8(file) + " did not end");
    ::GetExitCodeProcess(p.h, &rc);
    if (rc) fail("a second start with " + utf8(file) + " ended with " + std::to_string(rc));
  }
  void stays(const std::vector<std::wstring>& files, const fs::path& cwd = {}) { last_ = start(files, cwd); }
  void end_last() { ::TerminateProcess(last_.h, 1); ::WaitForSingleObject(last_.h, 10000); }
  void close_others() {
    ::TerminateJobObject(job_.h, 1);
    const bool gone = until(20, [&] {
      JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
      return ::QueryInformationJobObject(job_.h, JobObjectBasicAccountingInformation, &info, sizeof info, nullptr) && info.ActiveProcesses == 0;
    });
    if (!gone || !until(10, [] { return !::FindWindowW(L"markdow.main", nullptr); })) fail("a window is left");
    new_job();
  }

  std::function<void()> fresh = [] {};  // the sample files
  fs::path exe_;

 private:
  void new_job() {
    job_ = Handle(::CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    if (!job_.h || !::SetInformationJobObject(job_.h, JobObjectExtendedLimitInformation, &limits, sizeof limits)) fail("no job object");
  }
  fs::path root_, docs_;
  Handle job_, first_, last_;
};

void forget_signals(const Desk& k) {
  for (const auto* n : {L"done", L"done1", L"done2"}) fs::remove(k.root() / n);
}
void replace(const Desk& k, const wchar_t* name, const std::string& bytes) {  // as another program does it: a new file
  write(k.docs() / L"new", bytes);
  fs::rename(k.docs() / L"new", k.docs() / name);
}
std::string numbers(int last) { std::string s; for (int i = 1; i <= last; ++i) s += std::to_string(i) + "\n"; return s; }
template <class... A> Steps list(A&&... a) {
  Steps s;
  const auto add = [&](const auto& x) {
    if constexpr (std::is_same_v<std::decay_t<decltype(x)>, Steps>) s.insert(s.end(), x.begin(), x.end()); else s.emplace_back(x);
  };
  (add(a), ...);
  return s;
}

// MKD-79a: a file that is open somewhere is not opened again. The second process is started as Explorer does it.
void open_once(Desk& k) {
  const auto docs = k.docs();
  const auto path = [&](const wchar_t* name) { return (docs / name).wstring(); };
  k.fresh = [&] {
    write(docs / L"big.md", std::string(3000000, 'a'));
    write(docs / L"甲 a.md", "甲");
    write(docs / L"b.md", "乙");
    fs::remove(docs / L"hard.md");
    fs::create_hard_link(docs / L"甲 a.md", docs / L"hard.md");
    forget_signals(k);
  };
  const auto a = k.doc("甲 a.md");

  k.first({"open " + a, "type x", "key shift+left", "show-window min", "pause 1", k.done("1"), "expect-foreground",
           "expect-windows 1", "expect-text x甲", "expect-caret 0", "expect-selection x", "expect-dirty 1", "cmd save", "pause 1", k.done(), "expect-windows 1", "expect-text x甲"});
  k.returns(path(L"甲 A.MD"));
  k.signal(L"1");
  if (!k.logs("ok   pause 1", true, 10, 2)) fail("not saved");
  k.returns(docs.wstring() + L"\\..\\文档\\甲 a.md");  // saved: a new file on disk
  k.returns(L"甲 a.md", docs);
  replace(k, L"甲 a.md", "丙");  // from outside
  k.returns((docs / L"甲 a.md").generic_wstring());
  fs::create_hard_link(docs / L"甲 a.md", docs / L"another.md");
  k.returns(path(L"another.md"));
  k.first_passes("the window that has the file comes to the front, whatever the path looks like");

  k.first({"open " + a, "pause 1", k.done(), "expect-windows 1", "expect-text 甲"});
  k.returns(path(L"hard.md"));
  fs::remove(docs / L"hard.md");
  fs::rename(docs / L"甲 a.md", docs / L"改名.md");
  k.returns(path(L"改名.md"));
  k.first_passes("a hard link and a renamed file are the same file");

  k.first({"new", "pause 1", "await-text 乙", "expect-title b.md - markdow", "expect-windows 1", k.done()});
  k.returns(path(L"b.md"));
  k.first_passes("a blank window takes the file");

  k.first({"open " + a, "pause 1", "expect-windows 2", "pause 1000", k.done("1"), "expect-foreground", "expect-windows 2", k.done()});
  k.stays({});
  if (!k.logs("ok   pause 1000", true)) fail("the blank window did not come");
  k.returns(path(L"甲 a.md"));
  k.signal(L"1");
  k.first_passes("the window that has the file is asked before a blank one");
  k.close_others();

  k.first({"new", "type x", "cmd undo", "expect-text ", "pause 1", "expect-windows 2", "expect-text ", "cmd redo", "expect-text x", k.done()});
  k.stays({path(L"b.md")});
  k.first_passes("a window with something to redo is not blank");
  k.close_others();

  // Windows without text that are busy, and one that promised to open a file and is typed into before it does.
  const auto b = k.raw("b.md");
  k.first({"new", "enable 0", "request take 0 " + b, "enable 1", "open-find", "request take 0 " + b, "close-find",
           "begin-open " + k.doc("big.md"), "request take 0 " + b, "request have 1 " + k.raw("BIG.md"), "await-open 1", "request have 1 " + k.raw("big.md"),
           "new", "request type 1 " + b, "pause 1", "expect-windows 2", "expect-text x", k.done()});
  k.first_passes("busy windows are not blank, and a promised file is opened elsewhere");
  k.close_others();

  // A window that asks its user something must not keep the second start waiting: that one would open the file, too.
  // The window that asks is one as users have it; the self-test never shows a message box.
  for (const bool replaced : {true, false}) {
    k.first({"new", "type x", "pause 1", k.done("1"), "expect-windows 2", "show-window min", "show-window normal", "pause 500", "expect-foreground", k.done("2"), "expect-windows 2", "expect-text x", k.done()});
    k.stays({path(L"甲 a.md")});
    k.signal(L"1");
    if (!k.logs("ok   expect-foreground", false, 30)) fail("the first window is not in front again");
    if (replaced) replace(k, L"甲 a.md", "丙"); else fs::remove(docs / L"甲 a.md");
    k.returns(path(L"甲 a.md"));
    k.signal(L"2");
    k.first_passes(std::string("a window that asks about its ") + (replaced ? "replaced" : "deleted") + " file still answers");
    k.close_others();
  }

  // Both ask at the same moment; without the lock both open a window, or both get the blank one.
  for (int round = 1; round <= 3; ++round) {
    k.first({"open " + k.doc("b.md"), "pause 1", "hold-lock 3000", "expect-windows 2", "pause 3000", "expect-windows 2", k.done()});
    k.stays({path(L"甲 a.md")});
    k.stays({path(L"甲 a.md")});
    k.first_passes("one file started twice at once, round " + std::to_string(round));
    k.close_others();
  }
  k.first({"new", "pause 1", "hold-lock 3000", "expect-windows 2", "pause 3000", "expect-windows 2", k.done()});
  k.stays({path(L"甲 a.md")});
  k.stays({path(L"b.md")});
  k.first_passes("two files started at once with one blank window");
  k.close_others();

  k.first({"open " + a, "type x", "pause 1", "hang 7000", "expect-windows 2", "expect-text x甲", "expect-dirty 1", "cmd save", "expect-dirty 0", "expect-file " + a + "|x甲", k.done()});
  k.stays({path(L"甲 a.md")});
  k.first_passes("a window that does not answer does not keep the file closed, and can save it although both have it");
  k.close_others();

  const auto other = k.raw("甲 a.md");
  k.first({"new", "request take 0 relative.md", "bad-request late " + b, "bad-request relative " + b, "bad-request embedded " + b,
           "bad-request unterminated " + b, "bad-request odd " + b, "bad-request short " + b, "bad-request none " + b, "bad-request magic " + b, "bad-request quote " + k.raw("b\".md"),
           "request have 0 " + b, "request take 1 " + b, "request take 0 " + other, "request only 1 " + b, "request only 0 " + other,
           "request have 1 " + b, "await-text 乙", "request have 1 " + b, "request take 0 " + other,
           "request have 0 " + other, "bad-request kind " + b, "pause 1", k.done()});
  k.first_passes("malformed requests are ignored");
  k.close_others();
}

// The draft of an earlier crash, where the program looks for the user's own.
fs::path drafts() {
  PWSTR path = nullptr;
  if (FAILED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) fail("no local data folder");
  const fs::path p = fs::path(path) / L"markdow" / L"recovery";
  ::CoTaskMemFree(path);
  return p;
}

// MKD-79b: new, open, drop and links leave the document of this window alone. The other windows are real processes.
void new_windows(Desk& k) {
  const auto docs = k.docs();
  const auto path = [&](const wchar_t* name) { return (docs / name).wstring(); };
  k.fresh = [&] {
    write(docs / L"a.md", "甲");
    write(docs / L"b.md", "乙");
    write(docs / L"links.md", "[乙](b.md) [丙](c%20c.md#丙) [己](links.md#尾) [辛](hard.md)\n\n# 尾");
    write(docs / L"c c.md", "# 头\n\n# 丙\n");
    write(docs / L"one.md", "[乙](b.md)");
    write(docs / L"long.md", numbers(400));
    write(docs / L"big.md", std::string(3000000, 'a'));
    forget_signals(k);
  };
  const auto a = k.doc("a.md"), b = k.doc("b.md");

  k.first({"open " + a, "type x", "no-message", "pause 1", "cmd new", "expect-windows 2", "await-title 未命名 - markdow", "expect-no-message",
           "open-dialog " + b, "await-title b.md - markdow", "expect-windows 2", "expect-no-message",
           "open-dialog " + a, "open-dialog " + k.doc("B.md"), "pause 1500", "expect-windows 2", "expect-no-message",
           "drop - " + k.dir() + "/图.png|" + k.doc("c c.md"), "await-title c c.md - markdow", "expect-windows 3",
           "expect-text x甲", "expect-caret 1", "expect-dirty 1", "expect-title *a.md - markdow", "expect-no-message", "cmd undo", "expect-text 甲", k.done()});
  k.first_passes("a window with a document keeps it: new, open and drop go elsewhere");
  k.close_others();

  // The place on screen stays too, and a changed file is not passed over when it is opened again in the front window.
  const auto l = k.doc("long.md");
  k.first({"open " + l, "scroll-to 300", "expect-top-line 300", "cmd new", "expect-top-line 300", "expect-windows 2", "show-window min", "show-window normal", "pause 1", k.done("1"),
           "no-message", "open-dialog " + l, "pause 1500", "expect-message 已经变化", "expect-windows 2", k.done()});
  replace(k, L"long.md", "新");
  k.signal(L"1");
  k.first_passes("the view stays, and opening the same file again tells about a change");
  k.close_others();

  // A start by the user asks about a draft, a window opened from another one must not, because its user is already typing.
  const auto folder = drafts();
  fs::create_directories(folder);
  struct Draft {
    fs::path file;
    ~Draft() { std::error_code ec; fs::remove(file, ec); fs::remove(file.replace_extension(L".lock"), ec); }
  };
  {
    const Draft draft{folder / L"0123456789abcdef0123456789abcdef.mkdr"};
    write(draft.file, "no draft");
    k.first({"type x", "cmd new", "expect-windows 2", "open-dialog " + b, "open-dialog " + a, "expect-windows 3", "expect-dialogs 0", "pause 1",
             "expect-windows 4", "expect-dialogs 1", k.done()});
    k.stays({});
    k.first_passes("only a start by the user asks about a draft");
    k.close_others();
    if (!fs::exists(draft.file)) fail("the draft is gone");
  }

  // While a file is being read nothing else is opened; a failed file is not ours; other blank windows are not used.
  k.first({"new", "begin-open " + k.doc("big.md"), "drop - " + b, "await-open 1", "pause 500", "expect-windows 1", "new",
           "open-dialog " + k.doc("none.md"), "expect-message 无法打开", "request have 0 " + k.raw("none.md"), "pause 1", "expect-windows 2",
           "open-dialog " + a, "expect-text 甲", "expect-windows 2", "await-title 未命名 - markdow", k.done()});
  k.stays({});
  k.first_passes("a busy window, a missing file, and two blank windows");
  k.close_others();

  k.first({"type x", "pause 1", "await-title b.md - markdow", "answer no", "new", "expect-windows 2", "cmd new", "pause 1500", "expect-windows 2", "show-window min", "show-window normal",
           "open-dialog " + b, "pause 500", "expect-windows 2", "expect-text ", "expect-title 未命名 - markdow",
           "open-dialog " + a, "expect-text 甲", "expect-title a.md - markdow", "expect-windows 2", k.done()});
  k.stays({path(L"b.md")});
  k.first_passes("a blank window opens a file itself, but not one that another window has");
  k.close_others();

  const std::string links = "expect-title *links.md - 阅读模式 - markdow";
  k.first({"open " + k.doc("links.md"), "type x", "reading", "no-message", "pause 1", "await-title b.md - markdow", "ctrl-click 乙", "pause 500",
           "expect-no-message", links, "expect-mode reading", "expect-windows 2", "request have 0 " + k.raw("b.md"), "ctrl-click 己", "expect-no-message", links,
           "answer cancel", "ask-meanwhile " + k.raw("c c.md"), "ctrl-click 丙", "expect-asked no", "expect-message 是否保存", links, "request have 0 " + k.raw("c c.md"),
           "answer no", "ctrl-click 丙", "await-reading", "expect-title c c.md - 阅读模式 - markdow", "expect-mode reading", "expect-windows 2", k.done()});
  k.stays({path(L"b.md")});
  k.first_passes("a link to a file that another window has leads there, others open here");
  k.close_others();

  // A hard link is refused, also when another window has its file: nobody is asked before that check.
  k.first({"open " + k.doc("links.md"), "reading", "pause 1", "await-title a.md - markdow", "show-window min", "show-window normal", "ctrl-click 辛",
           "expect-message 无法打开链接", "pause 300", "expect-foreground", k.done()});
  fs::create_hard_link(docs / L"a.md", docs / L"hard.md");
  k.stays({path(L"a.md")});
  k.first_passes("a refused link leads nowhere");
  k.close_others();
  fs::remove(docs / L"hard.md");

  // Enter follows the link and nothing more: its character must not reach the document that comes (0.1.7 put a line there).
  for (const std::string held : {"", " held", " twice"}) {
    k.first({"open " + k.doc("one.md"), "reading", "enter" + held, "pause 500", "await-reading", "expect-title b.md - 阅读模式 - markdow", "expect-dirty 0", "expect-text 乙",
             "reading", "enter", "expect-dirty 1", "pause 1", k.done()});
    k.first_passes("Enter on a link changes no document" + held);
  }

  // The first window waits for the lock while its holder asks it: it must answer, and open the file once it has the lock.
  for (const auto& ask : {"1 " + k.raw("b.md"), "0 " + k.raw("c c.md")}) {  // its own file, and one that it must not take as well
    k.first({"new", "pause 1", k.done("1"), "open-dialog " + b, "expect-text 乙", "expect-windows 2", k.done()});
    const auto ahead = k.self_test(L"b.txt", L"b.log", {"open " + a, "lock-and-ask " + ask, k.done("2")});
    if (!k.logs("locked", false, 15, 1, L"b.log")) fail("the one ahead did not get the lock");
    k.signal(L"1");
    k.first_passes("a window that waits for its turn still answers: " + ask.substr(0, 1));
    k.signal(L"2");
    ::WaitForSingleObject(ahead.h, 60000);
    if (count_lines(k.log(L"b.log"), "PASS: ") != 1) fail("the one ahead did not get its answer in time: " + k.log(L"b.log"));
    k.close_others();
  }
}

// MKD-79c: several documents at once get a window each, and Save As spares a file that another window has.
void many_files(Desk& k) {
  const auto docs = k.docs();
  const auto path = [&](const wchar_t* name) { return (docs / name).wstring(); };
  k.fresh = [&] {
    write(docs / L"a.md", "甲");
    write(docs / L"b.md", "乙");
    write(docs / L"c c.md", "丙");
    write(docs / L"图.png", "x");
    for (int i = 1; i <= 21; ++i) write(docs / (L"n" + std::to_wstring(i) + L".md"), std::to_string(i));
    fs::remove(docs / L"hard.md");
    forget_signals(k);
  };
  const auto a = k.doc("a.md"), b = k.doc("b.md"), c = k.doc("c c.md");
  const auto title = [](const std::string& name) { return "await-title " + name + ".md - markdow"; };
  const auto numbered = [&](int last) { std::string s; for (int i = 1; i <= last; ++i) s += (i > 1 ? "|" : "") + k.doc("n" + std::to_string(i) + ".md"); return s; };

  k.first({"new", "pause 1", "drop - " + a + "|" + k.doc("none.md") + "|" + k.doc("图.png") + "|" + b, "expect-text 甲", "expect-title a.md - markdow", "expect-dirty 0",
           title("b"), "expect-windows 3", "expect-dialogs 1", "expect-windows 3", k.done()});
  k.first_passes("three documents and a picture on a blank window, one document missing");
  k.close_others();

  k.first({"type x", "pause 1", title("b"), "no-message", "drop - " + a + "|" + b + "|" + c, title("a"), title("c c"),
           "expect-windows 4", "pause 1000", "expect-windows 4", "expect-text x", "expect-dirty 1", "expect-no-message", k.done()});
  k.stays({path(L"b.md")});
  k.first_passes("three documents on a window with text, one of them open already");
  k.close_others();

  k.first({"type x", "pause 1", title("b"), "answer no", "new", "drop - " + b + "|" + a, "await-text 甲", "expect-windows 2", k.done()});
  k.stays({path(L"b.md")});
  k.first_passes("the first one open elsewhere: the blank window is still used for the next");
  k.close_others();

  // What the user has to answer for one file keeps no other file waiting.
  k.first({"new", "slow-box 4000", "pause 1", "drop - " + k.doc("none.md") + "|" + a + "|" + b, "expect-message 无法打开文件", "expect-meanwhile 3", title("a"), title("b"), k.done()});
  k.first_passes("a message about the first one does not hold up the others");
  k.close_others();

  // The program is gone, as after an uninstall: one message names every file that did not open, the first one opens here.
  const auto exe = k.exe_;
  fs::create_directory(k.root() / L"app");
  k.exe_ = k.root() / L"app" / L"markdow.exe";
  fs::copy_file(exe, k.exe_);
  k.first({"new", "pause 1", k.done("1"), "slow-box 500", "drop - " + a + "|" + b + "|" + c, "expect-text 甲", "expect-message b.md", "expect-message c c.md",
           "no-message", "drop - " + b + "|" + c, "expect-message b.md", "expect-message c c.md", "expect-text 甲", "expect-windows 1", k.done()});
  fs::rename(k.exe_, k.root() / L"app" / L"gone.exe");
  k.signal(L"1");
  k.first_passes("files that no window could be started for are named");
  k.exe_ = exe;
  k.close_others();

  Steps all;
  for (int i = 2; i <= 20; ++i) all.push_back(title("n" + std::to_string(i)));
  k.first(list("new", "pause 1", "drop - " + numbered(21), "expect-message 最多打开 20", "expect-text ", "pause 1000", "expect-windows 1", "no-message",
               "drop - " + numbered(20), "expect-text 1", all, "expect-windows 20", "expect-no-message", k.done()));
  k.first_passes("twenty at once, but not twenty-one");
  k.close_others();

  k.first({"type x", "pause 1", title("a"), title("b"), title("c c"), "expect-windows 4", k.done()});
  k.stays({L"a.md", L"b.md", L"c c.md"}, docs);
  k.first_passes("several files on the command line");
  k.close_others();
  k.first({"type x", "pause 1", k.done("1"), "expect-dialogs 1", "expect-windows 1", k.done()});
  std::vector<std::wstring> names;
  for (int i = 1; i <= 21; ++i) names.push_back(L"n" + std::to_wstring(i) + L".md");
  k.stays(names, docs);
  ::Sleep(3000);
  k.signal(L"1");
  k.first_passes("too many files on the command line");
  k.close_others();

  k.first({"type x", "pause 1", title("b"), "show-window min", "show-window normal", "answer yes",
           "expect-save-fails " + b, "expect-message 正在另一个 markdow 窗口中打开", "expect-save-fails " + k.doc("B.MD"), "expect-message 正在另一个",
           "expect-save-fails " + k.doc("hard.md"), "expect-message 正在另一个", "pause 300", "expect-foreground",
           "expect-title *未命名 - markdow", "expect-dirty 1", "expect-file " + b + "|乙",
           "saveas " + a, "expect-file " + a + "|x", "type y", "saveas " + k.doc("A.md"), "expect-file " + a + "|xy",
           k.done("1"), "expect-windows 1", "answer no", "expect-save-fails " + b, "expect-message 是否替换", "answer yes", "saveas " + b,
           "expect-file " + b + "|xy", k.done()});
  fs::create_hard_link(docs / L"b.md", docs / L"hard.md");
  k.stays({path(L"b.md")});
  if (!k.logs("ok   expect-file " + a + "|xy", false, 30)) fail("not saved over its own file");
  k.end_last();
  k.signal(L"1");
  k.first_passes("Save As spares a file that another window has, until that is closed");
  k.close_others();
}

// Ordinary windows use the user's own settings and drafts: what was not there before is removed.
struct AsBefore {
  fs::path data = drafts().parent_path();
  bool had_data = fs::exists(data), had_key = key();
  static bool key() {
    HKEY k;
    const auto rc = ::RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\markdow", 0, KEY_READ, &k);
    if (rc) return rc != ERROR_FILE_NOT_FOUND;
    ::RegCloseKey(k);
    return true;
  }
  ~AsBefore() {
    std::error_code ec;
    if (!had_data) fs::remove_all(data, ec);
    if (!had_key) ::RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\markdow");
  }
};

}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc != 3) return std::fputs("usage: markdow-starts MARKDOW.EXE FOLDER\n", stderr), 1;
  std::setvbuf(stdout, nullptr, _IONBF, 0);  // in Windows the last line was lost at the exit of a process with a window
  try {
    // They would take files from us, or be asked about.
    if (::FindWindowW(L"markdow.main", nullptr)) return std::puts("NOT RUN: a markdow window is open"), 2;
    std::error_code ec;
    for (const auto& f : fs::directory_iterator(drafts(), ec)) {
      if (f.path().extension() != L".lock") return std::puts("NOT RUN: there are drafts of the user"), 2;
    }
    if (ec && ec != std::errc::no_such_file_or_directory) return std::puts("NOT RUN: the folder for drafts cannot be read"), 2;
    const AsBefore before;
    const auto start = ::GetTickCount64();
    const struct { const char* name; void (*run)(Desk&); } groups[] = {{"open once", open_once}, {"new windows", new_windows}, {"many files", many_files}};
    for (const auto& group : groups) {
      Desk desk(fs::absolute(argv[1]), fs::absolute(argv[2]) / (L"markdow-starts-" + std::to_wstring(::GetCurrentProcessId())));
      std::string what;
      try {
        group.run(desk);
        continue;
      } catch (const Failure& f) {
        what = f.what;
      } catch (const std::exception& e) {
        what = e.what();
      }
      std::printf("FAIL: %s: %s\n", group.name, what.c_str());
      const auto log = desk.log();
      for (size_t at = 0; at < log.size();) {
        const auto end = std::min(log.find('\n', at), log.size());
        if (!log.substr(at, end - at).starts_with("ok ")) std::printf("  %s\n", log.substr(at, end - at).c_str());
        at = end + 1;
      }
      return 1;
    }
    std::printf("PASS: starts next to other windows, in %llu s\n", (::GetTickCount64() - start) / 1000);
    return 0;
  } catch (const Failure& f) {
    std::printf("FAIL: %s\n", f.what.c_str());
  } catch (const std::exception& e) {
    std::printf("FAIL: %s\n", e.what());
  }
  return 1;
}
