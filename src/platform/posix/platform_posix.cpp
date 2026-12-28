#include <fcntl.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <vector>

#include "platform/copy_chunks.hpp"
#include "platform/platform.hpp"
#include "platform/resource_path.hpp"

namespace markdow::platform {

namespace {

// Holds the descriptor for the session; reads with pread so concurrent readers need no seek state.
class PosixFileSource final : public ByteSource {
 public:
  PosixFileSource(int fd, uint64_t size) : fd_(fd), size_(size) {}
  ~PosixFileSource() override { ::close(fd_); }
  PosixFileSource(const PosixFileSource&) = delete;
  PosixFileSource& operator=(const PosixFileSource&) = delete;

  uint64_t size() const override { return size_; }
  bool read_at(uint64_t offset, std::span<char> out) const override {
    if (offset > size_ || out.size() > size_ - offset) return false;
    size_t done = 0;
    while (done < out.size()) {  // pread may return short counts
      const ssize_t n = ::pread(fd_, out.data() + done, out.size() - done, static_cast<off_t>(offset + done));
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) return false;  // error, or the file shrank (ADR-0003 §5 assumes it does not)
      done += static_cast<size_t>(n);
    }
    return true;
  }

 private:
  int fd_;
  uint64_t size_;
};

}  // namespace

std::shared_ptr<const ByteSource> open_file_source(const std::string& path) {
  const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return nullptr;
  struct stat st{};
  if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
    ::close(fd);
    return nullptr;
  }
  return std::make_shared<PosixFileSource>(fd, static_cast<uint64_t>(st.st_size));
}

std::shared_ptr<const ByteSource> open_document_resource(std::string_view document, std::string_view relative,
                                                         FileVersion* opened) {
  if (!document.starts_with('/')) return nullptr;
  auto path = detail::resource_path(document.substr(1), relative);
  if (path.empty()) return nullptr;

  constexpr int flags = O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK | O_NOCTTY;
  struct Descriptor {
    int fd;
    ~Descriptor() { if (fd >= 0) ::close(fd); }
  } current{::open("/", flags | O_DIRECTORY)};
  if (current.fd < 0) return nullptr;
  for (size_t start = 0;;) {
    auto slash = path.find('/', start);
    bool leaf = slash == path.npos;
    auto part = path.substr(start, slash - start);
    int next = ::openat(current.fd, part.c_str(), leaf ? flags : flags | O_DIRECTORY);
    if (next < 0) return nullptr;
    ::close(current.fd);
    current.fd = next;
    if (leaf) break;
    start = slash + 1;
  }
  struct stat st{};
  if (::fstat(current.fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_nlink != 1 || st.st_size < 0)
    return nullptr;
  auto result = std::make_shared<PosixFileSource>(current.fd, static_cast<uint64_t>(st.st_size));
  if (opened) {  // the same fields as file_version()
    const auto time = st.st_mtim;
    *opened = {FileState::Present, static_cast<uint64_t>(st.st_dev), static_cast<uint64_t>(st.st_ino),
               static_cast<uint64_t>(st.st_size),
               static_cast<uint64_t>(time.tv_sec) * 1000000000u + static_cast<uint64_t>(time.tv_nsec)};
  }
  current.fd = -1;
  return result;
}

std::shared_ptr<const ByteSource> temporary_copy(const ByteSource& source) {
  std::error_code ec;
  auto dir = std::filesystem::temp_directory_path(ec);
  if (ec) return nullptr;
  auto path = (dir / "markdow-source-XXXXXX").string();
  int fd = ::mkostemp(path.data(), O_CLOEXEC);
  if (fd < 0) return nullptr;
  auto result = std::make_shared<PosixFileSource>(fd, source.size());
  if (::unlink(path.c_str()) != 0) return nullptr;
  const auto write = [fd](std::span<const char> bytes) {
    while (!bytes.empty()) {
      const auto n = ::write(fd, bytes.data(), bytes.size());
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) return false;
      bytes = bytes.subspan(static_cast<size_t>(n));
    }
    return true;
  };
  if (!copy_chunks(source, write) || ::fdatasync(fd) != 0) return nullptr;
  return result;
}

bool write_file(const std::string& path, const std::string& bytes) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  return std::fclose(f) == 0 && ok;
}

namespace {
std::string errno_text(int e) { return std::strerror(e); }
std::filesystem::path parent_of(const std::filesystem::path& path) {
  return path.has_parent_path() ? path.parent_path() : ".";
}
}  // namespace

FileVersion file_version(const std::string& path) {
  if (path.empty() || path.find('\0') != std::string::npos) return {};
  struct stat st{};
  if (::stat(path.c_str(), &st) != 0) {
    // A dangling link occupies its directory entry even when stat reports ENOENT.
    if (errno != ENOENT) return {};
    if (::lstat(path.c_str(), &st) == 0 || errno != ENOENT) return {};
    const std::filesystem::path target(path);
    const auto name = target.filename();
    if (!name.empty() && name != "." && name != ".." &&
        ::stat(parent_of(target).c_str(), &st) == 0 && S_ISDIR(st.st_mode)) return {FileState::Missing};
    return {};
  }
  if (!S_ISREG(st.st_mode)) return {};
  const auto time = st.st_mtim;
  return {FileState::Present, static_cast<uint64_t>(st.st_dev), static_cast<uint64_t>(st.st_ino),
          static_cast<uint64_t>(st.st_size),
          static_cast<uint64_t>(time.tv_sec) * 1000000000u + static_cast<uint64_t>(time.tv_nsec)};
}

uint64_t extra_bytes(const std::string&) { return 0; }

SaveResult save_file(const std::string& requested, uint64_t size,
                     const std::function<bool(uint64_t, std::span<char>)>& read,
                     std::optional<FileVersion> expected, uint8_t, const std::function<bool(uint64_t)>&) {
  const auto changed = [&](const std::string& name) { return expected && !expected->matches(file_version(name)); };
  if (changed(requested)) return save_conflict();
  std::string path = requested;
  struct stat lst{};
  if (::lstat(path.c_str(), &lst) == 0 && S_ISLNK(lst.st_mode)) {  // S7: write through the link, keep the link
    if (char* real = ::realpath(path.c_str(), nullptr)) {
      path = real;
      std::free(real);
    } else if (expected) {
      return save_conflict();
    }
  }
  struct stat cur{};
  if (::stat(path.c_str(), &cur) == 0 && !S_ISREG(cur.st_mode)) return {SaveError::Replace, errno_text(EISDIR)};
  const std::filesystem::path target(path);
  // Keep cleanup anchored to the directory even if another process renames it.
  const auto parent = parent_of(target);
  struct Directory {
    int fd;
    ~Directory() { if (fd >= 0) ::close(fd); }
  } dir{::open(parent.c_str(), O_PATH | O_DIRECTORY | O_CLOEXEC)};
  if (dir.fd < 0) return {SaveError::CreateTemp, errno_text(errno)};
  std::vector<char> chunk(1u << 20);  // before there is a file that would be left
  // Unique temp name: a stale one from a crashed run (possibly with our pid) never blocks a save.
  static std::atomic<unsigned> counter{0};
  std::filesystem::path tmp;
  int fd = -1;
  for (int attempt = 0; attempt < 100 && fd < 0; ++attempt) {
    tmp = "." + target.filename().string() + "." + std::to_string(::getpid()) + "-" +
          std::to_string(counter++) + ".markdow-tmp";
    fd = ::openat(dir.fd, tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
    if (fd < 0 && errno != EEXIST) break;
  }
  if (fd < 0) return {SaveError::CreateTemp, errno_text(errno)};
  const auto fail = [&](SaveError e, int err) {
    ::close(fd);
    ::unlinkat(dir.fd, tmp.c_str(), 0);
    return SaveResult{e, errno_text(err)};
  };
  struct stat st{};
  if (::stat(path.c_str(), &st) == 0) ::fchmod(fd, st.st_mode & 07777);  // S5: keep the permission bits
  for (uint64_t off = 0; off < size;) {
    const size_t n = static_cast<size_t>(std::min<uint64_t>(chunk.size(), size - off));
    if (!read(off, std::span<char>(chunk.data(), n))) return fail(SaveError::Read, EIO);
    for (size_t done = 0; done < n;) {
      const ssize_t w = ::write(fd, chunk.data() + done, n - done);
      if (w < 0 && errno == EINTR) continue;
      if (w <= 0) return fail(SaveError::Write, w < 0 ? errno : ENOSPC);
      done += static_cast<size_t>(w);
    }
    off += n;
  }
  if (::fsync(fd) != 0) return fail(SaveError::Write, errno);
  if (::close(fd) != 0) {
    const int e = errno;
    ::unlinkat(dir.fd, tmp.c_str(), 0);
    return {SaveError::Write, errno_text(e)};
  }
  const auto entry_changed = [&] {
    struct stat held{}, current{};
    if (::fstat(dir.fd, &held) != 0 || ::stat(parent.c_str(), &current) != 0 ||
        held.st_dev != current.st_dev || held.st_ino != current.st_ino) return true;
    // stat follows links. A new symlink to the old inode would pass the version check
    // but renameat would destroy that link.
    if (::fstatat(dir.fd, target.filename().c_str(), &current, AT_SYMLINK_NOFOLLOW) != 0)
      return errno != ENOENT || expected->state != FileState::Missing;
    return !S_ISREG(current.st_mode);
  };
  if (expected && (entry_changed() || changed(requested) || (path != requested && changed(path)))) {
    ::unlinkat(dir.fd, tmp.c_str(), 0);
    return save_conflict();
  }
  if (expected && expected->state == FileState::Missing) {
    // link creates the name atomically without clobbering a racing creator.
    const int rc = ::linkat(dir.fd, tmp.c_str(), dir.fd, target.filename().c_str(), 0);
    const int e = errno;
    ::unlinkat(dir.fd, tmp.c_str(), 0);
    if (rc == 0) return {};
    if (e == EEXIST) return save_conflict();
    return {SaveError::Replace, errno_text(e)};
  }
  if (::renameat(dir.fd, tmp.c_str(), dir.fd, target.filename().c_str()) != 0) {
    const int e = errno;
    ::unlinkat(dir.fd, tmp.c_str(), 0);
    return {SaveError::Replace, errno_text(e)};
  }
  return {};
}

bool remove_file(const std::string& path) { return ::unlink(path.c_str()) == 0; }

bool make_dirs(const std::string& path) {
  std::error_code ec;
  std::filesystem::create_directories(path, ec);
  return !ec;
}

// Flushes the file and asks the kernel to evict its clean pages (no root needed).
bool drop_file_cache(const std::string& path) {
  const int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) return false;
  ::fdatasync(fd);
  const bool ok = ::posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED) == 0;
  ::close(fd);
  return ok;
}

MemoryStats memory_stats() {
  MemoryStats m;
  rusage ru{};
  if (::getrusage(RUSAGE_SELF, &ru) == 0 && ru.ru_maxrss > 0)
    m.peak_rss_kib = static_cast<uint64_t>(ru.ru_maxrss);  // KiB on Linux
  return m;
}

std::string os_name() {
  utsname u{};
  if (::uname(&u) != 0) return "posix";
  return std::string(u.sysname) + " " + u.release;
}

std::string cpu_name() {
  std::ifstream f("/proc/cpuinfo");
  for (std::string line; std::getline(f, line);) {
    if (line.rfind("model name", 0) == 0) {
      const auto colon = line.find(':');
      if (colon != std::string::npos) return line.substr(line.find_first_not_of(' ', colon + 1));
    }
  }
  return "unknown";
}

}  // namespace markdow::platform
