#pragma once
#include <functional>

#include "buffer/text_buffer.hpp"
#include "platform/platform.hpp"

namespace markdow {

enum class SourceError { None, Unavailable, Changed, CopyFailed };

struct DocumentSource {
  std::shared_ptr<const ByteSource> source;
  platform::FileVersion version;
  SourceError error = SourceError::None;
};

// Copy consecutive chunks to a private backing store. The caller verifies the path version.
std::shared_ptr<const ByteSource> stable_copy(const ByteSource& live);

DocumentSource open_document_source(const std::string& path);

// Return a usable save point only if the entire on-disk document matches this buffer.
platform::FileVersion verified_version(const std::string& path, const TextBuffer& buffer);
platform::FileVersion verified_version(const std::string& path, uint64_t size, const std::function<bool(uint64_t, std::span<char>)>& read);

}  // namespace markdow
