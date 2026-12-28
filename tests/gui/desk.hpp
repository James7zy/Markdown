// What the checks with several processes share: sample files, starting the program, reading its log (MKD-91).
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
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


inline std::string utf8(const std::wstring& w) {
  std::string s(static_cast<size_t>(::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
  ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), static_cast<int>(s.size()), nullptr, nullptr);
  return s;
}

struct Failure { std::string what; };
[[noreturn]] inline void fail(const std::string& what) { throw Failure{what}; }

struct Handle {
  HANDLE h = nullptr;
  explicit Handle(HANDLE handle = nullptr) : h(handle) {}
  Handle(Handle&& other) noexcept : h(std::exchange(other.h, nullptr)) {}
  Handle& operator=(Handle&& other) noexcept { std::swap(h, other.h); return *this; }
  ~Handle() { if (h) ::CloseHandle(h); }
};

inline bool until(int seconds, const std::function<bool()>& done) {
  for (const auto start = ::GetTickCount64(); ::GetTickCount64() - start < static_cast<ULONGLONG>(seconds) * 1000; ::Sleep(50)) {
    if (done()) return true;
  }
  return done();
}

inline void write(const fs::path& path, const std::string& bytes = "") {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  if (!(f << bytes).flush()) fail("cannot write " + utf8(path.wstring()));
}

inline std::string read(const fs::path& path) {
  std::ifstream f(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}

inline size_t count_lines(const std::string& text, const std::string& start, bool whole = false) {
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
  // No process gets more memory than that, if it is given; mapped files do not count.
  Desk(fs::path exe, fs::path root, size_t most_memory = 0) : exe_(std::move(exe)), root_(std::move(root)), docs_(root_ / L"文档"), most_memory_(most_memory) {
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
  std::string log(const wchar_t* name = L"a.log") const {
    auto s = read(root_ / name);
    std::erase(s, '\r');
    return s;
  }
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
  // A process of its own from beginning to end.
  void run(const std::string& name, const Steps& steps, DWORD expected = 0) {
    const auto p = self_test(L"a.txt", L"a.log", steps);
    DWORD rc = 1;
    if (::WaitForSingleObject(p.h, 90000) != WAIT_OBJECT_0) fail(name + ": no end");
    ::GetExitCodeProcess(p.h, &rc);
    if (rc != expected) fail(name + ": ended with " + std::to_string(rc));
    if (!expected && count_lines(log(), "PASS: ") != 1) fail(name);
    std::printf("ok   %s\n", name.c_str());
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
  int processes() const {  // of the job, still there
    JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
    return ::QueryInformationJobObject(job_.h, JobObjectBasicAccountingInformation, &info, sizeof info, nullptr) ? static_cast<int>(info.ActiveProcesses) : -1;
  }
  size_t peak_memory() const {  // of the process that had most
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
    return ::QueryInformationJobObject(job_.h, JobObjectExtendedLimitInformation, &info, sizeof info, nullptr) ? info.PeakProcessMemoryUsed : 0;
  }
  void end_last() { ::TerminateProcess(last_.h, 1); ::WaitForSingleObject(last_.h, 10000); }
  void close_others() {
    ::TerminateJobObject(job_.h, 1);
    const bool gone = until(20, [&] { return processes() == 0; });
    if (!gone || !until(10, [] { return !::FindWindowW(L"markdow.main", nullptr); })) fail("a window is left");
    new_job();
  }

  std::function<void()> fresh = [] {};  // the sample files
  fs::path exe_;

 private:
  void new_job() {
    job_ = Handle(::CreateJobObjectW(nullptr, nullptr));
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | (most_memory_ ? JOB_OBJECT_LIMIT_PROCESS_MEMORY : 0);
    limits.ProcessMemoryLimit = most_memory_;
    if (!job_.h || !::SetInformationJobObject(job_.h, JobObjectExtendedLimitInformation, &limits, sizeof limits)) fail("no job object");
  }
  fs::path root_, docs_;
  size_t most_memory_;
  Handle job_, first_, last_;
};

// The draft of an earlier crash, where the program looks for the user's own.
inline fs::path drafts() {
  PWSTR path = nullptr;
  if (FAILED(::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path))) fail("no local data folder");
  const fs::path p = fs::path(path) / L"markdow" / L"recovery";
  ::CoTaskMemFree(path);
  return p;
}

// The groups that are not in starts.cpp.
void places(Desk& k);
void statistics(Desk& k);
void recovery(Desk& k);
void crash_records(Desk& k);
void saving(Desk& k);
void killed_saves(Desk& k);
void file_formats(Desk& k);
