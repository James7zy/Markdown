#pragma once
#include <atomic>
#include <string_view>
#include <vector>

#include "buffer/byte_source.hpp"

namespace markdow {
enum class FindState { Found, NotFound, Invalid, ReadFailed, Cancelled, SelectionChanged, BudgetExceeded };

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
// All hits are non-overlapping, in ascending order. Failure never returns partial results.
FindState find_all_literals(const ByteSource& source, uint64_t content_start, std::string_view needle,
                            bool match_case, const std::atomic_bool& stop, std::vector<uint64_t>& hits);
}  // namespace markdow
