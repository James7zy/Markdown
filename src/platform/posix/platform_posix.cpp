#include "platform/platform.hpp"

namespace markdow::platform {

// RED stubs.
std::optional<std::string> read_file(const std::string&) { return std::nullopt; }
bool write_file(const std::string&, const std::string&) { return false; }
bool make_dirs(const std::string&) { return false; }
bool drop_file_cache(const std::string&) { return false; }
uint64_t peak_rss_kib() { return 0; }
std::string os_name() { return {}; }
std::string cpu_name() { return {}; }

}  // namespace markdow::platform
