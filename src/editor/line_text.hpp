// UTF-8 line bytes <-> UTF-16 display text with an exact offset map (ADR-0005 §5). L3, OS-neutral.
// Invalid bytes become U+FFFD one byte at a time, so every byte offset maps to a display position.
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace markdow {

struct LineText {
  std::u16string text;               // what the view draws
  std::vector<uint32_t> byte_at;     // byte_at[i] = byte offset (in the line) of UTF-16 unit i; size text.size() + 1
  // UTF-16 index of the unit that starts at byte offset b (or the next one after it).
  uint32_t unit_of(uint64_t byte) const;
};

LineText decode_line(std::string_view utf8);
std::string encode_utf8(std::u16string_view utf16);  // lone surrogates become U+FFFD

}  // namespace markdow
