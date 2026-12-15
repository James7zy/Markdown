#include "parser_internal.hpp"

#include "buffer/text_input.hpp"

namespace markdow::md {
Result parse(const ByteSource& source, const std::atomic_bool& stop, Limits limits) {
  try {
    if (stop.load()) return {Error::Cancelled};
    auto size = source.size();
    limits.work = std::min(limits.work, Limits{}.work);
    if (size > std::min(limits.bytes, 8u << 20)) return {Error::Limit};
    Document doc;
    doc.bytes.resize(size);
    TextInspector inspector;
    TextInputResult status;
    for (size_t at = 0; at < size;) {
      if (stop.load()) return {Error::Cancelled};
      size_t n = std::min<size_t>(size - at, 65536);
      if (!source.read_at(at, std::span(doc.bytes).subspan(at, n))) return {Error::ReadFailed};
      status = inspector.accept(std::string_view(doc.bytes).substr(at, n), at + n == size);
      if (status.error != TextInputError::None) return {Error::InvalidText};
      at += n;
    }
    detail::Parser(doc, stop, limits).run(status.utf8_bom ? 3 : 0);
    if (stop.load()) return {Error::Cancelled};
    return {Error::None, std::move(doc)};
  } catch (Error error) {
    return {error};
  } catch (const std::bad_alloc&) {
    return {Error::NoMemory};
  }
}

namespace detail {
void Parser::run(uint32_t pos) {
  while (pos < s.size()) {
    if (lines.size() >= std::min(limits.lines, 1u << 18)) throw Error::Limit;
    auto first = pos;
    while (pos < s.size() && s[pos] != '\n' && s[pos] != '\r') {
      spend();
      ++pos;
    }
    lines.push_back({first, pos});
    if (pos < s.size()) {
      spend();
      if (s[pos++] == '\r' && pos < s.size() && s[pos] == '\n') ++pos;
    }
  }
  blocks(0, lines.size(), 0);
}

bool Parser::rule(Span r) {
  if (r.begin == r.end) return false;
  char c = s[r.begin];
  if (c != '*' && c != '-' && c != '_') return false;
  unsigned count = 0;
  for (auto p = r.begin; p < r.end; ++p) {
    spend();
    if (s[p] == c)
      ++count;
    else if (!space(s[p]))
      return false;
  }
  return count >= 3;
}

uint32_t Parser::heading(Span r) {
  auto p = after(r.begin, r.end, '#');
  auto n = p - r.begin;
  return n <= 6 && (p == r.end || space(s[p])) ? n : 0;
}

uint32_t Parser::fence(Span r) {
  if (r.begin == r.end || (s[r.begin] != '`' && s[r.begin] != '~')) return 0;
  const auto p = after(r.begin, r.end, s[r.begin]);
  if (p - r.begin < 3) return 0;
  if (s[r.begin] == '`') {
    for (auto q = p; q < r.end; ++q) {
      spend();
      if (s[q] == '`') return 0;
    }
  }
  return p - r.begin;
}

std::optional<Marker> Parser::marker(Span r) {
  auto p = r.begin;
  if (p == r.end) return {};
  uint32_t number = 0;
  if (digit(s[p])) {
    while (p < r.end && digit(s[p])) {
      if (p - r.begin >= 9) return {};
      number = number * 10 + s[p++] - '0';
    }
    if (p == r.end || (s[p] != '.' && s[p] != ')')) return {};
  } else if (s[p] != '*' && s[p] != '-' && s[p] != '+')
    return {};
  const char delimiter = s[p++];
  if (p < r.end && !space(s[p])) return {};
  auto body = skip_space(p, r.end);
  if (body - p > 4) body = p + 1;
  return Marker{delimiter, number, body};
}

bool Parser::interrupt(Span line, bool paragraph) {
  auto r = trim(line);
  if (r.begin == r.end) return true;
  if (r.begin - line.begin >= 4) return false;
  if (s[r.begin] == '>' || heading(r) || fence(r) || rule(r)) return true;
  auto m = marker(r);
  return m && (!paragraph || (m->body < r.end && (!digit(s[r.begin]) || m->start == 1)));
}

void Parser::blocks(uint32_t i, uint32_t end, uint32_t depth) {
  enter(depth);
  while (i < end) {
    spend();
    const auto line = lines[i], r = trim(line);
    if (r.begin == r.end) {
      ++i;
      continue;
    }
    if (r.begin - line.begin >= 4) {
      i = code(i, end, 0);
      continue;
    }
    if (auto n = fence(r)) {
      i = code(i, end, n);
      continue;
    }
    if (auto n = heading(r)) {
      auto text = trim({r.begin + n, r.end});
      auto p = text.end;
      while (p > text.begin && s[p - 1] == '#') {
        spend();
        --p;
      }
      if (p == text.begin || space(s[p - 1])) text = trim({text.begin, p});
      const auto id = add(Kind::Heading, line, text, n);
      inlines(text, depth);
      close(id);
      ++i;
    } else if (rule(r)) {
      add(Kind::Rule, line, r);
      ++i;
    } else if (s[r.begin] == '>') {
      auto j = i;
      while (j < end) {
        auto& child = lines[j];
        auto p = skip_space(child.begin, child.end);
        if (p - child.begin >= 4 || p == child.end || s[p] != '>') break;
        ++p;
        if (p < child.end && space(s[p])) ++p;
        child.begin = p;
        ++j;
      }
      const auto id = add(Kind::Quote, {line.begin, lines[j - 1].end}, {lines[i].begin, lines[j - 1].end});
      blocks(i, j, depth + 1);
      close(id);
      i = j;
    } else if (auto m = marker(r)) {
      i = list(i, end, *m, depth);
    } else {
      auto next = limits.extensions ? table(i, end, depth) : i;
      i = next != i ? next : paragraph(i, end, depth);
    }
  }
}

uint32_t Parser::list(uint32_t i, uint32_t end, Marker first, uint32_t depth) {
  const bool ordered = first.delimiter == '.' || first.delimiter == ')';
  const auto id = add(ordered ? Kind::OrderedList : Kind::BulletList, lines[i], lines[i], first.start);
  while (i < end) {
    auto line = lines[i], r = trim(line);
    if (r.begin - line.begin >= 4 || rule(r)) break;
    auto m = marker(r);
    if (!m || m->delimiter != first.delimiter) break;
    const auto indent = m->body - line.begin + (m->body == r.end && !space(s[m->body - 1]));
    auto body = m->body;
    bool task = limits.extensions && body + 3 <= r.end && s[body] == '[' && s[body + 2] == ']' &&
                (s[body + 1] == ' ' || s[body + 1] == 'x' || s[body + 1] == 'X') &&
                (body + 3 == r.end || space(s[body + 3]));
    const bool checked = task && s[body + 1] != ' ';
    if (task) body = skip_space(body + 3, r.end);
    lines[i].begin = body;
    auto j = i + 1;
    while (j < end) {
      auto& child = lines[j];
      auto p = skip_space(child.begin, child.end);
      if (p == child.end) {
        auto k = j;
        while (k < end && blank(lines[k])) {
          spend();
          ++k;
        }
        if (k == end || skip_space(lines[k].begin, lines[k].end) - lines[k].begin < indent) break;
        j = k;
      } else if (p - child.begin >= indent) {
        child.begin += indent;
        ++j;
      } else
        break;
    }
    const auto item = add(task ? Kind::Task : Kind::Item, {line.begin, lines[j - 1].end},
                          {body, lines[j - 1].end}, checked);
    blocks(i, j, depth + 1);
    close(item);
    nodes[id].source.end = nodes[id].content.end = lines[j - 1].end;
    i = j;
  }
  close(id);
  return i;
}

uint32_t Parser::paragraph(uint32_t i, uint32_t end, uint32_t depth) {
  auto j = i + 1;
  uint32_t level = 0;
  while (j < end) {
    auto r = trim(lines[j]);
    if (r.begin == r.end) break;
    if (r.begin - lines[j].begin < 4 && (s[r.begin] == '=' || s[r.begin] == '-') &&
        after(r.begin, r.end, s[r.begin]) == r.end) {
      level = s[r.begin] == '=' ? 1 : 2;
      break;
    }
    if (interrupt(lines[j], true)) break;
    ++j;
  }
  Span content{trim(lines[i]).begin, trim(lines[j - 1]).end};
  auto id = add(level ? Kind::Heading : Kind::Paragraph, {lines[i].begin, lines[j - 1 + !!level].end},
                content, level);
  for (auto k = i; k < j; ++k) {
    auto r = trim(lines[k]);
    auto last = lines[k].end;
    bool hard = false;
    if (k + 1 < j) {
      hard = last >= r.end + 2 && s[last - 1] == ' ' && s[last - 2] == ' ';
      auto p = last;
      while (p > r.begin && s[p - 1] == '\\') {
        spend();
        --p;
      }
      if ((last - p) % 2) {
        hard = true;
        --r.end;
      }
    }
    inlines(r, depth);
    if (k + 1 < j) {
      Span br{r.end, last + (starts(last, s.size(), "\r\n") ? 2u : 1u)};
      add(hard ? Kind::HardBreak : Kind::SoftBreak, br, {last, br.end});
    }
  }
  close(id);
  return j + !!level;
}

uint32_t Parser::code(uint32_t i, uint32_t end, uint32_t fence_size) {
  const auto line = lines[i], r = trim(line);
  const auto indent = fence_size ? r.begin - line.begin : 4;
  const Span info = fence_size ? trim({r.begin + fence_size, r.end}) : Span{};
  const auto id = add(Kind::CodeBlock, line, {line.end, line.end}, 0, info);
  auto j = i + !!fence_size;
  while (j < end) {
    spend();
    const auto body = lines[j];
    if (fence_size) {
      const auto t = trim(body);
      if (t.begin - body.begin < 4 && t.end - t.begin >= fence_size &&
          after(t.begin, t.end, s[r.begin]) == t.end) {
        nodes[id].source.end = body.end;
        ++j;
        break;
      }
    } else if (blank(body)) {
      auto k = j;
      while (k < end && blank(lines[k])) {
        spend();
        ++k;
      }
      if (k == end || skip_space(lines[k].begin, lines[k].end) - lines[k].begin < indent) break;
      // Consume internal blank lines together to avoid rescanning a long run.
      for (; j < k; ++j) add(Kind::CodeLine, lines[j], {lines[j].end, lines[j].end});
      continue;
    } else if (skip_space(body.begin, body.end) - body.begin < indent)
      break;
    Span text{body.begin, body.end};
    while (text.begin < body.end && text.begin - body.begin < indent && space(s[text.begin])) ++text.begin;
    if (nodes.size() == id + 1) nodes[id].content.begin = text.begin;
    nodes[id].source.end = nodes[id].content.end = body.end;
    add(Kind::CodeLine, body, text);
    ++j;
  }
  close(id);
  return j;
}

std::vector<Span> Parser::cells(Span line) {
  const auto t = trim(line);
  std::vector<Span> row;
  auto p = t.begin;
  if (p < t.end && s[p] == '|') ++p;
  auto first = p;
  for (; p < t.end; ++p) {
    spend();
    if (s[p] == '\\' && p + 1 < t.end) {
      ++p;
      continue;
    }
    if (s[p] != '|') continue;
    row.push_back(trim({first, p}));
    first = p + 1;
    if (row.size() > 256) break;
  }
  if (first < t.end && row.size() <= 256) row.push_back(trim({first, t.end}));
  return row;
}

uint32_t Parser::table(uint32_t i, uint32_t end, uint32_t depth) {
  if (i + 1 == end) return i;
  auto delimiter = trim(lines[i + 1]);
  if (delimiter.begin == delimiter.end || delimiter.begin - lines[i + 1].begin >= 4 ||
      !std::string_view("|:-").contains(s[delimiter.begin]))
    return i;
  auto header = trim(lines[i]);
  auto head = cells(header);
  // A fully escaped pipe leaves the entire line in a single cell. Allow a Setext underline.
  if (head.size() == 1 && head.front() == header) return i;
  auto div = cells(delimiter);
  if (head.size() != div.size() || head.empty()) return i;
  if (head.size() > std::min(limits.columns, 256u)) throw Error::Limit;
  std::vector<Alignment> align;
  for (auto part : div) {
    bool left = part.begin < part.end && s[part.begin] == ':';
    if (left) ++part.begin;
    bool right = part.begin < part.end && s[part.end - 1] == ':';
    if (right) --part.end;
    if (part.begin == part.end || after(part.begin, part.end, '-') != part.end) return i;
    align.push_back(left ? (right ? Alignment::Center : Alignment::Left)
                         : (right ? Alignment::Right : Alignment::Default));
  }
  const auto id = add(Kind::Table, lines[i], lines[i], head.size());
  auto row = [&](uint32_t index, const std::vector<Span>& parts) {
    auto line = lines[index];
    auto rid = add(index == i ? Kind::Header : Kind::Row, line, trim(line));
    for (size_t c = 0; c < head.size(); ++c) {
      Span cell = c < parts.size() ? parts[c] : Span{line.end, line.end};
      auto cid = add(Kind::Cell, cell, cell, static_cast<uint32_t>(align[c]));
      inlines(cell, depth);
      close(cid);
    }
    close(rid);
  };
  row(i, head);
  auto j = i + 2;
  for (; j < end && !interrupt(lines[j], false); ++j) row(j, cells(lines[j]));
  nodes[id].source.end = nodes[id].content.end = lines[j - 1].end;
  close(id);
  return j;
}
}  // namespace detail
}  // namespace markdow::md
