// All file fixtures in this test process share one exclusively created directory.
#pragma once
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <string>

namespace mt {

class TestDirectory {
 public:
  const std::filesystem::path& root() {
    if (!path_.empty()) return path_;
    const auto parent = std::filesystem::absolute(std::filesystem::temp_directory_path());
    auto id = static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    for (;;) {
      auto path = parent / ("mkd-" + std::to_string(id++));
      if (!std::filesystem::create_directory(path)) continue;  // already owned by another process
      path_.swap(path);
      return path_;
    }
  }

  bool cleanup() {
    if (path_.empty()) return true;
    std::error_code ec;
    std::filesystem::remove_all(path_, ec);
    path_.clear();
    if (ec) std::fprintf(stderr, "test directory cleanup failed: %s\n", ec.message().c_str());
    return !ec;
  }

  ~TestDirectory() { cleanup(); }
  TestDirectory() = default;
  TestDirectory(const TestDirectory&) = delete;
  TestDirectory& operator=(const TestDirectory&) = delete;

 private:
  std::filesystem::path path_;
};

inline TestDirectory fixtures;

}  // namespace mt
