#pragma once
#include <atomic>
#include <string_view>

#include "buffer/byte_source.hpp"

namespace markdow {
enum class FindState { Found, NotFound, Invalid, ReadFailed, Cancelled, SelectionChanged };

struct FindOrigin {
  uint64_t content_start, anchor, caret;
};

struct FindResult {
  FindState state;
  uint64_t offset = 0;  // start byte, only valid when Found
};

// The source must be stable, valid UTF-8. Only ASCII case folding is supported.
FindResult find_literal(const ByteSource& source, FindOrigin origin, std::string_view needle,
                        bool match_case, bool forward, const std::atomic_bool& stop);
}  // namespace markdow
