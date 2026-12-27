#include "editor/graphemes.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace markdow {
namespace {

enum class Kind : uint8_t { Other, Cr, Lf, Control, Extend, Prepend, SpacingMark, L, V, T, Lv, Lvt, Regional, Zwj, Picture };
struct Range { uint32_t first, last; Kind kind; };
constexpr Range kRanges[] = {
#include "editor/grapheme_table.inc"
};

Kind kind_of(uint32_t c) {
  if (c < 0x80) return c == '\r' ? Kind::Cr : c == '\n' ? Kind::Lf : c < 0x20 || c == 0x7F ? Kind::Control : Kind::Other;
  if (c >= 0xAC00 && c <= 0xD7A3) return (c - 0xAC00) % 28 ? Kind::Lvt : Kind::Lv;
  const auto it = std::upper_bound(std::begin(kRanges), std::end(kRanges), c, [](uint32_t at, const Range& r) { return at < r.first; });
  return it != std::begin(kRanges) && c <= std::prev(it)->last ? std::prev(it)->kind : Kind::Other;
}

// Indic consonants that a virama joins, as rule GB9c of Unicode 15.1 and later: the blocks of these six scripts have the same
// layout. Any mark but U+200C may stand between them.
bool virama(uint32_t c) { return c == 0x94D || c == 0x9CD || c == 0xACD || c == 0xB4D || c == 0xC4D || c == 0xD4D; }
bool consonant(uint32_t c) {
  if (c < 0x900 || c >= 0xD80) return false;
  const uint32_t block = c & ~0x7Fu, at = c & 0x7Fu;
  switch (block) {
    case 0x900: return (at >= 0x15 && at <= 0x39) || (at >= 0x58 && at <= 0x5F) || at >= 0x78;
    case 0x980: return (at >= 0x15 && at <= 0x39) || at == 0x5C || at == 0x5D || at == 0x5F || at == 0x70 || at == 0x71;
    case 0xA80: return (at >= 0x15 && at <= 0x39) || at == 0x79;
    case 0xB00: return (at >= 0x15 && at <= 0x39) || at == 0x5C || at == 0x5D || at == 0x5F || at == 0x71;
    case 0xC00: return (at >= 0x15 && at <= 0x39) || (at >= 0x58 && at <= 0x5A);
    case 0xD00: return at >= 0x15 && at <= 0x3A;
    default: return false;
  }
}

struct Char { uint32_t c; size_t size; };
Char decode(std::string_view s) {  // valid UTF-8, or one byte at a time
  const auto b = [&](size_t i) { return static_cast<uint8_t>(s[i]); };
  const size_t n = b(0) < 0xC0 ? 1 : b(0) < 0xE0 ? 2 : b(0) < 0xF0 ? 3 : 4;
  if (n == 1 || n > s.size()) return {b(0) < 0x80 ? b(0) : 0xFFFDu, 1};
  uint32_t c = b(0) & (0xFFu >> (n + 1));
  for (size_t i = 1; i < n; ++i) {
    if ((b(i) & 0xC0) != 0x80) return {0xFFFD, 1};
    c = c << 6 | (b(i) & 0x3Fu);
  }
  return {c, n};
}

}  // namespace

size_t grapheme_end(std::string_view text) {
  if (text.empty()) return 0;
  const Char first = decode(text);
  size_t at = first.size;
  Kind before = kind_of(first.c);
  bool picture = before == Kind::Picture, joined = false;      // a picture and marks so far; then a joiner
  bool letter = consonant(first.c), linked = false;            // a consonant and marks so far; with a virama among them
  bool half_flag = before == Kind::Regional;
  while (at < text.size()) {
    const Char next = decode(text.substr(at));
    const Kind kind = kind_of(next.c);
    if (before == Kind::Cr && kind == Kind::Lf) return at + next.size;
    if (before == Kind::Cr || before == Kind::Lf || before == Kind::Control || kind == Kind::Cr || kind == Kind::Lf || kind == Kind::Control) break;
    const bool hangul = (before == Kind::L && (kind == Kind::L || kind == Kind::V || kind == Kind::Lv || kind == Kind::Lvt)) ||
                        ((before == Kind::Lv || before == Kind::V) && (kind == Kind::V || kind == Kind::T)) ||
                        ((before == Kind::Lvt || before == Kind::T) && kind == Kind::T);
    const bool mark = kind == Kind::Extend || kind == Kind::Zwj;
    const bool conjunct = linked && consonant(next.c);
    const bool flag = half_flag && kind == Kind::Regional;
    if (!hangul && !mark && kind != Kind::SpacingMark && before != Kind::Prepend && !(joined && kind == Kind::Picture) && !conjunct && !flag) break;
    joined = picture && kind == Kind::Zwj;
    picture = kind == Kind::Picture || (picture && kind == Kind::Extend);
    linked = letter && mark && next.c != 0x200C && (linked || virama(next.c));
    letter = consonant(next.c) || (letter && mark && next.c != 0x200C);
    half_flag = kind == Kind::Regional && !flag;
    before = kind;
    at += next.size;
  }
  return at;
}

size_t last_grapheme(std::string_view text) {
  size_t start = 0;
  for (size_t at = 0; at < text.size(); at += grapheme_end(text.substr(at))) start = at;
  return start;
}

bool deleted_whole(std::string_view cluster) {
  if (cluster.empty()) return false;
  const Kind first = kind_of(decode(cluster).c);
  if (first == Kind::Picture || first == Kind::Regional || first == Kind::Cr) return true;
  return cluster.find("\xE2\x83\xA3") != cluster.npos || cluster.find("\xEF\xB8\x8F") != cluster.npos;  // a keycap, or shown as emoji
}

}  // namespace markdow
