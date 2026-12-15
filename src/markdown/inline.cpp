#include "parser_internal.hpp"

namespace markdow::md::detail {
namespace {
bool word(unsigned char c) { return !space(c) && !punctuation(c); }
}  // namespace

uint32_t Parser::code_end(uint32_t start, uint32_t length, uint32_t end) {
  for (auto p = start + length; p < end;) {
    spend();
    if (s[p] != '`') {
      ++p;
      continue;
    }
    const auto next = after(p, end, '`');
    if (next - p == length) return p;
    p = next;
  }
  return end;
}

// Only recognize a complete label, destination and optional title on this physical line.
// Leave the destination bytes untouched for the resource policy.
std::optional<Link> Parser::link(uint32_t bracket, uint32_t end) {
  auto p = bracket + 1;
  unsigned nest = 0;
  while (p < end) {
    spend();
    if (s[p] == '\\' && p + 1 < end) {
      p += 2;
      continue;
    }
    if (s[p] == '`') {
      auto next = after(p, end, '`');
      auto stop = code_end(p, next - p, end);
      p = stop == end ? next : stop + (next - p);
      continue;
    }
    if (s[p] == '[') ++nest;
    if (s[p] == ']') {
      if (!nest) break;
      --nest;
    }
    ++p;
  }
  if (!starts(p, end, "](")) return {};
  Span label{bracket + 1, p};
  p = skip_space(p + 2, end);
  Span target{p, p};
  if (p < end && s[p] == '<') {
    target.begin = ++p;
    for (; p < end && s[p] != '>'; ++p) {
      spend();
      if (s[p] == '<') return {};
      if (s[p] == '\\' && p + 1 < end) ++p;
    }
    if (p == end) return {};
    target.end = p++;
  } else {
    for (; p < end && !space(s[p]); ++p) {
      spend();
      if (s[p] == '\\' && p + 1 < end && punctuation(s[p + 1])) {
        ++p;
        continue;
      }
      if (s[p] == '(') ++nest;
      if (s[p] == ')') {
        if (!nest) break;
        --nest;
      }
      if (static_cast<unsigned char>(s[p]) < 32) return {};
    }
    if (nest) return {};
    target.end = p;
  }
  auto q = skip_space(p, end);
  if (q > p && q < end && (s[q] == '"' || s[q] == '\'' || s[q] == '(')) {
    const char close = s[q] == '(' ? ')' : s[q];
    for (++q; q < end && s[q] != close; ++q) {
      spend();
      if (s[q] == '\\' && q + 1 < end) ++q;
    }
    if (q == end) return {};
    q = skip_space(q + 1, end);
  }
  if (q == end || s[q] != ')') return {};
  return Link{label, target, q + 1};
}

uint32_t Parser::delimiter_end(uint32_t start, uint32_t length, uint32_t end) {
  const char ch = s[start];
  auto p = start + length;
  if (p == end || space(s[p])) return end;
  bool nested = false;
  for (; p < end;) {
    spend();
    if (s[p] == '\\' && p + 1 < end) {
      p += 2;
      continue;
    }
    if (s[p] == '`') {
      auto next = after(p, end, '`');
      auto stop = code_end(p, next - p, end);
      p = stop == end ? next : stop + (next - p);
      continue;
    }
    if (s[p] == '[') {
      if (auto nested = link(p, end)) {
        p = nested->end;
        continue;
      }
    }
    if (s[p] != ch) {
      ++p;
      continue;
    }
    auto next = after(p, end, ch);
    const auto count = next - p;
    const bool closes = !space(s[p - 1]) && (ch != '_' || next == end || !word(s[next]));
    if (closes && count == length) return p;
    // A final triple run can close the inner emphasis and its outer strong span, or vice versa.
    if (length < 3 && ch != '~') {
      if (nested && closes && count == 3) return next - length;
      if (count == 3 - length) nested = !closes && next != end && !space(s[next]);
    }
    p = next;
  }
  return end;
}

void Parser::inlines(Span line, uint32_t depth, bool allow_link) {
  enter(depth);
  auto p = line.begin, plain = p;
  const auto end = line.end;
  auto flush = [&] {
    if (plain < p) add(Kind::Text, {plain, p}, {plain, p});
  };
  while (p < end) {
    spend();
    const char ch = s[p];
    if (ch == '\\' && p + 1 < end && punctuation(s[p + 1])) {
      flush();
      add(Kind::Text, {p, p + 2}, {p + 1, p + 2});
      plain = p = p + 2;
    } else if (ch == '`') {
      auto next = after(p, end, ch);
      auto len = next - p;
      auto last = code_end(p, len, end);
      if (last == end) {
        p = next;
        continue;
      }
      flush();
      Span body{next, last};
      if (s[next] == ' ' && s[last - 1] == ' ' && after(next, last, ' ') != last) {
        ++body.begin;
        --body.end;
      }
      add(Kind::Code, {p, last + len}, body);
      plain = p = last + len;
    } else if ((allow_link && ch == '[') || starts(p, end, "![")) {
      const bool image = ch == '!';
      auto match = link(p + image, end);
      if (!match) {
        ++p;
        continue;
      }
      flush();
      auto id = add(image ? Kind::Image : Kind::Link, {p, match->end}, match->label, 0, match->target);
      inlines(match->label, depth + 1, false);
      close(id);
      plain = p = match->end;
    } else if (ch == '*' || ch == '_' || (ch == '~' && limits.extensions)) {
      auto next = after(p, end, ch);
      auto len = next - p;
      if ((ch == '~' ? len != 2 : len > 3) || (ch == '_' && p > line.begin && word(s[p - 1]))) {
        p = next;
        continue;
      }
      auto last = delimiter_end(p, len, end);
      if (last == end) {
        p = next;
        continue;
      }
      flush();
      Kind kind = ch == '~' ? Kind::Strike : len == 2 ? Kind::Strong : Kind::Emphasis;
      const auto width = len == 3 ? 1u : len;
      Span body{p + width, last + len - width};
      auto id = add(kind, {p, last + len}, body);
      inlines(body, depth + 1, allow_link);
      close(id);
      plain = p = last + len;
    } else
      ++p;
  }
  flush();
}
}  // namespace markdow::md::detail
