#include "editor/text_stats.hpp"

#include <algorithm>
#include <vector>

namespace markdow {
namespace {
bool is_han(char32_t c) {
  return (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0xF900 && c <= 0xFAFF) ||
         (c >= 0x20000 && c <= 0x3FFFF) || c == 0x3007;
}
bool is_letter(char32_t c) {
  if (c < 0x80) return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
  return (c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7) || (c >= 0x1E00 && c <= 0x1EFF) || (c >= 0x250 && c <= 0x2AF) ||
         c == 0xAA || c == 0xBA || (c >= 0x2C60 && c <= 0x2C7F) || (c >= 0xA722 && c <= 0xA7FF && c != 0xA789 && c != 0xA78A) ||
         (c >= 0xFB00 && c <= 0xFB06) || (c >= 0xFF21 && c <= 0xFF3A) ||
         (c >= 0xFF41 && c <= 0xFF5A);
}
bool is_digit(char32_t c) { return (c >= '0' && c <= '9') || (c >= 0xFF10 && c <= 0xFF19); }
bool is_accent(char32_t c) { return c >= 0x300 && c <= 0x36F; }  // combining: belongs to the letter before it
}  // namespace

void TextCounter::feed(std::string_view bytes) {
  for (const char byte : bytes) {
    const auto b = static_cast<unsigned char>(byte);
    if (missing_) {
      code_ = code_ << 6 | (b & 0x3F);
      if (--missing_ == 0) add(code_);
    } else if (b < 0x80) {
      add(b);
    } else {
      missing_ = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : 1;
      code_ = b & (0x3F >> missing_);
    }
  }
}

void TextCounter::add(char32_t c) {
  if (c == '\n') {
    if (after_cr_) --stats_.chars, ++stats_.crlf;  // the CR was no character after all
    else ++stats_.lf;
  } else {
    ++stats_.chars;
  }
  after_cr_ = c == '\r';
  if (is_han(c)) ++stats_.han;

  const bool letter = is_letter(c);
  if (letter || is_digit(c)) {
    if (!in_word_) in_word_ = true, counted_ = false;
    if (letter && !counted_) ++stats_.words, counted_ = true;
    joiner_ = false;
  } else if (in_word_ && !joiner_ && (c == '\'' || c == 0x2019 || c == '-')) {
    joiner_ = true;
  } else if (!in_word_ || !is_accent(c)) {
    in_word_ = joiner_ = false;
  }
}

std::expected<TextStats, StatsError> count_text(const ByteSource& source, uint64_t content_start, const std::atomic_bool& stop) {
  TextCounter counter;
  std::vector<char> block(256u << 10);
  for (uint64_t at = content_start; at < source.size() || stop;) {
    if (stop) return std::unexpected(StatsError::Cancelled);
    const auto n = static_cast<size_t>(std::min<uint64_t>(block.size(), source.size() - at));
    if (!source.read_at(at, {block.data(), n})) return std::unexpected(stop ? StatsError::Cancelled : StatsError::ReadFailed);
    counter.feed({block.data(), n});
    at += n;
  }
  return counter.stats();
}

}  // namespace markdow
