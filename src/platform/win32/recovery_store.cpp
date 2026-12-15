#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>

#include <algorithm>
#include <new>
#include <utility>

#include "platform/platform.hpp"
#include "platform/win32/draft_publish.hpp"
#include "platform/win32/win_path.hpp"

namespace markdow::platform {
namespace {
using win32::to_win_path;

bool valid_id(std::string_view id) {
  return id.size() == 32 && id.find_first_not_of("0123456789abcdef") == id.npos;
}

bool directory(const std::string& path) {
  const auto attrs = ::GetFileAttributesW(to_win_path(path).c_str());
  return attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) &&
         !(attrs & FILE_ATTRIBUTE_REPARSE_POINT);
}

std::string root_for(const std::string& local) {
  if (local.size() < 3 || local.find('\0') != local.npos ||
      (!(local[1] == ':' && (local[2] == '\\' || local[2] == '/')) && !local.starts_with("\\\\")) ||
      !directory(local)) return {};
  std::string path = local;
  for (const auto* child : {"/markdow", "/recovery"}) {
    path += child;
    ::CreateDirectoryW(to_win_path(path).c_str(), nullptr);
    if (!directory(path)) return {};
  }
  return path + "/";
}

// Case-insensitive lookup can resolve a different directory entry than the name we enumerated.
FileState entry(const std::string& path) {
  const auto native = to_win_path(path);
  WIN32_FIND_DATAW item{};
  HANDLE find = ::FindFirstFileW(native.c_str(), &item);
  if (find == INVALID_HANDLE_VALUE)
    return ::GetLastError() == ERROR_FILE_NOT_FOUND ? FileState::Missing : FileState::Unavailable;
  ::FindClose(find);
  if (item.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY) ||
      std::wstring_view(native).substr(native.find_last_of(L'\\') + 1) != item.cFileName)
    return FileState::Unavailable;
  return FileState::Present;
}

FileVersion probe(const std::string& path) {
  auto state = entry(path);
  return state == FileState::Present ? file_version(path) : FileVersion{state};
}

bool single_file(HANDLE h) {
  BY_HANDLE_FILE_INFORMATION info{};
  return ::GetFileInformationByHandle(h, &info) && info.nNumberOfLinks == 1 &&
         !(info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY));
}

struct File {
  HANDLE h = INVALID_HANDLE_VALUE;
  File() = default;
  File(const File&) = delete;
  File& operator=(const File&) = delete;
  ~File() { if (h != INVALID_HANDLE_VALUE) ::CloseHandle(h); }
  bool close() { return ::CloseHandle(std::exchange(h, INVALID_HANDLE_VALUE)); }
};

bool remove_record(const std::string& path, FileVersion& version) {
  if (!version.matches(probe(path))) return false;
  if (version.state == FileState::Missing) return true;
  if (!::DeleteFileW(to_win_path(path).c_str())) return false;
  version = {FileState::Missing};
  return true;
}
}  // namespace

std::string local_data_directory() {
  PWSTR path = nullptr;
  const auto hr = ::SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &path);
  const auto local = SUCCEEDED(hr) && path ? win32::from_utf16(path) : std::string{};
  ::CoTaskMemFree(path);
  return local;
}

struct DraftFile::State {
  File app, folder, lock;
  static bool hold(File& guard, const std::string& path) {
    guard.h = ::CreateFileW(to_win_path(path).c_str(), FILE_TRAVERSE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                            nullptr);
    return guard.h != INVALID_HANDLE_VALUE && directory(path);
  }

  std::string id, data, part;
  FileVersion saved, pending;
  enum class Mode { Writer, Reader, Closing };
  Mode mode = Mode::Closing;
  bool appendable = false, owns_lock = false;

  ~State() {
    // Avoid delete-pending access errors while another process is checking for an active owner.
    // A killed process can leave an empty file. OPEN_ALWAYS acquires it again without a stale lock.
    if (owns_lock) {
      FILE_DISPOSITION_INFO info{TRUE};
      ::SetFileInformationByHandle(lock.h, FileDispositionInfo, &info, sizeof info);
    }
  }

  static std::expected<Handle, DraftAccess> acquire(const std::string& local, const std::string& id, bool fresh) {
    constexpr auto failed = std::unexpected(DraftAccess::Unavailable);
    if (!valid_id(id)) return failed;
    const auto root = root_for(local);
    if (root.empty()) return failed;
    auto s = std::make_shared<State>();
    if (!s->hold(s->app, local + "/markdow") || !s->hold(s->folder, local + "/markdow/recovery")) return failed;
    s->id = id;
    s->data = root + id + ".mkdr";
    s->part = root + id + ".part";
    const auto lock = root + id + ".lock";
    s->lock.h = ::CreateFileW(to_win_path(lock).c_str(), GENERIC_READ | GENERIC_WRITE | DELETE,
                              0, nullptr, OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (s->lock.h == INVALID_HANDLE_VALUE) {
      if (::GetLastError() == ERROR_SHARING_VIOLATION) return std::unexpected(DraftAccess::Busy);
      return failed;
    }
    LARGE_INTEGER size{};
    if (entry(lock) != FileState::Present || !single_file(s->lock.h) ||
        !::GetFileSizeEx(s->lock.h, &size) || size.QuadPart != 0) return failed;
    s->owns_lock = true;
    s->saved = probe(s->data);
    s->pending = probe(s->part);
    if (s->saved.state == FileState::Unavailable || s->pending.state == FileState::Unavailable) return failed;
    bool exists = s->saved.state == FileState::Present || s->pending.state == FileState::Present;
    if (fresh && exists) return failed;
    if (!fresh && !exists) return std::unexpected(DraftAccess::Missing);
    s->mode = fresh ? Mode::Writer : Mode::Reader;
    return Handle(new DraftFile(std::move(s)));
  }
};

DraftFile::DraftFile(std::shared_ptr<State> state) : state_(std::move(state)) {}
DraftFile::~DraftFile() = default;
const std::string& DraftFile::id() const { return state_->id; }
const std::string& DraftFile::path() const {
  const auto& s = *state_;
  return s.saved.state == FileState::Missing && s.pending.state == FileState::Present ? s.part : s.data;
}

bool DraftFile::has_unpublished_replacement() const {
  return state_->saved.state == FileState::Present && state_->pending.state == FileState::Present;
}

std::shared_ptr<const ByteSource> DraftFile::open_source() const try {
  const auto& s = *state_;
  if (s.mode != State::Mode::Reader) return nullptr;
  const auto unchanged = [&] { return s.saved.matches(probe(s.data)) && s.pending.matches(probe(s.part)); };
  if (!unchanged()) return nullptr;
  const auto& expected = s.saved.state == FileState::Present ? s.saved : s.pending;
  auto source = open_record(path(), expected);
  if (!source || !unchanged()) return nullptr;
  // A pending deletion can remain discoverable until the file handle closes.
  // Destroy the byte source before releasing the claim, even across editor snapshots.
  struct Reader {
    std::shared_ptr<State> claim;
    std::shared_ptr<const ByteSource> bytes;
  };
  auto reader = std::make_shared<Reader>(state_, source);
  return std::shared_ptr<const ByteSource>(std::move(reader), source.get());
} catch (const std::bad_alloc&) {
  return nullptr;
}

DraftFile::Handle DraftFile::create(const std::string& local) {
  GUID guid{};
  if (FAILED(::CoCreateGuid(&guid))) return {};
  constexpr char digits[] = "0123456789abcdef";
  std::string id;
  const auto* bytes = reinterpret_cast<const unsigned char*>(&guid);
  for (size_t i = 0; i < sizeof guid; ++i) {
    id += digits[bytes[i] >> 4];
    id += digits[bytes[i] & 15];
  }
  auto f = State::acquire(local, id, true);
  if (!f) return {};
  return std::move(*f);
}

std::expected<DraftFile::Handle, DraftAccess> DraftFile::claim(const std::string& local, const std::string& id) {
  return State::acquire(local, id, false);
}

std::optional<std::vector<std::string>> DraftFile::list(const std::string& local) {
  const auto root = root_for(local);
  if (root.empty()) return std::nullopt;
  std::vector<std::string> ids;
  WIN32_FIND_DATAW item{};
  HANDLE find = ::FindFirstFileW(to_win_path(root + "*").c_str(), &item);
  if (find == INVALID_HANDLE_VALUE) {
    if (::GetLastError() == ERROR_FILE_NOT_FOUND) return ids;
    return std::nullopt;
  }
  do {
    if (item.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) continue;
    std::wstring_view name(item.cFileName);
    if (name.size() != 37 || !(name.ends_with(L".mkdr") || name.ends_with(L".part"))) continue;
    if (name.substr(0, 32).find_first_not_of(L"0123456789abcdef") != name.npos) continue;
    ids.emplace_back(name.begin(), name.begin() + 32);
  } while (::FindNextFileW(find, &item));
  const auto error = ::GetLastError();
  ::FindClose(find);
  if (error != ERROR_NO_MORE_FILES) return std::nullopt;
  std::sort(ids.begin(), ids.end());
  ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
  return ids;
}

bool DraftFile::commit(bool checkpoint, const Emit& emit) {
  auto& s = *state_;
  if (s.mode != State::Mode::Writer || (!checkpoint && !s.appendable)) return false;
  s.appendable = false;
  if (!s.saved.matches(probe(s.data)) || !s.pending.matches(probe(s.part))) return false;
  // A reader may have blocked removal of our previous failed checkpoint.
  if (s.pending.state == FileState::Present && (!checkpoint || !remove_record(s.part, s.pending))) return false;
  const auto& target = checkpoint ? s.part : s.data;
  File out;
  out.h = ::CreateFileW(to_win_path(target).c_str(), GENERIC_WRITE | FILE_READ_ATTRIBUTES,
                        FILE_SHARE_READ, nullptr, checkpoint ? CREATE_NEW : OPEN_EXISTING,
                        FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (out.h == INVALID_HANDLE_VALUE || !single_file(out.h)) return false;
  auto opened = probe(target);
  if (opened.state != FileState::Present || (!checkpoint && !s.saved.matches(opened))) return false;
  if (!checkpoint && !::SetFilePointerEx(out.h, {}, nullptr, FILE_END)) return false;
  uint64_t end = opened.size;
  bool ok = true;
  try {
    ok = emit([&](std::string_view bytes) {
      DWORD n = 0;
      if (!ok || bytes.size() > MAXDWORD ||
          !::WriteFile(out.h, bytes.data(), static_cast<DWORD>(bytes.size()), &n, nullptr) || n != bytes.size())
        return ok = false;
      end += n;
      return true;
    }) && ok && end > opened.size;
  } catch (const std::bad_alloc&) {
    ok = false;
  }
  ok = out.close() && ok;
  auto written = probe(target);
  if (!opened.same_file(written)) return false;
  ok = ok && written.size == end;
  if (checkpoint) {
    s.pending = written;
    if (!ok || !s.saved.matches(probe(s.data)) ||
        !::MoveFileExW(to_win_path(s.part).c_str(), to_win_path(s.data).c_str(),
                       s.saved.state == FileState::Present ? MOVEFILE_REPLACE_EXISTING : 0)) {
      remove_record(s.part, s.pending);
      return false;
    }
    s.pending = {FileState::Missing};
    ok = win32::confirm_publication(s.saved, written, probe(s.data));
  } else {
    s.saved = written;
  }
  s.appendable = ok;
  return ok;
}

bool DraftFile::discard() {
  auto& s = *state_;
  s.mode = State::Mode::Closing;
  return s.saved.matches(probe(s.data)) && remove_record(s.part, s.pending) && remove_record(s.data, s.saved);
}
}  // namespace markdow::platform
