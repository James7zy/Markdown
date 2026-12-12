#include <fcntl.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <fstream>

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

SaveResult save_file(const std::string&, uint64_t, const std::function<bool(uint64_t, std::span<char>)>&) {
  return {SaveError::Write, "not implemented"};  // RED stub (MKD-44 part 1)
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
