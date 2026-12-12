// L1 Windows backend (ADR-0002). Stub until the MKD-47 GREEN commit.
#include "platform/platform.hpp"

namespace markdow::platform {

std::shared_ptr<const ByteSource> open_file_source(const std::string&) { return nullptr; }
bool write_file(const std::string&, const std::string&) { return false; }
bool make_dirs(const std::string&) { return false; }
bool drop_file_cache(const std::string&) { return false; }
MemoryStats memory_stats() { return {}; }
std::string os_name() { return {}; }
std::string cpu_name() { return {}; }

}  // namespace markdow::platform
