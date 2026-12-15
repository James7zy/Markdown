#include "buffer/text_input.hpp"

#include <algorithm>
#include <array>

namespace markdow {

TextInputResult TextInspector::accept(std::string_view bytes, bool last) {
  using Error = TextInputError;
  if (offset_ == 0) {
    // UTF-32 LE shares its first two bytes with UTF-16 LE.
    if (bytes.starts_with("\xFF\xFE") || bytes.starts_with("\xFE\xFF") ||
        bytes.starts_with(std::string_view("\0\0\xFE\xFF", 4)))
      return {Error::UnsupportedEncoding};
    result_.utf8_bom = bytes.starts_with("\xEF\xBB\xBF");
  }
  for (unsigned char c : bytes) {
    if (c == 0) return {Error::Binary, offset_, result_.utf8_bom};
    if (utf8_.complete()) start_ = offset_;
    if (!utf8_.accept(c)) return {Error::InvalidUtf8, start_, result_.utf8_bom};
    if (!seen_lf_) {
      if (c == '\n') {
        result_.first_break_crlf = previous_cr_;
        seen_lf_ = true;
      }
      previous_cr_ = c == '\r';
    }
    ++offset_;
  }
  if (last && !utf8_.complete()) return {Error::InvalidUtf8, start_, result_.utf8_bom};
  return result_;
}

TextInputResult inspect_text(const ByteSource& src) {
  std::array<char, 64u << 10> block;
  const uint64_t size = src.size();
  TextInspector inspector;
  TextInputResult result;
  for (uint64_t at = 0; at < size;) {
    const size_t n = std::min<uint64_t>(block.size(), size - at);
    if (!src.read_at(at, std::span(block).first(n))) return {TextInputError::ReadFailed, at, result.utf8_bom};
    at += n;
    result = inspector.accept({block.data(), n}, at == size);
    if (result.error != TextInputError::None) break;
  }
  return result;
}

}  // namespace markdow
