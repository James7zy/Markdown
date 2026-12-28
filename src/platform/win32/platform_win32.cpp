// L1 Windows backend (ADR-0002, spec MKD-47). Paths cross this interface as UTF-8 and become UTF-16 here.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#include <sddl.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "platform/copy_chunks.hpp"
#include "platform/platform.hpp"
#include "platform/resource_path.hpp"
#include "platform/win32/win_path.hpp"

namespace markdow::platform {

std::string win32::from_utf16(const std::wstring& w) {
  if (w.empty()) return {};
  const int n = ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  if (n <= 0) return {};
  std::string s(static_cast<size_t>(n), '\0');
  ::WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), n, nullptr, nullptr);
  return s;
}

namespace {

std::wstring widen(const std::string& s) {
  if (s.empty()) return {};
  const int n = ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), nullptr, 0);
  if (n <= 0) return {};
  std::wstring w(static_cast<size_t>(n), L'\0');
  ::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), static_cast<int>(s.size()), w.data(), n);
  return w;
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

std::wstring full_path(const std::wstring& path) {
  if (path.starts_with(L"\\\\?\\")) return path;  // verbatim: "a." there is not "a"
  const DWORD n = ::GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
  std::wstring full(n, L'\0');
  if (n) full.resize(::GetFullPathNameW(path.c_str(), n, full.data(), nullptr));
  return full.size() < n ? full : std::wstring();  // the current directory may have changed in between
}

std::wstring to_win_path(const std::string& utf8) {
  std::wstring w = widen(utf8);
  if (w.empty()) return w;
  for (wchar_t& c : w)
    if (c == L'/') c = L'\\';
  if (w.rfind(L"\\\\?\\", 0) == 0) return w;
  const std::wstring full = full_path(w);
  if (full.empty()) return w;
  if (full.size() < kLongPathFrom || full.rfind(L"\\\\.\\", 0) == 0) return full;  // short, or a device path
  if (full.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + full.substr(2);
  return L"\\\\?\\" + full;
}

std::wstring sibling_path(const std::wstring& target, const std::wstring& name) {
  const size_t slash = target.find_last_of(L'\\');
  std::wstring s = (slash == std::wstring::npos ? std::wstring() : target.substr(0, slash + 1)) + name;
  if (s.size() < kLongPathFrom || s.rfind(L"\\\\?\\", 0) == 0 || s.rfind(L"\\\\.\\", 0) == 0) return s;
  if (s.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + s.substr(2);
  return L"\\\\?\\" + s;
}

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

namespace {
FileVersion version_from_info(const BY_HANDLE_FILE_INFORMATION& info);
}  // namespace

std::shared_ptr<const ByteSource> open_document_resource(std::string_view document, std::string_view relative,
                                                         FileVersion* opened) {
  if (document.size() < 4 || document.size() > 4 * 32767 || document[1] != ':' ||
      (document[2] != '/' && document[2] != '\\')) return nullptr;
  const char drive = document[0];
  if (!(drive >= 'a' && drive <= 'z') && !(drive >= 'A' && drive <= 'Z')) return nullptr;
  std::string tail(document.substr(3));
  std::replace(tail.begin(), tail.end(), '\\', '/');
  auto path = widen(detail::resource_path(tail, relative));
  if (path.empty() || path.size() + 7 >= 32767) return nullptr;
  std::wstring root = L"C:\\";
  root[0] = drive;
  if (::GetDriveTypeW(root.c_str()) != DRIVE_FIXED) return nullptr;
  std::replace(path.begin(), path.end(), L'/', L'\\');
  const auto full = L"\\\\?\\" + root + path;

  // Check each component itself and prevent renaming its parents until we own the file.
  using Handle = std::unique_ptr<void, decltype(&::CloseHandle)>;
  std::vector<Handle> parents;
  for (size_t start = 7;;) {
    const auto slash = full.find(L'\\', start);
    const bool leaf = slash == full.npos;
    const DWORD access = leaf ? GENERIC_READ : FILE_READ_ATTRIBUTES | FILE_TRAVERSE;
    const DWORD share = FILE_SHARE_READ | (leaf ? FILE_SHARE_DELETE : FILE_SHARE_WRITE);
    const DWORD flags = FILE_FLAG_OPEN_REPARSE_POINT | (leaf ? 0 : FILE_FLAG_BACKUP_SEMANTICS);
    HANDLE h = ::CreateFileW(full.substr(0, slash).c_str(), access, share, nullptr, OPEN_EXISTING, flags, nullptr);
    if (h == INVALID_HANDLE_VALUE) return nullptr;
    Handle handle(h, ::CloseHandle);
    BY_HANDLE_FILE_INFORMATION info{};
    if (::GetFileType(h) != FILE_TYPE_DISK || !::GetFileInformationByHandle(h, &info) ||
        (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_OFFLINE)) ||
        bool(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == leaf) return nullptr;
    if (leaf) {
      if (info.nNumberOfLinks != 1) return nullptr;
      const auto size = (uint64_t(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
      auto result = std::make_shared<Win32FileSource>(h, size);
      handle.release();
      if (opened) *opened = version_from_info(info);  // the same fields as file_version()
      return result;
    }
    parents.push_back(std::move(handle));
    start = slash + 1;
  }
}

std::shared_ptr<const ByteSource> temporary_copy(const ByteSource& source) {
  std::wstring dir(32768, L'\0');
  const DWORD n = ::GetTempPathW(static_cast<DWORD>(dir.size()), dir.data());
  if (n == 0 || n >= dir.size()) return nullptr;
  dir.resize(n);
  static std::atomic<unsigned> counter{0};
  HANDLE h = INVALID_HANDLE_VALUE;
  for (int i = 0; i < 100; ++i) {
    const auto name = L"markdow-source-" + std::to_wstring(::GetCurrentProcessId()) + L"-" +
                      std::to_wstring(counter++) + L".tmp";
    const auto path = win32::sibling_path(dir, name);
    h = ::CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                      FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h != INVALID_HANDLE_VALUE) break;
    const DWORD err = ::GetLastError();
    if (err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) return nullptr;
  }
  if (h == INVALID_HANDLE_VALUE) return nullptr;
  auto result = std::make_shared<Win32FileSource>(h, source.size());
  const auto write = [h](std::span<const char> bytes) {
    DWORD written = 0;
    return ::WriteFile(h, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) && written == bytes.size();
  };
  if (!copy_chunks(source, write) || !::FlushFileBuffers(h)) return nullptr;
  return result;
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
  std::string s = win32::from_utf16(w);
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

// Reject directory syntax before GetFullPathNameW can turn "name/." into "name".
bool invalid_target(const std::string& path) {
  return path.empty() || path.find('\0') != std::string::npos ||
         path.find_last_not_of("/\\. ") != path.size() - 1;
}

std::wstring parent_of(const std::wstring& target) {
  return target.substr(0, target.find_last_of(L'\\') + 1);
}

// Classic replacement and cleanup use sibling names. A lock on just the parent
// cannot prevent a higher directory being moved while we stream document bytes.
struct SaveDirectories {
  std::vector<HANDLE> handles;
  ~SaveDirectories() {
    for (HANDLE h : handles) ::CloseHandle(h);
  }

  bool hold(const std::wstring& target) {
    // Skip the volume root or the server and share of a UNC path.
    const bool extended = target.starts_with(L"\\\\?\\");
    const bool extended_unc = extended && ::_wcsnicmp(target.c_str() + 4, L"UNC\\", 4) == 0;
    const bool unc = extended_unc || (!extended && target.starts_with(L"\\\\"));
    const size_t start = extended_unc ? 8 : extended ? 4 : unc ? 2 : 0;
    size_t pos = target.find(L'\\', start);
    if (unc && pos != std::wstring::npos) pos = target.find(L'\\', pos + 1);
    if (pos == std::wstring::npos) return false;
    while ((pos = target.find(L'\\', pos + 1)) != std::wstring::npos) {
      HANDLE h = ::CreateFileW(target.substr(0, pos).c_str(), FILE_TRAVERSE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
      if (h == INVALID_HANDLE_VALUE) return false;
      handles.push_back(h);
    }
    return true;
  }
};

// The access list of an open file as a self-relative descriptor, empty if it cannot be read.
std::vector<unsigned char> access_of(HANDLE h) {
  DWORD n = 0;
  ::GetKernelObjectSecurity(h, DACL_SECURITY_INFORMATION, nullptr, 0, &n);
  std::vector<unsigned char> sd(n);
  if (!n || !::GetKernelObjectSecurity(h, DACL_SECURITY_INFORMATION, sd.data(), n, &n)) return {};
  // Setting it keeps this mark only on request.
  auto& control = reinterpret_cast<SECURITY_DESCRIPTOR*>(sd.data())->Control;
  if (control & SE_DACL_AUTO_INHERITED) control |= SE_DACL_AUTO_INHERIT_REQ;
  return sd;
}

// The same entries in the same order, and as much or as little open to those of the folder.
bool same_access(std::vector<unsigned char> a, std::vector<unsigned char> b) {
  const auto list = [](std::vector<unsigned char>& sd, SECURITY_DESCRIPTOR_CONTROL& control) -> std::optional<std::string_view> {
    BOOL present = FALSE, byDefault = FALSE;
    PACL acl = nullptr;
    DWORD revision = 0;
    if (sd.empty() || !::GetSecurityDescriptorDacl(sd.data(), &present, &acl, &byDefault) ||
        !::GetSecurityDescriptorControl(sd.data(), &control, &revision)) return std::nullopt;
    return present && acl ? std::string_view(reinterpret_cast<const char*>(acl), acl->AclSize) : std::string_view();
  };
  SECURITY_DESCRIPTOR_CONTROL ca = 0, cb = 0;
  const auto x = list(a, ca), y = list(b, cb);
  return x && y && *x == *y && !((ca ^ cb) & SE_DACL_PROTECTED);
}

// What a file has besides its text, for the one that replaces it (spec MKD-44 keep-metadata).
struct Kept {
  bool denied = false;  // the user may not write to the file
  DWORD unknown = 0;    // it has permissions, but this kept them from being read
  DWORD attributes = 0;
  FILETIME created{};
  bool has_streams = false;
  std::vector<unsigned char> access;  // empty: none, or unknown

  explicit Kept(const std::wstring& path) {
    constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    const auto open = [&](DWORD rights) {
      return ::CreateFileW(path.c_str(), rights, kShareAll, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    };
    HANDLE h = open(FILE_WRITE_DATA);
    if (h != INVALID_HANDLE_VALUE) ::CloseHandle(h);
    else denied = ::GetLastError() == ERROR_ACCESS_DENIED;  // any other reason: replacing it decides
    if (denied) return;
    h = open(READ_CONTROL | FILE_READ_ATTRIBUTES);
    if (h == INVALID_HANDLE_VALUE) {
      unknown = ::GetLastError();
      h = open(FILE_READ_ATTRIBUTES);
      if (h == INVALID_HANDLE_VALUE) return;
    }
    BY_HANDLE_FILE_INFORMATION info{};
    if (::GetFileInformationByHandle(h, &info)) {
      attributes = info.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_ENCRYPTED | FILE_ATTRIBUTE_NOT_CONTENT_INDEXED);
      created = info.ftCreationTime;
    }
    DWORD flags = 0;
    const bool told = ::GetVolumeInformationByHandleW(h, nullptr, 0, nullptr, nullptr, &flags, nullptr, 0);  // some shares do not
    has_streams = !told || (flags & FILE_NAMED_STREAMS);
    if (!unknown && (!told || (flags & FILE_PERSISTENT_ACLS))) {
      access = access_of(h);
      if (access.empty()) unknown = ::GetLastError();
    }
    if (!(flags & FILE_PERSISTENT_ACLS)) unknown = 0;
    ::CloseHandle(h);
  }
};

// Told of each part that was copied; false gives up.
using CopyTold = std::function<bool(uint64_t)>;

bool copy_stream(const std::wstring& from, const std::wstring& to, std::vector<char>& chunk, const CopyTold& told) {
  constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
  const HANDLE in = ::CreateFileW(from.c_str(), FILE_READ_DATA, kShareAll, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (in == INVALID_HANDLE_VALUE) return false;
  const HANDLE out = ::CreateFileW(to.c_str(), FILE_WRITE_DATA, kShareAll, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
  bool ok = out != INVALID_HANDLE_VALUE;
  for (DWORD n = 1, put = 0; ok && n;)
    ok = ::ReadFile(in, chunk.data(), static_cast<DWORD>(chunk.size()), &n, nullptr) &&
         (!n || (::WriteFile(out, chunk.data(), n, &put, nullptr) && put == n && told(n)));
  ok = ok && ::FlushFileBuffers(out);
  const DWORD error = ::GetLastError();
  if (!ok && out != INVALID_HANDLE_VALUE) {  // half of it would look whole, and it may be impossible to delete
    ::SetFilePointer(out, 0, nullptr, FILE_BEGIN);
    ::SetEndOfFile(out);
  }
  if (out != INVALID_HANDLE_VALUE) ::CloseHandle(out);
  ::CloseHandle(in);
  ::SetLastError(error);
  return ok;
}

// Every stream but the text itself. The error that kept some of them from being found, or 0.
template <class F>
DWORD each_stream(const std::wstring& path, const F& visit) {
  WIN32_FIND_STREAM_DATA item;
  const HANDLE find = ::FindFirstStreamW(path.c_str(), FindStreamInfoStandard, &item, 0);
  if (find == INVALID_HANDLE_VALUE) {
    const DWORD error = ::GetLastError();
    const bool none = error == ERROR_HANDLE_EOF || error == ERROR_NOT_SUPPORTED || error == ERROR_INVALID_FUNCTION || error == ERROR_INVALID_PARAMETER;
    return none ? 0 : error;
  }
  do {
    if (::wcscmp(item.cStreamName, L"::$DATA") != 0) visit(item);
  } while (::FindNextStreamW(find, &item));
  const DWORD end = ::GetLastError();
  ::FindClose(find);
  return end == ERROR_HANDLE_EOF ? 0 : end;
}

// One that cannot be copied whole is left out. The first error, or 0. None is begun after told() gave up.
DWORD copy_streams(const std::wstring& from, const std::wstring& to, std::vector<char>& chunk, const CopyTold& told) {
  const auto name = [](const std::wstring& file, const wchar_t* stream) {
    return win32::sibling_path(file, file.substr(file.find_last_of(L'\\') + 1) + stream);
  };
  DWORD first = 0;
  const DWORD end = each_stream(from, [&](const WIN32_FIND_STREAM_DATA& item) {
    if (!told(0)) return;
    const std::wstring copy = name(to, item.cStreamName);
    if (copy_stream(name(from, item.cStreamName), copy, chunk, told)) return;
    if (!first) first = ::GetLastError();
    ::DeleteFileW(copy.c_str());
  });
  return first ? first : end;
}

FileVersion version_from_info(const BY_HANDLE_FILE_INFORMATION& info) {
  const auto join = [](DWORD hi, DWORD lo) { return (static_cast<uint64_t>(hi) << 32) | lo; };
  return {FileState::Present, info.dwVolumeSerialNumber, join(info.nFileIndexHigh, info.nFileIndexLow),
          join(info.nFileSizeHigh, info.nFileSizeLow),
          join(info.ftLastWriteTime.dwHighDateTime, info.ftLastWriteTime.dwLowDateTime)};
}

FileVersion probe_version(const std::wstring& target, bool for_save) {
  if (target.empty() || target.back() == L'\\') return {};
  const DWORD attrs = ::GetFileAttributesW(target.c_str());
  if (attrs == INVALID_FILE_ATTRIBUTES) {
    const DWORD err = ::GetLastError();
    if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
      const DWORD parent = ::GetFileAttributesW(parent_of(target).c_str());
      if (parent != INVALID_FILE_ATTRIBUTES && (parent & FILE_ATTRIBUTE_DIRECTORY)) return {FileState::Missing};
    }
    return {};
  }
  if (attrs & FILE_ATTRIBUTE_DIRECTORY) return {};
  // Rename replaces the link itself, whereas a read follows it. Never silently remove that link.
  if (for_save && (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
    WIN32_FIND_DATAW data{};
    HANDLE find = ::FindFirstFileW(target.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) return {};
    ::FindClose(find);
    if (IsReparseTagNameSurrogate(data.dwReserved0)) return {};
  }
  HANDLE h = ::CreateFileW(target.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (h == INVALID_HANDLE_VALUE) return {};
  BY_HANDLE_FILE_INFORMATION info{};
  const bool ok = ::GetFileType(h) == FILE_TYPE_DISK && ::GetFileInformationByHandle(h, &info);
  ::CloseHandle(h);
  if (!ok || (info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return {};
  return version_from_info(info);
}

}  // namespace

std::shared_ptr<const ByteSource> DraftFile::open_record(const std::string& path, const FileVersion& version) {
  // Only private drafts can deny shared writes. Share deletion so cleanup can unlink the name.
  HANDLE h = ::CreateFileW(win32::to_win_path(path).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (h == INVALID_HANDLE_VALUE) return nullptr;
  std::unique_ptr<void, decltype(&::CloseHandle)> guard(h, ::CloseHandle);
  BY_HANDLE_FILE_INFORMATION info{};
  if (::GetFileType(h) != FILE_TYPE_DISK || !::GetFileInformationByHandle(h, &info) ||
      info.nNumberOfLinks != 1 || (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
      !version.matches(version_from_info(info))) return nullptr;
  auto source = std::make_shared<Win32FileSource>(h, version.size);
  guard.release();
  return source;
}

std::wstring win32::user_path(const std::wstring& final) {
  if (!final.starts_with(L"\\\\?\\") || final.size() < 8 || final[5] != L':' || final[6] != L'\\' || final[7] == L'$') return {};
  const auto plain = final.substr(4);
  return full_path(plain) == plain ? plain : final;  // "a." is there only with the prefix
}

std::wstring win32::moved_to(const std::string& path, const FileVersion& known) {
  if (known.state != FileState::Present || invalid_target(path)) return {};
  const auto gone = [](const std::wstring& name) {
    if (::GetFileAttributesW(name.c_str()) != INVALID_FILE_ATTRIBUTES) return false;
    const DWORD error = ::GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
  };
  auto above = to_win_path(path);
  if (!gone(above)) return {};
  // Any folder of the volume would do for Windows. Wine looks only below this one: the nearest that is left.
  do {
    if (above.ends_with(L'\\')) above.pop_back();
    above = parent_of(above);
  } while (!above.empty() && gone(above));
  constexpr DWORD kShareAll = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
  const HANDLE folder = ::CreateFileW(above.c_str(), 0, kShareAll, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (folder == INVALID_HANDLE_VALUE) return {};
  FILE_ID_DESCRIPTOR id{};
  id.dwSize = sizeof id;
  id.Type = FileIdType;
  id.FileId.QuadPart = static_cast<LONGLONG>(known.file);
  const HANDLE file = ::OpenFileById(folder, &id, FILE_READ_ATTRIBUTES, kShareAll, nullptr, 0);
  ::CloseHandle(folder);
  if (file == INVALID_HANDLE_VALUE) return {};
  std::wstring name(32768, L'\0');
  const DWORD n = ::GetFinalPathNameByHandleW(file, name.data(), static_cast<DWORD>(name.size()), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
  ::CloseHandle(file);
  name.resize(n < name.size() ? n : 0);
  name = user_path(name);
  return !name.empty() && known.matches(file_version(from_utf16(name))) ? name : std::wstring();
}

FileVersion file_version(const std::string& path) {
  if (invalid_target(path)) return {};
  return probe_version(win32::to_win_path(path), false);
}

uint64_t extra_bytes(const std::string& path) {
  if (invalid_target(path)) return 0;
  uint64_t sum = 0;
  each_stream(win32::to_win_path(path), [&](const WIN32_FIND_STREAM_DATA& item) { sum += static_cast<uint64_t>(item.StreamSize.QuadPart); });
  return sum;
}

SaveResult save_file(const std::string& path, uint64_t size,
                     const std::function<bool(uint64_t, std::span<char>)>& read,
                     std::optional<FileVersion> expected, uint8_t accepted, const std::function<bool(uint64_t)>& extra) {
  const std::wstring target = win32::to_win_path(path);
  const auto changed = [&] { return expected && !expected->matches(probe_version(target, true)); };
  if (expected && (invalid_target(path) || changed())) return save_conflict();
  if (target.empty()) return {SaveError::CreateTemp, "invalid path"};
  const size_t slash = target.find_last_of(L'\\');
  const std::wstring name = slash == std::wstring::npos ? target : target.substr(slash + 1);
  constexpr auto kDenied = "没有写入此文件的权限";
  std::optional<Kept> kept;
  const DWORD attrs = ::GetFileAttributesW(target.c_str());
  if (attrs != INVALID_FILE_ATTRIBUTES) {  // refuse before touching anything (gate-2 B1, M1)
    if (attrs & FILE_ATTRIBUTE_DIRECTORY) return {SaveError::Replace, "目标是一个文件夹"};
    if (attrs & FILE_ATTRIBUTE_READONLY) return {SaveError::Replace, "目标文件是只读的"};
    kept.emplace(target);
    if (kept->denied) return {SaveError::Replace, kDenied};
  }
  SaveDirectories dirs;
  if (expected && !dirs.hold(target)) return save_conflict();
  // Unique sibling names: stale temp files from a crashed run, or set-aside files still pending deletion,
  // never block a save.
  static std::atomic<unsigned> counter{0};
  const auto sibling = [&](const wchar_t* kind) {
    // No leading dot: a share on Samba shows such a file as hidden, and with its attributes set it stays so.
    return win32::sibling_path(target, name + L"." + std::to_wstring(::GetCurrentProcessId()) + L"-" +
                                           std::to_wstring(counter++) + kind);
  };
  std::vector<char> chunk(1u << 20);  // before there is a file that would be left
  std::wstring tmp_path;
  HANDLE h = INVALID_HANDLE_VALUE;
  DWORD err = 0;
  for (int attempt = 0; attempt < 100 && h == INVALID_HANDLE_VALUE; ++attempt) {
    tmp_path = sibling(L".markdow-tmp");
    // DELETE access is needed to rename the handle; no one else should open the temp file.
    const auto create = [&](DWORD more, bool encrypted = true) {
      return ::CreateFileW(tmp_path.c_str(), GENERIC_WRITE | DELETE | more, 0, nullptr, CREATE_NEW,
                           FILE_ATTRIBUTE_NORMAL | (kept && encrypted ? kept->attributes & FILE_ATTRIBUTE_ENCRYPTED : 0), nullptr);
    };
    h = create(kept && !kept->access.empty() ? WRITE_DAC : 0);
    err = ::GetLastError();
    if (h == INVALID_HANDLE_VALUE && err == ERROR_ACCESS_DENIED && kept) h = create(0), err = ::GetLastError();  // a share may refuse only that
    if (h == INVALID_HANDLE_VALUE && kept && (kept->attributes & FILE_ATTRIBUTE_ENCRYPTED)) h = create(WRITE_DAC, false), err = ::GetLastError();
    if (h == INVALID_HANDLE_VALUE && err != ERROR_FILE_EXISTS && err != ERROR_ALREADY_EXISTS) break;
  }
  if (h == INVALID_HANDLE_VALUE) return {SaveError::CreateTemp, last_error_text(err)};
  const auto remove_temp = [&] {
    if (::DeleteFileW(tmp_path.c_str()) || ::GetLastError() != ERROR_ACCESS_DENIED) return;
    PSECURITY_DESCRIPTOR mine = nullptr;  // its permissions, or the folder's, forbid that: its owner may change them
    if (!::ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;;FA;;;OW)", SDDL_REVISION_1, &mine, nullptr)) return;
    ::SetFileSecurityW(tmp_path.c_str(), DACL_SECURITY_INFORMATION, mine);
    ::LocalFree(mine);
    ::DeleteFileW(tmp_path.c_str());
  };
  const auto fail = [&](SaveError e, DWORD code) {
    ::CloseHandle(h);
    remove_temp();
    return SaveResult{e, last_error_text(code)};
  };
  SaveResult unkept;
  unkept.error = SaveError::Unkept;
  const auto lose = [&](SaveLoss kind, const char* what, DWORD code) {
    if (unkept.lost & kind) return;
    unkept.lost |= kind;
    unkept.detail += (unkept.detail.empty() ? "" : "\n") + std::string(what) + "：" + last_error_text(code);
  };
  const auto refused = [&] {  // more would be lost than was agreed to
    if (!(unkept.lost & ~accepted)) return false;
    ::CloseHandle(h);
    remove_temp();
    return true;
  };
  const auto keep_access = [&](Kept& from) {
    if (from.unknown) return lose(kLostAccess, "访问权限", from.unknown);
    if (from.access.empty() || same_access(access_of(h), from.access)) return;
    if (!::SetKernelObjectSecurity(h, DACL_SECURITY_INFORMATION, from.access.data())) lose(kLostAccess, "访问权限", ::GetLastError());
  };
  if (kept) {  // before the text, which must never be open to more people than the file was
    keep_access(*kept);
    BY_HANDLE_FILE_INFORMATION got{};
    if ((kept->attributes & FILE_ATTRIBUTE_ENCRYPTED) &&
        !(::GetFileInformationByHandle(h, &got) && (got.dwFileAttributes & FILE_ATTRIBUTE_ENCRYPTED)))
      lose(kLostEncryption, "加密", ERROR_NOT_SUPPORTED);
    bool go = true;
    const auto told = [&](uint64_t n) { return go = (!extra || extra(n)) && go; };
    if (const DWORD error = kept->has_streams ? copy_streams(target, tmp_path, chunk, told) : 0) lose(kLostStreams, "附加数据", error);
    if (!told(0)) return fail(SaveError::Read, ERROR_CANCELLED);
    const DWORD others = kept->attributes & ~static_cast<DWORD>(FILE_ATTRIBUTE_ENCRYPTED);
    FILE_BASIC_INFO info{};  // zero: unchanged
    info.CreationTime.LowPart = kept->created.dwLowDateTime;
    info.CreationTime.HighPart = static_cast<LONG>(kept->created.dwHighDateTime);
    info.FileAttributes = others | FILE_ATTRIBUTE_ARCHIVE;
    if (!::SetFileInformationByHandle(h, FileBasicInfo, &info, sizeof info) && others)  // the time alone is not worth a question
      lose(kLostAttributes, "隐藏等属性", ::GetLastError());
    if (refused()) return unkept;
  }
  for (uint64_t off = 0; off < size;) {
    const DWORD n = static_cast<DWORD>(std::min<uint64_t>(chunk.size(), size - off));
    if (!read(off, std::span<char>(chunk.data(), n))) return fail(SaveError::Read, ERROR_READ_FAULT);
    DWORD put = 0;
    if (!::WriteFile(h, chunk.data(), n, &put, nullptr) || put != n) return fail(SaveError::Write, ::GetLastError());
    off += n;
  }
  if (!::FlushFileBuffers(h)) return fail(SaveError::Write, ::GetLastError());
  const auto conflict = [&] {
    remove_temp();
    return save_conflict();
  };
  if (kept && !changed()) {  // the permissions may have been tightened while a long text was written
    Kept now(target);
    if (now.denied) return fail(SaveError::Replace, ERROR_ACCESS_DENIED);  // no longer theirs to write
    if (now.unknown || !same_access(now.access, kept->access)) keep_access(now);
    if (refused()) return unkept;
  }
  if (changed()) {
    ::CloseHandle(h);
    return conflict();
  }
  if (expected && expected->state == FileState::Missing) {
    ::CloseHandle(h);
    if (::MoveFileExW(tmp_path.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) return {};
    err = ::GetLastError();
    if (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS || changed()) return conflict();
    remove_temp();
    return {SaveError::Replace, last_error_text(err)};
  }
  if (replace_file(h, target, &err)) {  // (1) POSIX-semantics rename over the target
    ::CloseHandle(h);
    return {};
  }
  ::CloseHandle(h);
  if (changed()) return conflict();
  if (::MoveFileExW(tmp_path.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return {};
  err = ::GetLastError();  // (2) classic replace failed
  // (3) Classic semantics (FAT/exFAT, network shares, Wine) refuse to replace a file that is still open, and our
  // own Win32FileSource holds the original. Renaming an open file is allowed when every handle shares DELETE, so
  // move the original aside, move the new file in and delete the old one (it disappears once the source closes
  // it). Only for an existing regular file that was refused for access or sharing reasons.
  const DWORD now = ::GetFileAttributesW(target.c_str());
  const bool regular = now != INVALID_FILE_ATTRIBUTES && !(now & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY));
  if (regular && (err == ERROR_ACCESS_DENIED || err == ERROR_SHARING_VIOLATION)) {
    std::wstring old_path;
    bool moved = false;
    for (int attempt = 0; attempt < 100 && !moved; ++attempt) {
      old_path = sibling(L".markdow-old");
      if (changed()) return conflict();
      moved = ::MoveFileExW(target.c_str(), old_path.c_str(), MOVEFILE_WRITE_THROUGH);
      const DWORD e = moved ? 0 : ::GetLastError();
      if (!moved && e != ERROR_FILE_EXISTS && e != ERROR_ALREADY_EXISTS) {
        err = e;
        break;
      }
    }
    if (moved) {
      if (::MoveFileExW(tmp_path.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
        ::DeleteFileW(old_path.c_str());
        return {};
      }
      err = ::GetLastError();
      if (!::MoveFileExW(old_path.c_str(), target.c_str(), MOVEFILE_WRITE_THROUGH)) {
        remove_temp();  // the original is intact, only under the set-aside name (gate-2 m3)
        std::wstring where = old_path.rfind(L"\\\\?\\", 0) == 0 ? old_path.substr(4) : old_path;
        return {SaveError::Replace, last_error_text(err) + "；原文件已改名为 " + win32::from_utf16(where)};
      }
    }
  }
  remove_temp();
  return {SaveError::Replace, last_error_text(err)};
}

bool remove_file(const std::string& path) { return ::DeleteFileW(win32::to_win_path(path).c_str()); }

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
  std::string s = win32::from_utf16(name);
  const auto b = s.find_first_not_of(' ');
  if (b == std::string::npos) return "unknown";
  return s.substr(b, s.find_last_not_of(' ') - b + 1);
}

}  // namespace markdow::platform
