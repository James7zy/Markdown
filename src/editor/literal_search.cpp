#include "editor/literal_search.hpp"

namespace markdow {
FindResult find_literal(const ByteSource&, FindOrigin, std::string_view, bool, bool, const std::atomic_bool&) {
  return {FindState::Invalid};
}
}  // namespace markdow
