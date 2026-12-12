#include "editor/line_text.hpp"

#include <algorithm>

namespace markdow {

namespace {

// Decodes one strict UTF-8 scalar at s[i]; returns its length, or 0 if invalid.
size_t decode_one(std::string_view s, size_t i, uint32_t* cp) {
  const auto b = [&](size_t k) { return static_cast<unsigned char>(s[i + k]); };
  const unsigned char c = b(0);
  if (c < 0x80) {
    *cp = c;
    return 1;
  }
  size_t len;
  uint32_t v;
  unsigned char lo = 0x80, hi = 0xBF;
  if (c >= 0xC2 && c <= 0xDF) {
    len = 2;
    v = c & 0x1F;
  } else if (c >= 0xE0 && c <= 0xEF) {
    len = 3;
    v = c & 0x0F;
    if (c == 0xE0) lo = 0xA0;
    if (c == 0xED) hi = 0x9F;
  } else if (c >= 0xF0 && c <= 0xF4) {
    len = 4;
    v = c & 0x07;
    if (c == 0xF0) lo = 0x90;
    if (c == 0xF4) hi = 0x8F;
  } else {
    return 0;
  }
  if (s.size() - i < len || b(1) < lo || b(1) > hi) return 0;
  for (size_t k = 1; k < len; ++k) {
    if ((b(k) & 0xC0) != 0x80) return 0;
    v = (v << 6) | (b(k) & 0x3F);
  }
  *cp = v;
  return len;
}

}  // namespace

uint32_t LineText::unit_of(uint64_t byte) const {
  const auto it = std::lower_bound(byte_at.begin(), byte_at.end(), byte);
  return static_cast<uint32_t>(it - byte_at.begin());
}

LineText decode_line(std::string_view s) {
  LineText t;
  t.text.reserve(s.size());
  t.byte_at.reserve(s.size() + 1);
  for (size_t i = 0; i < s.size();) {
    uint32_t cp = 0;
    size_t len = decode_one(s, i, &cp);
    if (len == 0) {
      cp = 0xFFFD;
      len = 1;
    }
    if (cp >= 0x10000) {
      t.text.push_back(static_cast<char16_t>(0xD800 + ((cp - 0x10000) >> 10)));
      t.byte_at.push_back(static_cast<uint32_t>(i));
      t.text.push_back(static_cast<char16_t>(0xDC00 + ((cp - 0x10000) & 0x3FF)));
      t.byte_at.push_back(static_cast<uint32_t>(i));  // the low surrogate shares the character's start
    } else {
      t.text.push_back(static_cast<char16_t>(cp));
      t.byte_at.push_back(static_cast<uint32_t>(i));
    }
    i += len;
  }
  t.byte_at.push_back(static_cast<uint32_t>(s.size()));
  return t;
}

std::string encode_utf8(std::u16string_view w) {
  std::string out;
  out.reserve(w.size() * 3);
  for (size_t i = 0; i < w.size(); ++i) {
    uint32_t cp = w[i];
    if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < w.size() && w[i + 1] >= 0xDC00 && w[i + 1] <= 0xDFFF) {
      cp = 0x10000 + ((cp - 0xD800) << 10) + (w[i + 1] - 0xDC00);
      ++i;
    } else if (cp >= 0xD800 && cp <= 0xDFFF) {
      cp = 0xFFFD;
    }
    if (cp < 0x80) {
      out += static_cast<char>(cp);
    } else if (cp < 0x800) {
      out += static_cast<char>(0xC0 | (cp >> 6));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
      out += static_cast<char>(0xE0 | (cp >> 12));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (cp >> 18));
      out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (cp & 0x3F));
    }
  }
  return out;
}

}  // namespace markdow
