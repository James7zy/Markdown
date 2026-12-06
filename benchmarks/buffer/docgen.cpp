#include "buffer/docgen.hpp"

#include <algorithm>
#include <array>
#include <string_view>

#include "buffer/rng.hpp"
#include "buffer/utf8.hpp"

namespace markdow::bench {
namespace {

constexpr std::array<std::string_view, 12> kAscii = {
    "the", "buffer", "piece", "rope", "markdown", "editor",
    "latency", "line", "cache", "index", "undo", "scroll"};
constexpr std::array<std::string_view, 10> kCjk = {
    "文本", "缓冲区", "编辑器", "性能", "超大文件", "中文输入", "段落", "测试", "撤销", "光标"};
constexpr std::array<std::string_view, 5> kEmoji = {"😀", "🚀", "✅", "🧪", "📄"};

template <size_t N>
std::string_view pick(SplitMix64& r, const std::array<std::string_view, N>& a) {
  return a[r.below(N)];
}

std::string_view word(SplitMix64& r) {
  const uint64_t p = r.below(100);
  if (p < 60) return pick(r, kAscii);
  if (p < 90) return pick(r, kCjk);
  return pick(r, kEmoji);
}

void sentence(SplitMix64& r, std::string& out, uint64_t words) {
  for (uint64_t i = 0; i < words; ++i) {
    if (i) out += ' ';
    out += word(r);
  }
  out += r.below(2) ? "." : "。";
}

void block(SplitMix64& r, std::string& out) {
  const uint64_t p = r.below(100);
  if (p < 10) {  // heading
    out.append(1 + r.below(3), '#');
    out += ' ';
    sentence(r, out, 4);
    out += "\n\n";
  } else if (p < 45) {  // paragraph
    for (uint64_t i = 0, n = 1 + r.below(4); i < n; ++i) {
      sentence(r, out, 8 + r.below(9));
      out += '\n';
    }
    out += '\n';
  } else if (p < 57) {  // CRLF paragraph
    for (uint64_t i = 0, n = 1 + r.below(4); i < n; ++i) {
      sentence(r, out, 8 + r.below(9));
      out += "\r\n";
    }
    out += "\r\n";
  } else if (p < 69) {  // fenced code block
    out += "```cpp\n";
    for (uint64_t i = 0, n = 2 + r.below(7); i < n; ++i) {
      out += "int x" + std::to_string(i) + " = " + std::to_string(r.below(1000)) + ";  // ";
      out += word(r);
      out += '\n';
    }
    out += "```\n\n";
  } else if (p < 81) {  // nested list
    for (uint64_t i = 0, n = 2 + r.below(5); i < n; ++i) {
      out += r.below(3) == 0 ? "  - " : "- ";
      sentence(r, out, 3 + r.below(6));
      out += '\n';
    }
    out += '\n';
  } else if (p < 91) {  // table
    out += "| a | b | c |\n|---|---|---|\n";
    for (uint64_t i = 0, n = 2 + r.below(4); i < n; ++i) {
      out += "| ";
      out += word(r);
      out += " | ";
      out += word(r);
      out += " | ";
      out += word(r);
      out += " |\n";
    }
    out += '\n';
  } else {  // blockquote
    out += "> ";
    sentence(r, out, 6 + r.below(6));
    out += "\n\n";
  }
}

void long_line(SplitMix64& r, std::string& out, uint64_t len) {
  const uint64_t target = out.size() + len;
  while (out.size() < target) {
    out += word(r);
    out += ' ';
  }
  out += '\n';
}

}  // namespace

std::string generate_document(uint64_t size, uint64_t seed) {
  SplitMix64 r(seed ^ 0x6d61726b646f77ull);  // "markdow"
  const uint64_t long_len = std::min<uint64_t>(size / 8, 8ull << 20);
  std::string out;
  out.reserve(size + 4096);
  bool long_done = false;
  while (out.size() < size) {
    if (!long_done && out.size() >= size / 3) {
      long_line(r, out, long_len);
      long_done = true;
    }
    block(r, out);
  }
  // Exact size, cut on a character boundary, ASCII padding.
  uint64_t cut = size;
  while (cut > 0 && !is_char_boundary(out, cut)) --cut;
  out.resize(cut);
  out.append(size - cut, 'x');
  if (!out.empty() && out.back() == '\n') out.back() = 'x';  // EOF without newline
  return out;
}

}  // namespace markdow::bench
