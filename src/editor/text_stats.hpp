#pragma once
// Document statistics (MKD-77). The rules are in docs/specs/mkd-77-statistics.md.
#include <atomic>
#include <cstdint>
#include <expected>
#include <string_view>

#include "buffer/byte_source.hpp"

namespace markdow {

struct TextStats {
  uint64_t han = 0, words = 0;
  uint64_t chars = 0;  // code points without line breaks
  uint64_t crlf = 0, lf = 0;
  bool operator==(const TextStats&) const = default;
};

// Takes valid UTF-8 in pieces of any size, also cut inside a character or CRLF.
class TextCounter {
 public:
  void feed(std::string_view bytes);
  const TextStats& stats() const { return stats_; }

 private:
  void add(char32_t c);

  TextStats stats_;
  char32_t code_ = 0;
  int missing_ = 0;  // bytes of the current character
  bool after_cr_ = false;
  bool in_word_ = false, counted_ = false, joiner_ = false;  // counted once it has a letter
};

enum class StatsError { Cancelled, ReadFailed };
std::expected<TextStats, StatsError> count_text(const ByteSource& source, uint64_t content_start, const std::atomic_bool& stop);

}  // namespace markdow
