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

#include "platform/platform.hpp"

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

bool write_file(const std::string& path, const std::string& bytes) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  return std::fclose(f) == 0 && ok;
}

namespace {
std::string errno_text(int e) { return std::strerror(e); }
}  // namespace

FileVersion file_version(const std::string& path) {
  if (path.empty() || path.find('\0') != std::string::npos) return {};
  struct stat st{};
  if (::stat(path.c_str(), &st) != 0) {
    // A dangling link occupies its directory entry even when stat reports ENOENT.
    if (errno == ENOENT && ::lstat(path.c_str(), &st) != 0 && errno == ENOENT)
      return {FileState::Missing};
    return {};
  }
  if (!S_ISREG(st.st_mode)) return {};
  const auto time = st.st_mtim;
  return {FileState::Present, static_cast<uint64_t>(st.st_dev), static_cast<uint64_t>(st.st_ino),
          static_cast<uint64_t>(st.st_size),
          static_cast<uint64_t>(time.tv_sec) * 1000000000u + static_cast<uint64_t>(time.tv_nsec)};
}

SaveResult save_file(const std::string& requested, uint64_t size,
                     const std::function<bool(uint64_t, std::span<char>)>& read,
                     std::optional<FileVersion> expected) {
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
  // Unique temp name: a stale one from a crashed run (possibly with our pid) never blocks a save.
  static std::atomic<unsigned> counter{0};
  std::filesystem::path tmp;
  int fd = -1;
  for (int attempt = 0; attempt < 100 && fd < 0; ++attempt) {
    tmp = target.parent_path() / ("." + target.filename().string() + "." + std::to_string(::getpid()) + "-" +
                                  std::to_string(counter++) + ".markdow-tmp");
    fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0666);
    if (fd < 0 && errno != EEXIST) break;
  }
  if (fd < 0) return {SaveError::CreateTemp, errno_text(errno)};
  const auto fail = [&](SaveError e, int err) {
    ::close(fd);
    ::unlink(tmp.c_str());
    return SaveResult{e, errno_text(err)};
  };
  struct stat st{};
  if (::stat(path.c_str(), &st) == 0) ::fchmod(fd, st.st_mode & 07777);  // S5: keep the permission bits
  std::vector<char> chunk(1u << 20);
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
    ::unlink(tmp.c_str());
    return {SaveError::Write, errno_text(e)};
  }
  if (changed(requested) || (path != requested && changed(path))) {
    ::unlink(tmp.c_str());
    return save_conflict();
  }
  if (expected && expected->state == FileState::Missing) {
    // link creates the name atomically without clobbering a racing creator.
    const int rc = ::link(tmp.c_str(), path.c_str());
    const int e = errno;
    ::unlink(tmp.c_str());
    if (rc == 0) return {};
    if (e == EEXIST) return save_conflict();
    return {SaveError::Replace, errno_text(e)};
  }
  if (::rename(tmp.c_str(), path.c_str()) != 0) {  // atomic; open descriptors keep the old inode
    const int e = errno;
    ::unlink(tmp.c_str());
    return {SaveError::Replace, errno_text(e)};
  }
  return {};
}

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
