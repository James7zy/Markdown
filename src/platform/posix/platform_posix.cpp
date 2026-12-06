#include <cstdio>
#include <filesystem>

#include "platform/platform.hpp"

namespace markdow::platform {

std::optional<std::string> read_file(const std::string& path) {
  std::FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) return std::nullopt;
  std::string out;
  if (std::fseek(f, 0, SEEK_END) == 0) {
    const long n = std::ftell(f);
    if (n > 0) out.resize(static_cast<size_t>(n));
    std::rewind(f);
  }
  const size_t got = out.empty() ? 0 : std::fread(out.data(), 1, out.size(), f);
  const bool ok = got == out.size() && !std::ferror(f);
  std::fclose(f);
  if (!ok) return std::nullopt;
  return out;
}

bool write_file(const std::string& path, const std::string& bytes) {
  std::FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return false;
  const bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
  return std::fclose(f) == 0 && ok;
}

bool make_dirs(const std::string& path) {
  std::error_code ec;
  std::filesystem::create_directories(path, ec);
  return !ec;
}

// Task 6.
bool drop_file_cache(const std::string&) { return false; }
uint64_t peak_rss_kib() { return 0; }
std::string os_name() { return {}; }
std::string cpu_name() { return {}; }

}  // namespace markdow::platform
