#include "app/win32/instances.hpp"

#include <algorithm>
#include <cstring>
#include <initializer_list>

#include "platform/win32/win_path.hpp"

namespace markdow::app {
namespace {

constexpr DWORD kAnswerMs = 2000, kLockMs = 5000;
constexpr size_t kMaxPath = 32767;

struct Header {
  uint32_t ask, known;
  uint64_t volume, file, deadline;
};

bool absolute(const std::wstring& path) {
  const bool drive = path.size() > 2 && ((path[0] | 32) >= L'a' && (path[0] | 32) <= L'z') && path[1] == L':' && path[2] == L'\\';
  return drive || path.starts_with(L"\\\\");
}

}  // namespace

std::vector<char> pack_request(const FileRequest& request) {
  const Header head{static_cast<uint32_t>(request.ask), request.disk.state == platform::FileState::Present && request.disk.file != 0, request.disk.volume,
                    request.disk.file, request.deadline};
  const size_t text = (request.path.size() + 1) * sizeof(wchar_t);
  std::vector<char> bytes(sizeof head + text);
  // A number of 0: that file system has none, and only the path counts.
  std::memcpy(bytes.data(), &head, sizeof head);
  std::memcpy(bytes.data() + sizeof head, request.path.c_str(), text);
  return bytes;
}

std::optional<FileRequest> parse_request(const COPYDATASTRUCT& data) {
  Header head;
  if (data.dwData != kFileRequest || !data.lpData || data.cbData < sizeof head + 2 * sizeof(wchar_t) ||
      data.cbData > sizeof head + (kMaxPath + 1) * sizeof(wchar_t) || (data.cbData - sizeof head) % sizeof(wchar_t))
    return {};
  std::memcpy(&head, data.lpData, sizeof head);
  std::wstring path((data.cbData - sizeof head) / sizeof(wchar_t), L'\0');
  std::memcpy(path.data(), static_cast<const char*>(data.lpData) + sizeof head, path.size() * sizeof(wchar_t));
  if (path.back() != L'\0') return {};
  path.pop_back();
  if (path.find_first_of(std::wstring_view(L"\0\"", 2)) != std::wstring::npos || !absolute(path) || head.ask > static_cast<uint32_t>(Ask::Have) || head.known > 1 ||
      ::GetTickCount64() > head.deadline)
    return {};
  FileRequest request{static_cast<Ask>(head.ask), {}, head.deadline, std::move(path)};
  if (head.known) {
    request.disk.state = platform::FileState::Present;
    request.disk.volume = head.volume;
    request.disk.file = head.file;
  }
  return request;
}

OpenLock::OpenLock() : mutex_(::CreateMutexW(nullptr, FALSE, L"markdow.app.opening")) {
  if (!mutex_) return;
  const auto end = ::GetTickCount64() + kLockMs;
  for (auto now = ::GetTickCount64(); now < end; now = ::GetTickCount64()) {
    const DWORD got = ::MsgWaitForMultipleObjects(1, &mutex_, FALSE, static_cast<DWORD>(end - now), QS_SENDMESSAGE);
    held_ = got == WAIT_OBJECT_0 || got == WAIT_ABANDONED_0;
    if (got != WAIT_OBJECT_0 + 1) return;
    MSG msg;  // the holder may be asking us right now: answer, and leave everything else in the queue
    ::PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE | PM_QS_SENDMESSAGE);
  }
}

OpenLock::~OpenLock() {
  if (held_) ::ReleaseMutex(mutex_);
  if (mutex_) ::CloseHandle(mutex_);
}

// True as soon as one of the other windows says yes to one of the questions, asked one after the other.
static bool ask_others(const std::wstring& path, std::initializer_list<Ask> questions) {
  std::vector<HWND> windows;
  for (HWND w = nullptr; (w = ::FindWindowExW(nullptr, w, kWindowClass, nullptr)) != nullptr;) {
    DWORD process = 0;
    ::GetWindowThreadProcessId(w, &process);
    if (process != ::GetCurrentProcessId() && std::ranges::find(windows, w) == windows.end()) windows.push_back(w);
  }
  if (windows.empty() || path.size() > kMaxPath) return false;
  FileRequest request{Ask::Show, platform::file_version(platform::win32::from_utf16(path)), 0, path};
  for (const Ask ask : questions) {
    request.ask = ask;
    for (HWND& w : windows) {
      if (!w) continue;
      DWORD process = 0;
      ::GetWindowThreadProcessId(w, &process);
      ::AllowSetForegroundWindow(process);
      request.deadline = ::GetTickCount64() + kAnswerMs;
      auto bytes = pack_request(request);
      COPYDATASTRUCT data{kFileRequest, static_cast<DWORD>(bytes.size()), bytes.data()};
      DWORD_PTR answer = 0;
      if (!::SendMessageTimeoutW(w, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&data), SMTO_ABORTIFHUNG, kAnswerMs, &answer))
        w = nullptr;  // hung, gone or not ours to ask: no second wait
      else if (answer == kFileRequest)
        return true;
    }
  }
  return false;
}

bool hand_over(const std::wstring& path, bool blank) {
  // Everyone who may have it first, and only then a blank window.
  return blank ? ask_others(path, {Ask::Show, Ask::Take}) : ask_others(path, {Ask::Show});
}

bool open_elsewhere(const std::wstring& path) { return ask_others(path, {Ask::Have}); }

bool start_with(const std::wstring& path) {
  std::wstring exe(32768, L'\0');
  const DWORD n = ::GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
  if (n == 0 || n >= exe.size()) return false;
  exe.resize(n);
  // No path holds a quote (parse_request), and a "\" at the end must not escape ours.
  std::wstring line = L"\"" + exe + L"\" " + kFromWindow;
  if (!path.empty()) line += L" \"" + path + (path.ends_with(L'\\') ? L"\\\"" : L"\"");
  STARTUPINFOW start{};
  start.cb = sizeof start;
  PROCESS_INFORMATION process{};
  if (!::CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &start, &process)) return false;
  ::AllowSetForegroundWindow(process.dwProcessId);
  ::CloseHandle(process.hThread);
  ::CloseHandle(process.hProcess);
  return true;
}

std::wstring start_with_each(const std::vector<std::wstring>& files, size_t from) {
  std::wstring failed;
  for (size_t i = from; i < files.size(); ++i)
    if (!start_with(files[i])) failed += L"\n" + files[i];
  return failed.empty() ? failed : L"无法打开新窗口，以下文件没有打开，请稍后重试。" + failed;
}

}  // namespace markdow::app
