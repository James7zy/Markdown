// L1 Windows backend (ADR-0002, spec MKD-47). Paths cross this interface as UTF-8 and become UTF-16 here.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "platform/platform.hpp"
#include "platform/win32/win_path.hpp"

namespace markdow::platform {

namespace {

std::wstring widen(const std::string& s) {
  if (s.empty()) return {};
  const int n = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring w(static_cast<size_t>(n), L'\0');
  ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), w.data(), n);
  return w;
}

std::string narrow(const std::wstring& w) {
  if (w.empty()) return {};
  const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string s(static_cast<size_t>(n), '\0');
  ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
  return s;
}

// Holds the handle for the session (ADR-0003 §1). Sharing READ|WRITE|DELETE lets other programs and our
// own save path (MD-021) open or replace the file while we read it.
class Win32FileSource final : public ByteSource {
 public:
  Win32FileSource(HANDLE h, uint64_t size) : h_(h), size_(size) {}
  ~Win32FileSource() override { ::CloseHandle(h_); }
  Win32FileSource(const Win32FileSource&) = delete;
  Win32FileSource& operator=(const Win32FileSource&) = delete;

  uint64_t size() const override { return size_; }
  bool read_at(uint64_t offset, std::span<char> out) const override {
    if (offset > size_ || out.size() > size_ - offset) return false;
    size_t done = 0;
    while (done < out.size()) {  // positional reads; ReadFile may return short counts
      const uint64_t at = offset + done;
      OVERLAPPED ov{};
      ov.Offset = static_cast<DWORD>(at);
      ov.OffsetHigh = static_cast<DWORD>(at >> 32);
      const size_t want = out.size() - done;
      const DWORD chunk = want > (1u << 30) ? (1u << 30) : static_cast<DWORD>(want);
      DWORD got = 0;
      if (!::ReadFile(h_, out.data() + done, chunk, &got, &ov) || got == 0) return false;
      done += got;
    }
    return true;
  }

 private:
  HANDLE h_;
  uint64_t size_;
};

}  // namespace

namespace win32 {

std::wstring to_win_path(const std::string& utf8) {
  std::wstring w = widen(utf8);
  if (w.empty()) return w;
  for (wchar_t& c : w)
    if (c == L'/') c = L'\\';
  if (w.rfind(L"\\\\?\\", 0) == 0) return w;
  const DWORD n = ::GetFullPathNameW(w.c_str(), 0, nullptr, nullptr);
  if (n == 0) return w;
  std::wstring full(n, L'\0');
  const DWORD got = ::GetFullPathNameW(w.c_str(), n, full.data(), nullptr);
  full.resize(got);
  if (full.size() < kLongPathFrom || full.rfind(L"\\\\.\\", 0) == 0) return full;  // short, or a device path
  if (full.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + full.substr(2);
  return L"\\\\?\\" + full;
}

std::wstring sibling_path(const std::wstring&, const std::wstring&) { return {}; }  // RED stub

}  // namespace win32

std::shared_ptr<const ByteSource> open_file_source(const std::string& path) {
  const std::wstring w = win32::to_win_path(path);
  if (w.empty()) return nullptr;
  HANDLE h = ::CreateFileW(w.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return nullptr;
  LARGE_INTEGER size{};
  if (::GetFileType(h) != FILE_TYPE_DISK || !::GetFileSizeEx(h, &size)) {
    ::CloseHandle(h);
    return nullptr;
  }
  return std::make_shared<Win32FileSource>(h, static_cast<uint64_t>(size.QuadPart));
}

bool write_file(const std::string& path, const std::string& bytes) {
  HANDLE h = ::CreateFileW(win32::to_win_path(path).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  size_t done = 0;
  bool ok = true;
  while (ok && done < bytes.size()) {
    const size_t want = bytes.size() - done;
    DWORD put = 0;
    ok = ::WriteFile(h, bytes.data() + done, want > (1u << 30) ? (1u << 30) : static_cast<DWORD>(want), &put, nullptr) &&
         put > 0;
    done += put;
  }
  return ::CloseHandle(h) && ok;
}

namespace {

std::string last_error_text(DWORD e) {
  wchar_t* buf = nullptr;
  const DWORD n = ::FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                       FORMAT_MESSAGE_IGNORE_INSERTS,
                                   nullptr, e, 0, reinterpret_cast<wchar_t*>(&buf), 0, nullptr);
  std::wstring w = n && buf ? std::wstring(buf, n) : L"";
  if (buf) ::LocalFree(buf);
  while (!w.empty() && (w.back() == L'\n' || w.back() == L'\r' || w.back() == L' ')) w.pop_back();
  std::string s = narrow(w);
  return s.empty() ? "error " + std::to_string(e) : s;
}

// Renames tmp over target. POSIX semantics (Windows 10 1709+, NTFS) let the replace succeed while our
// own Win32FileSource still holds the old file open with FILE_SHARE_DELETE; the old handle keeps reading
// the old bytes. Falls back to MoveFileExW where the information class is not supported.
bool replace_file(HANDLE tmp, const std::wstring& target, DWORD* err) {
  constexpr DWORD kReplaceIfExists = 0x1, kPosixSemantics = 0x2;  // FILE_RENAME_FLAG_*
  constexpr int kFileRenameInfoEx = 22;                           // FILE_INFO_BY_HANDLE_CLASS
  const size_t bytes = sizeof(FILE_RENAME_INFO) + target.size() * sizeof(wchar_t);
  std::vector<unsigned char> buf(bytes, 0);
  auto* info = reinterpret_cast<FILE_RENAME_INFO*>(buf.data());
  const DWORD flags = kReplaceIfExists | kPosixSemantics;  // FILE_RENAME_INFO_EX: a DWORD Flags at offset 0
  std::memcpy(buf.data(), &flags, sizeof flags);         // (older headers only name the BOOLEAN member)
  info->RootDirectory = nullptr;
  info->FileNameLength = static_cast<DWORD>(target.size() * sizeof(wchar_t));
  std::copy(target.begin(), target.end(), info->FileName);
  if (::SetFileInformationByHandle(tmp, static_cast<FILE_INFO_BY_HANDLE_CLASS>(kFileRenameInfoEx), info,
                                   static_cast<DWORD>(bytes)))
    return true;
  *err = ::GetLastError();
  return false;
}

}  // namespace

SaveResult save_file(const std::string& path, uint64_t size,
                     const std::function<bool(uint64_t, std::span<char>)>& read) {
  const std::wstring target = win32::to_win_path(path);
  if (target.empty()) return {SaveError::CreateTemp, "invalid path"};
  const size_t slash = target.find_last_of(L'\\');
  const std::wstring dir = slash == std::wstring::npos ? L"" : target.substr(0, slash + 1);
  const std::wstring name = slash == std::wstring::npos ? target : target.substr(slash + 1);
  const std::wstring tmp_path = dir + L"." + name + L"." + std::to_wstring(::GetCurrentProcessId()) + L".markdow-tmp";
  // DELETE access is needed to rename the handle; FILE_SHARE_DELETE is not, since no one else should open it.
  HANDLE h = ::CreateFileW(tmp_path.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return {SaveError::CreateTemp, last_error_text(::GetLastError())};
  const auto fail = [&](SaveError e, DWORD err) {
    ::CloseHandle(h);
    ::DeleteFileW(tmp_path.c_str());
    return SaveResult{e, last_error_text(err)};
  };
  std::vector<char> chunk(1u << 20);
  for (uint64_t off = 0; off < size;) {
    const DWORD n = static_cast<DWORD>(std::min<uint64_t>(chunk.size(), size - off));
    if (!read(off, std::span<char>(chunk.data(), n))) return fail(SaveError::Read, ERROR_READ_FAULT);
    DWORD put = 0;
    if (!::WriteFile(h, chunk.data(), n, &put, nullptr) || put != n) return fail(SaveError::Write, ::GetLastError());
    off += n;
  }
  if (!::FlushFileBuffers(h)) return fail(SaveError::Write, ::GetLastError());
  DWORD err = 0;
  if (replace_file(h, target, &err)) {
    ::CloseHandle(h);
    return {};
  }
  ::CloseHandle(h);
  if (::MoveFileExW(tmp_path.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return {};
  err = ::GetLastError();
  // Classic rename semantics (FAT/exFAT, network shares, Wine) refuse to replace a file that is still open,
  // and our own Win32FileSource holds the original. Renaming an open file is allowed when every handle shares
  // DELETE, so move the original aside, move the new file in, and delete the old one (it disappears when the
  // source closes it). If the second move fails, the original gets its name back.
  if (::GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES) {
    const std::wstring old_path = dir + L"." + name + L"." + std::to_wstring(::GetCurrentProcessId()) + L".markdow-old";
    if (::MoveFileExW(target.c_str(), old_path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
      if (::MoveFileExW(tmp_path.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
        ::DeleteFileW(old_path.c_str());
        return {};
      }
      err = ::GetLastError();
      ::MoveFileExW(old_path.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH);
    }
  }
  ::DeleteFileW(tmp_path.c_str());
  return {SaveError::Replace, last_error_text(err)};
}

bool make_dirs(const std::string& path) {
  const std::wstring w = win32::to_win_path(path);
  if (w.empty()) return false;
  // Create each missing ancestor; skip the \\?\ or drive prefix.
  size_t pos = w.rfind(L"\\\\?\\", 0) == 0 ? 4 : 0;
  while ((pos = w.find(L'\\', pos + 1)) != std::wstring::npos) {
    const std::wstring part = w.substr(0, pos);
    if (part.size() > 2 && part.back() != L':') ::CreateDirectoryW(part.c_str(), nullptr);
  }
  ::CreateDirectoryW(w.c_str(), nullptr);
  const DWORD a = ::GetFileAttributesW(w.c_str());
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

// Windows has no per-file cache eviction for unprivileged processes; MD-054 defines the cold-cache method.
bool drop_file_cache(const std::string&) { return false; }

MemoryStats memory_stats() {
  MemoryStats m;
  PROCESS_MEMORY_COUNTERS_EX pmc{};
  pmc.cb = sizeof pmc;
  if (::GetProcessMemoryInfo(::GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc), sizeof pmc)) {
    if (pmc.PeakWorkingSetSize >= 1024) m.peak_working_set_kib = pmc.PeakWorkingSetSize / 1024;
    // Both fields are the commit charge on Windows 8+; Wine leaves PrivateUsage at 0, so fall back.
    const SIZE_T commit = pmc.PrivateUsage ? pmc.PrivateUsage : pmc.PagefileUsage;
    if (commit >= 1024) m.private_usage_kib = commit / 1024;
  }
  return m;
}

std::string os_name() {
  // RtlGetVersion reports the real version regardless of the manifest (GetVersionEx is shimmed).
  using RtlGetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
  OSVERSIONINFOW v{};
  v.dwOSVersionInfoSize = sizeof v;
  const HMODULE ntdll = ::GetModuleHandleW(L"ntdll.dll");
  const auto fn = ntdll ? reinterpret_cast<RtlGetVersionFn>(reinterpret_cast<void*>(::GetProcAddress(ntdll, "RtlGetVersion")))
                        : nullptr;
  if (!fn || fn(&v) != 0) return "Windows";
  char buf[64];
  std::snprintf(buf, sizeof buf, "Windows %lu.%lu.%lu", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
  return buf;
}

std::string cpu_name() {
  wchar_t name[256];
  DWORD bytes = sizeof name;
  if (::RegGetValueW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString",
                     RRF_RT_REG_SZ, nullptr, name, &bytes) != ERROR_SUCCESS)
    return "unknown";
  std::string s = narrow(name);
  const auto b = s.find_first_not_of(' ');
  if (b == std::string::npos) return "unknown";
  return s.substr(b, s.find_last_not_of(' ') - b + 1);
}

}  // namespace markdow::platform
