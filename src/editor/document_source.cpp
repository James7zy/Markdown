#include "editor/document_source.hpp"

namespace markdow {

std::shared_ptr<const ByteSource> stable_copy(const ByteSource& live) {
  if (live.size() > (1u << 20)) return platform::temporary_copy(live);
  std::string bytes(static_cast<size_t>(live.size()), '\0');
  if (!live.read_at(0, bytes)) return {};
  return memory_source(std::move(bytes));
}

DocumentSource open_document_source(const std::string& path) {
  const auto start = platform::file_version(path);
  if (start.state != platform::FileState::Present) return {nullptr, {}, SourceError::Unavailable};
  const auto live = platform::open_file_source(path);
  if (!live) return {nullptr, {}, SourceError::Unavailable};
  if (live->size() != start.size) return {nullptr, {}, SourceError::Changed};

  auto stable = stable_copy(*live);
  if (!start.matches(platform::file_version(path))) return {nullptr, {}, SourceError::Changed};
  if (!stable) return {nullptr, {}, SourceError::CopyFailed};
  return {std::move(stable), start};
}

platform::FileVersion verified_version(const std::string& path, const TextBuffer& buffer) {
  return verified_version(path, buffer.size(), [&](uint64_t at, std::span<char> out) { return buffer.read_exact(at, out); });
}

platform::FileVersion verified_version(const std::string& path, uint64_t size, const std::function<bool(uint64_t, std::span<char>)>& read) {
  const auto version = platform::file_version(path);
  if (version.state != platform::FileState::Present || version.size != size) return {};
  const auto disk = platform::open_file_source(path);
  if (!disk || disk->size() != version.size) return {};
  const auto block = static_cast<size_t>(std::min<uint64_t>(version.size, 1u << 20));
  std::string actual(block, ' '), expected(block, ' ');
  for (uint64_t at = 0; at < version.size;) {
    const auto n = static_cast<size_t>(std::min<uint64_t>(block, version.size - at));
    actual.resize(n);
    expected.resize(n);
    if (!disk->read_at(at, actual) || !read(at, expected) || actual != expected) return {};
    at += n;
  }
  if (!version.matches(platform::file_version(path))) return {};
  return version;
}

}  // namespace markdow
