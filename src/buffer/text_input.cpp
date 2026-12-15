#include "buffer/text_input.hpp"

#include <algorithm>
#include <array>

#include "buffer/utf8.hpp"

namespace markdow {

TextInputResult inspect_text(const ByteSource& src) {
  using Error = TextInputError;
  std::array<char, 64u << 10> block;
  const uint64_t size = src.size();
  TextInputResult result;
  Utf8Validator utf8;
  uint64_t start = 0;
  bool seen_lf = false, previous_cr = false;
  for (uint64_t at = 0; at < size;) {
    const size_t n = std::min<uint64_t>(block.size(), size - at);
    if (!src.read_at(at, std::span(block).first(n))) return {Error::ReadFailed, at, result.utf8_bom};
    const std::string_view bytes(block.data(), n);
    if (at == 0) {
      // UTF-32 LE shares its first two bytes with UTF-16 LE.
      if (bytes.starts_with("\xFF\xFE") || bytes.starts_with("\xFE\xFF") ||
          bytes.starts_with(std::string_view("\0\0\xFE\xFF", 4)))
        return {Error::UnsupportedEncoding};
      result.utf8_bom = bytes.starts_with("\xEF\xBB\xBF");
    }
    for (size_t i = 0; i < n; ++i) {
      const unsigned char c = bytes[i];
      if (c == 0) return {Error::Binary, at + i, result.utf8_bom};
      if (utf8.complete()) start = at + i;
      if (!utf8.accept(c)) return {Error::InvalidUtf8, start, result.utf8_bom};
      if (!seen_lf) {
        if (c == '\n') {
          result.first_break_crlf = previous_cr;
          seen_lf = true;
        }
        previous_cr = c == '\r';
      }
    }
    at += n;
  }
  if (!utf8.complete()) return {Error::InvalidUtf8, start, result.utf8_bom};
  return result;
}

}  // namespace markdow
