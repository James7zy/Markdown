#pragma once
#include <cstdint>
#include <string_view>

namespace markdow {

// Offset is a character boundary iff it is the end or does not point at a continuation byte.
inline bool is_char_boundary(std::string_view bytes, uint64_t offset) {
  if (offset >= bytes.size()) return offset == bytes.size();
  return (static_cast<unsigned char>(bytes[offset]) & 0xC0) != 0x80;
}

// Strict UTF-8: no overlongs, no surrogates, max U+10FFFF.
inline bool is_valid_utf8(std::string_view bytes) {
  const auto* p = reinterpret_cast<const unsigned char*>(bytes.data());
  const size_t n = bytes.size();
  size_t i = 0;
  while (i < n) {
    const unsigned char c = p[i];
    if (c < 0x80) { ++i; continue; }
    size_t len;
    unsigned char lo = 0x80, hi = 0xBF;  // allowed range of the second byte
    if (c >= 0xC2 && c <= 0xDF) { len = 2; }
    else if (c >= 0xE0 && c <= 0xEF) {
      len = 3;
      if (c == 0xE0) lo = 0xA0;        // no overlongs
      if (c == 0xED) hi = 0x9F;        // no surrogates
    } else if (c >= 0xF0 && c <= 0xF4) {
      len = 4;
      if (c == 0xF0) lo = 0x90;        // no overlongs
      if (c == 0xF4) hi = 0x8F;        // max U+10FFFF
    } else {
      return false;                    // continuation, C0/C1, F5..FF
    }
    if (n - i < len) return false;
    if (p[i + 1] < lo || p[i + 1] > hi) return false;
    for (size_t k = 2; k < len; ++k)
      if ((p[i + k] & 0xC0) != 0x80) return false;
    i += len;
  }
  return true;
}

}  // namespace markdow
