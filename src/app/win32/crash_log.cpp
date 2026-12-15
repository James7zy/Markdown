#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>

#include "app/crash_stamp.hpp"
#include "app/win32/crash_log.hpp"
#include "app/win32/version.h"
#include "platform/win32/win_path.hpp"

namespace markdow::app {
namespace {
// Keep the path valid even during shutdown. No path resolution in the exception filter.
wchar_t destination[32768]{};
volatile LONG reporting = 0;

LONG WINAPI on_exception(EXCEPTION_POINTERS* error) noexcept {
  if (::InterlockedExchange(&reporting, 1) || !destination[0] || !error || !error->ExceptionRecord)
    return EXCEPTION_EXECUTE_HANDLER;
  SYSTEMTIME now{};
  ::GetSystemTime(&now);
  const auto stamp = crash_stamp(now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
                                 error->ExceptionRecord->ExceptionCode);
  static constexpr char build[] = "version=" MARKDOW_VERSION_STR "\r\ncommit=" MARKDOW_COMMIT_STR "\r\n";
  HANDLE file = ::CreateFileW(destination, GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file != INVALID_HANDLE_VALUE) {
    const auto write = [file](const char* data, DWORD size) {
      DWORD written = 0;
      return ::WriteFile(file, data, size, &written, nullptr) && written == size;
    };
    if (!write(build, sizeof(build) - 1) || !write(stamp.data(), stamp.size() - 1)) {
      FILE_DISPOSITION_INFO remove{TRUE};
      ::SetFileInformationByHandle(file, FileDispositionInfo, &remove, sizeof remove);
    }
    ::CloseHandle(file);
  }
  return EXCEPTION_EXECUTE_HANDLER;
}

// Keep the two application directories in place until process exit, including on a fault.
bool hold_directory(const std::wstring& path) {
  ::CreateDirectoryW(path.c_str(), nullptr);
  HANDLE dir = ::CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                             nullptr);
  if (dir == INVALID_HANDLE_VALUE) return false;
  BY_HANDLE_FILE_INFORMATION info{};
  if (::GetFileInformationByHandle(dir, &info) && (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
      !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return true;
  ::CloseHandle(dir);
  return false;
}
}  // namespace

void install_crash_log(const std::string& local) noexcept {
  try {
    using platform::win32::to_win_path;
    if (!local.empty() && hold_directory(to_win_path(local + "/markdow")) &&
        hold_directory(to_win_path(local + "/markdow/crash"))) {
      GUID id{};
      wchar_t name[39]{};
      if (SUCCEEDED(::CoCreateGuid(&id)) && ::StringFromGUID2(id, name, 39)) {
        const auto path = to_win_path(local + "/markdow/crash/" + platform::win32::from_utf16(name) + ".log");
        if (path.size() < std::size(destination)) path.copy(destination, path.size());
      }
    }
  } catch (...) {
    // A diagnostic setup failure must never prevent startup.
  }
  ::SetUnhandledExceptionFilter(on_exception);
}
}  // namespace markdow::app
