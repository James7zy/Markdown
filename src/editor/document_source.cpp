#include "editor/document_source.hpp"

namespace markdow {

DocumentSource open_document_source(const std::string& path) {
  return {platform::open_file_source(path), platform::file_version(path)};
}

}  // namespace markdow
