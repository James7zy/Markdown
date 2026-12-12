// L1 platform interface (ADR-0002). Backends: posix (now), win32 (S-002).
#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "buffer/byte_source.hpp"

namespace markdow::platform {

// Opens path and holds the handle until the source is destroyed (ADR-0003 §1); nullptr on failure.
std::shared_ptr<const ByteSource> open_file_source(const std::string& path);
std::optional<std::string> read_file(const std::string& path);
bool write_file(const std::string& path, const std::string& bytes);
bool make_dirs(const std::string& path);
// Evicts the file's pages from the OS cache so the next read is cold. Returns false if unsupported.
bool drop_file_cache(const std::string& path);
uint64_t peak_rss_kib();
std::string os_name();
std::string cpu_name();

}  // namespace markdow::platform
