#pragma once
#include <algorithm>
#include <optional>
#include "markdown/parser.hpp"

namespace markdow::md::detail {
inline bool space(char c) { return c == ' ' || c == '\t'; }
inline bool digit(char c) { return c >= '0' && c <= '9'; }
inline bool punctuation(unsigned char c) {
  return (c >= 33 && c <= 47) || (c >= 58 && c <= 64) || (c >= 91 && c <= 96) || (c >= 123 && c <= 126);
}

struct Marker {
  char delimiter;
  uint32_t start, body;
};
struct Link {
  Span label, target;
  uint32_t end;
};

class Parser {
 public:
  Parser(Document& doc, const std::atomic_bool& stop, Limits limits)
      : nodes(doc.nodes), s(doc.bytes), stop(stop), limits(limits) {}
  void run(uint32_t start);

 private:
  std::vector<Node>& nodes;
  std::string_view s;
  const std::atomic_bool& stop;
  Limits limits;
  std::vector<Span> lines;  // Container prefixes are consumed in place after recording their original range.
  void spend(uint64_t n = 1) {
    if (stop.load(std::memory_order_relaxed)) throw Error::Cancelled;
    if (n > limits.work) throw Error::Limit;
    limits.work -= n;
  }
  void enter(uint32_t depth) {
    spend();
    if (depth > std::min(limits.depth, 32u)) throw Error::Limit;
  }
  uint32_t add(Kind kind, Span source, Span content, uint32_t value = 0, Span target = {}) {
    spend();
    if (nodes.size() >= std::min(limits.nodes, 1u << 18)) throw Error::Limit;
    auto i = static_cast<uint32_t>(nodes.size());
    nodes.push_back({kind, source, content, target, i + 1, value});
    return i;
  }
  void close(uint32_t i) { nodes[i].next = static_cast<uint32_t>(nodes.size()); }
  Span trim(Span r) {
    while (r.begin < r.end && space(s[r.begin])) {
      spend();
      ++r.begin;
    }
    while (r.end > r.begin && space(s[r.end - 1])) {
      spend();
      --r.end;
    }
    return r;
  }
  uint32_t after(uint32_t p, uint32_t end, char c) {
    while (p < end && s[p] == c) {
      spend();
      ++p;
    }
    return p;
  }
  uint32_t skip_space(uint32_t p, uint32_t end) {
    while (p < end && space(s[p])) {
      spend();
      ++p;
    }
    return p;
  }
  bool starts(uint32_t p, uint32_t end, std::string_view token) const {
    return end - p >= token.size() && s.substr(p, token.size()) == token;
  }
  bool blank(Span r) { return skip_space(r.begin, r.end) == r.end; }
  bool rule(Span r);
  uint32_t heading(Span r);
  uint32_t fence(Span r);
  std::optional<Marker> marker(Span r);
  bool interrupt(Span line, bool paragraph);
  void blocks(uint32_t i, uint32_t end, uint32_t depth);
  uint32_t list(uint32_t i, uint32_t end, Marker first, uint32_t depth);
  uint32_t paragraph(uint32_t i, uint32_t end, uint32_t depth);
  uint32_t code(uint32_t i, uint32_t end, uint32_t fence_size);
  std::vector<Span> cells(Span line);
  uint32_t table(uint32_t i, uint32_t end, uint32_t depth);
  uint32_t code_end(uint32_t start, uint32_t length, uint32_t end);
  std::optional<Link> link(uint32_t bracket, uint32_t end);
  uint32_t delimiter_end(uint32_t start, uint32_t length, uint32_t end);
  void inlines(Span line, uint32_t depth, bool allow_link = true);
};
}  // namespace markdow::md::detail
