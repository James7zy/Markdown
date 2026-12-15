#include "editor/document_source.hpp"

namespace markdow {

DocumentSource open_document_source(const std::string& path) {
  const auto start = platform::file_version(path);
  if (start.state != platform::FileState::Present) return {nullptr, {}, SourceError::Unavailable};
  const auto live = platform::open_file_source(path);
  if (!live) return {nullptr, {}, SourceError::Unavailable};
  if (live->size() != start.size) return {nullptr, {}, SourceError::Changed};

  std::shared_ptr<const ByteSource> stable;
  if (start.size <= (1u << 20)) {
    std::string bytes(static_cast<size_t>(start.size), '\0');
    if (live->read_at(0, bytes)) stable = memory_source(std::move(bytes));
  } else {
    stable = platform::temporary_copy(*live);
  }
  if (!start.matches(platform::file_version(path))) return {nullptr, {}, SourceError::Changed};
  if (!stable) return {nullptr, {}, SourceError::CopyFailed};
  return {std::move(stable), start};
}

platform::FileVersion verified_version(const std::string& path, const TextBuffer&) {
  return platform::file_version(path);
}

}  // namespace markdow
