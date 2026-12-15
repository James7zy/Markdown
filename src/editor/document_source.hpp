#pragma once

#include "platform/platform.hpp"

namespace markdow {

enum class SourceError { None, Unavailable, Changed, CopyFailed };

struct DocumentSource {
  std::shared_ptr<const ByteSource> source;
  platform::FileVersion version;
  SourceError error = SourceError::None;
};

DocumentSource open_document_source(const std::string& path);

}  // namespace markdow
