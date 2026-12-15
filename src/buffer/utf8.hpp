#pragma once
#include <cstdint>
#include <string_view>

namespace markdow {

// Offset is a character boundary iff it is the end or does not point at a continuation byte.
inline bool is_char_boundary(std::string_view bytes, uint64_t offset) {
  if (offset >= bytes.size()) return offset == bytes.size();
  return (static_cast<unsigned char>(bytes[offset]) & 0xC0) != 0x80;
}

// Strict UTF-8, retaining only continuation constraints across input blocks.
class Utf8Validator {
 public:
  bool complete() const { return remaining_ == 0; }

  bool accept(unsigned char c) {
    if (remaining_ != 0) {
      if (c < lo_ || c > hi_) return false;
      --remaining_;
      lo_ = 0x80;
      hi_ = 0xBF;
      return true;
    }
    if (c < 0x80) return true;
    if (c < 0xC2 || c > 0xF4) return false;
    remaining_ = c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
    if (c == 0xE0) lo_ = 0xA0;  // overlong
    if (c == 0xED) hi_ = 0x9F;  // surrogate
    if (c == 0xF0) lo_ = 0x90;  // overlong
    if (c == 0xF4) hi_ = 0x8F;  // U+10FFFF
    return true;
  }

 private:
  unsigned char remaining_ = 0, lo_ = 0x80, hi_ = 0xBF;
};

inline bool is_valid_utf8(std::string_view bytes) {
  Utf8Validator validator;
  for (unsigned char c : bytes)
    if (!validator.accept(c)) return false;
  return validator.complete();
}

}  // namespace markdow
