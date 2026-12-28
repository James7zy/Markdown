#include "editor/literal_search.hpp"

#include <algorithm>
#include <optional>
#include <vector>

#include "buffer/utf8.hpp"

namespace markdow {
namespace {
char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

FindResult search(const ByteSource& source, FindOrigin origin, std::string_view needle,
                  bool match_case, bool forward, const std::atomic_bool& stop, std::vector<uint64_t>* hits) {
  if (stop.load()) return {FindState::Cancelled};
  const uint64_t size = source.size();
  const uint64_t first = origin.content_start;
  const uint64_t start = std::min(origin.caret, origin.anchor);
  const uint64_t n = needle.size();
  if (!n || start < first || std::max(origin.caret, origin.anchor) > size || !is_valid_utf8(needle))
    return {FindState::Invalid};
  if (n > size - first) return {FindState::NotFound};

  // Reverse the pattern as well as the scan to stop at the nearest previous hit.
  std::string pattern(needle);
  if (!forward) std::reverse(pattern.begin(), pattern.end());
  if (!match_case) for (auto& c : pattern) c = lower(c);
  std::vector<size_t> prefix(n);
  const auto advance = [&](size_t matched, char c) {
    while (matched && pattern[matched] != c) matched = prefix[matched - 1];
    return matched + (pattern[matched] == c);
  };
  for (size_t i = 1; i < n; ++i) prefix[i] = advance(prefix[i - 1], pattern[i]);

  // Candidate starts in [lo, hi) need bytes [lo, hi + n - 1). Keep KMP state across reads.
  char block[65536];
  // Where in the pattern the byte is that this block holds least of, to skip to; nothing if all of them are common in it, as
  // skipping to every other byte takes longer than looking at each. That was measured with case (experiment 003); without it a
  // block full of spaces would still be searched faster by skipping (004). A byte requiring case folding cannot be looked for.
  const auto rarest = [&](size_t count) -> std::optional<size_t> {
    constexpr size_t kRuns = 4, kRun = 64;  // runs, not single bytes: text may repeat at any distance
    uint16_t seen[256] = {};
    if (count <= kRuns * kRun) return std::nullopt;
    for (size_t r = 0; r < kRuns; ++r)
      for (size_t i = 0; i < kRun; ++i) ++seen[static_cast<unsigned char>(block[r * (count - kRun) / (kRuns - 1) + i])];
    std::optional<size_t> best;
    const auto common = [&](size_t at) { return seen[static_cast<unsigned char>(pattern[at])]; };
    for (size_t i = 0; i < std::min<size_t>(n, 64); ++i) {
      if (!match_case && pattern[i] >= 'a' && pattern[i] <= 'z') continue;
      if (common(i) <= kRuns * kRun * 3 / 8 && (!best || common(i) < common(*best))) best = i;
    }
    return best;
  };
  const auto scan = [&](uint64_t lo, uint64_t hi) -> FindResult {
    if (lo == hi) return {FindState::NotFound};
    uint64_t end = hi + (n - 1);
    size_t matched = 0;
    while (lo < end) {
      const size_t count = std::min<uint64_t>(sizeof block, end - lo);
      const uint64_t base = forward ? lo : end - count;
      if (stop.load()) return {FindState::Cancelled};
      const bool ok = source.read_at(base, {block, count});
      if (stop.load()) return {FindState::Cancelled};
      if (!ok) return {FindState::ReadFailed};
      const auto rare = forward ? rarest(count) : std::nullopt;
      const bool front = rare == 0u;
      for (size_t i = 0; i < count; ++i) {
        // No partial match to carry: a match from here on has its rare byte that far behind its start, or in the next block.
        if (front && !matched && block[i] != pattern.front()) {
          i = std::string_view(block, count).find(pattern.front(), i + 1);
          if (i == std::string_view::npos) break;
        }
        else if (rare && !front && !matched && i + *rare < count && block[i + *rare] != pattern[*rare]) {
          const size_t next = std::string_view(block, count).find(pattern[*rare], i + *rare + 1);
          i = std::min(next, count) - *rare;
          if (i == count) break;
        }
        const size_t j = forward ? i : count - 1 - i;
        matched = advance(matched, match_case ? block[j] : lower(block[j]));
        if (matched != n) continue;
        const uint64_t at = forward ? base + j + 1 - n : base + j;
        matched = prefix[n - 1];
        // Valid UTF-8 already ensures character boundaries. Check only ambiguous CRLF edges.
        const auto neighbor = [&](uint64_t pos, char& c) {
          if (pos >= base && pos - base < count) {
            c = block[pos - base];
            return true;
          }
          return !stop.load() && source.read_at(pos, {&c, 1});
        };
        char c;
        if (at > first && needle.front() == '\n') {
          const bool read = neighbor(at - 1, c);
          if (stop.load()) return {FindState::Cancelled};
          if (!read) return {FindState::ReadFailed};
          if (c == '\r') continue;
        }
        if (at + n < size && needle.back() == '\r') {
          const bool read = neighbor(at + n, c);
          if (stop.load()) return {FindState::Cancelled};
          if (!read) return {FindState::ReadFailed};
          if (c == '\n') continue;
        }
        if (!hits) return {FindState::Found, at};
        if (hits->size() == (1u << 20)) return {FindState::BudgetExceeded};
        hits->push_back(at);
        matched = 0;  // Resume after the match, never inside it.
      }
      if (forward) lo += count;
      else end -= count;
    }
    return {hits && !hits->empty() ? FindState::Found : FindState::NotFound};
  };
  const uint64_t limit = size - n + 1;
  const uint64_t split = std::min(limit, start + (forward && origin.caret != origin.anchor));
  auto result = forward ? scan(split, limit) : scan(first, split);
  if (result.state == FindState::NotFound) result = forward ? scan(first, split) : scan(split, limit);
  return stop.load() ? FindResult{FindState::Cancelled} : result;
}
}  // namespace

FindResult find_literal(const ByteSource& source, FindOrigin origin, std::string_view needle,
                        bool match_case, bool forward, const std::atomic_bool& stop) {
  return search(source, origin, needle, match_case, forward, stop, nullptr);
}

FindState find_all_literals(const ByteSource& source, uint64_t content_start, std::string_view needle,
                            bool match_case, const std::atomic_bool& stop, std::vector<uint64_t>& hits) {
  hits.clear();
  std::vector<uint64_t> pending;
  const auto r = search(source, {content_start, content_start, content_start}, needle, match_case, true, stop, &pending);
  if (r.state == FindState::Found) hits = std::move(pending);
  return r.state;
}
}  // namespace markdow
