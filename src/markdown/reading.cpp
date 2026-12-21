#include "markdown/reading.hpp"

#include <algorithm>
#include <charconv>

namespace markdow::md {
namespace {
constexpr std::string_view kRule = "────────────────";

bool wide(uint32_t c) {
  return (c >= 0x1100 && c <= 0x115F) || (c >= 0x2E80 && c <= 0x303E) || (c >= 0x3041 && c <= 0x33FF) ||
         (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF) || (c >= 0xA000 && c <= 0xA4CF) ||
         (c >= 0xAC00 && c <= 0xD7A3) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFE30 && c <= 0xFE4F) ||
         (c >= 0xFF00 && c <= 0xFF60) || (c >= 0xFFE0 && c <= 0xFFE6) || (c >= 0x1F300 && c <= 0x1F64F) ||
         (c >= 0x1F900 && c <= 0x1F9FF) || (c >= 0x20000 && c <= 0x3FFFD);
}

// Display columns of valid UTF-8: East Asian wide characters and pictographs take two.
uint32_t columns(std::string_view s) {
  uint32_t width = 0;
  for (size_t i = 0; i < s.size();) {
    const auto lead = static_cast<unsigned char>(s[i]);
    const size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
    uint32_t c = length == 1 ? lead : lead & (0x7F >> length);
    for (size_t k = 1; k < length && i + k < s.size(); ++k) c = c << 6 | (static_cast<unsigned char>(s[i + k]) & 0x3F);
    width += wide(c) ? 2 : 1;
    i += length;
  }
  return width;
}

uint32_t code_points(std::string_view s) {
  return static_cast<uint32_t>(std::ranges::count_if(s, [](char c) { return (c & 0xC0) != 0x80; }));
}

// None: inline siblings. Line: one LF. Block: an empty line between blocks of the document or a quote.
enum class Sep { None, Line, Block };

struct Writer {
  Reading& out;
  const std::atomic_bool& stop;
  uint32_t limit;
  std::string prefix;  // follows every LF inside quotes and list items
  // ASCII separators stay one column wide in every font, so rows line up even where box drawing falls back to
  // a full-width CJK font. A table is written twice: the first pass measures each cell, the second pads columns to their widest cell.
  bool measuring = false;
  std::vector<uint32_t> widths, cells;
  size_t next_cell = 0;

  uint32_t position() const { return static_cast<uint32_t>(out.text.size()); }
  std::string_view written(uint32_t begin) const { return std::string_view(out.text).substr(begin); }

  void append(std::string_view s) {
    if (s.size() > limit - position()) throw Error::Limit;
    out.text.append(s);
  }
  void spaces(uint32_t n) {
    for (; n > 0; --n) append(" ");
  }
  void newline() {
    append("\n");
    append(prefix);
  }
  void blank_line() {
    append("\n");
    append(std::string_view(prefix).substr(0, prefix.find_last_not_of(' ') + 1));
    newline();
  }
  void one(uint32_t i) { siblings(i, out.source.nodes[i].next, Sep::None); }

  // The parent owns separators and padding. A cell or a styled span never includes its neighbour's delimiter.
  void siblings(uint32_t first, uint32_t end, Sep separator, bool ordered = false, uint32_t number = 0) {
    for (auto i = first; i < end; i = out.source.nodes[i].next) {
      if (stop.load(std::memory_order_relaxed)) throw Error::Cancelled;
      if (i != first && separator == Sep::Line) newline();
      if (i != first && separator == Sep::Block) blank_line();
      const auto& n = out.source.nodes[i];
      const auto begin = position();
      using K = Kind;
      switch (n.kind) {
        case K::Text:
        case K::Code:
        case K::CodeLine:
          append(out.source.text(n.content));
          break;
        case K::SoftBreak: append(" "); break;
        case K::HardBreak: newline(); break;
        case K::Rule: append(kRule); break;
        case K::Item:
        case K::Task: {
          if (ordered) {
            char digits[10];
            const auto result = std::to_chars(digits, digits + sizeof digits, number++);
            append({digits, result.ptr});
            append(".");
            if (n.kind == K::Task) append(" ");
          }
          if (n.kind == K::Task)
            append(n.value ? "☑" : "☐");
          else if (!ordered)
            append("•");
          if (i + 1 < n.next) append(" ");
          // Continuation lines start under the item's text.
          const auto outer = prefix.size();
          prefix.append(code_points(written(begin)), ' ');
          siblings(i + 1, n.next, Sep::Line);
          prefix.resize(outer);
          break;
        }
        case K::OrderedList:
          siblings(i + 1, n.next, Sep::Line, true, n.value);
          break;
        case K::Quote: {
          append("│ ");
          const auto outer = prefix.size();
          prefix += "│ ";
          siblings(i + 1, n.next, Sep::Block);
          prefix.resize(outer);
          break;
        }
        case K::BulletList:
        case K::CodeBlock:
          siblings(i + 1, n.next, Sep::Line);
          break;
        case K::Table: table(i); break;
        case K::Header:
        case K::Row: row(i); break;
        case K::Image:
          append("[");
          siblings(i + 1, n.next, Sep::None);
          if (position() == begin + 1) append("图片");
          append("]");
          break;
        case K::Heading:
        case K::Paragraph:
        case K::Cell:
        case K::Strong:
        case K::Emphasis:
        case K::Strike:
        case K::Link:
          siblings(i + 1, n.next, Sep::None);
          break;
      }
      out.visible[i] = {begin, position()};
    }
  }

  void table(uint32_t i) {
    const auto begin = position();
    widths.assign(out.source.nodes[i].value, 0);
    cells.clear();
    measuring = true;
    rows(i);
    out.text.resize(begin);
    measuring = false;
    next_cell = 0;
    rows(i);
  }

  void rows(uint32_t table) {
    const auto end = out.source.nodes[table].next;
    for (auto r = table + 1; r < end; r = out.source.nodes[r].next) {
      if (r != table + 1) newline();
      one(r);
      if (out.source.nodes[r].kind != Kind::Header || measuring) continue;
      newline();  // the rule under the header lines up with the column separators
      for (size_t k = 0; k < widths.size(); ++k) {
        if (k > 0) append("+");
        for (auto n = widths[k] + (k > 0) + (k + 1 < widths.size()); n > 0; --n) append("-");
      }
    }
  }

  void row(uint32_t i) {
    const auto end = out.source.nodes[i].next;
    size_t k = 0;
    for (auto c = i + 1; c < end; c = out.source.nodes[c].next, ++k) {
      if (k > 0) append(" | ");
      if (k >= widths.size()) widths.resize(k + 1, 0);
      if (measuring) {
        const auto begin = position();
        one(c);
        cells.push_back(columns(written(begin)));
        widths[k] = std::max(widths[k], cells.back());
        continue;
      }
      const auto pad = widths[k] - cells[next_cell++];
      const auto align = static_cast<Alignment>(out.source.nodes[c].value);
      const auto left = align == Alignment::Right ? pad : align == Alignment::Center ? pad / 2 : 0;
      spaces(left);
      one(c);
      if (out.source.nodes[c].next < end) spaces(pad - left);  // no trailing padding after the last column
    }
  }
};
}  // namespace

std::expected<Reading, Error> make_reading(const ByteSource& source, const std::atomic_bool& stop,
                                           uint32_t max_text_bytes) try {
  auto parsed = parse(source, stop);
  if (!parsed) return std::unexpected(parsed.error);
  const auto count = parsed.document.nodes.size();
  Reading out{std::move(parsed.document), {}, std::vector<Span>(count)};
  Writer writer{out, stop, std::min(max_text_bytes, 8u << 20)};
  writer.siblings(0, count, Sep::Block);
  if (stop.load()) return std::unexpected(Error::Cancelled);
  return out;
} catch (Error e) {
  return std::unexpected(e);
} catch (const std::bad_alloc&) {
  return std::unexpected(Error::NoMemory);
}

std::expected<std::vector<StyleRun>, Error> style_runs(const Reading& reading, const std::atomic_bool& stop,
                                                       uint32_t max_runs) try {
  std::vector<StyleRun> runs;
  const std::string_view text = reading.text;
  for (size_t i = 0; i < reading.source.nodes.size(); ++i) {
    if (stop.load(std::memory_order_relaxed)) return std::unexpected(Error::Cancelled);
    const auto& node = reading.source.nodes[i];
    using K = Kind;
    switch (node.kind) {
      case K::Heading: case K::Quote: case K::CodeLine: case K::Code: case K::Emphasis: case K::Strong:
      case K::Strike: case K::Link: case K::Image: case K::Rule: case K::Table: case K::Header:
        break;
      default:
        continue;
    }
    // Only this node's own bytes are searched, so a long line is never rescanned per node.
    for (auto [begin, end] = reading.visible[i]; begin < end;) {
      const auto lf = text.substr(begin, end - begin).find('\n');
      const uint32_t part = lf == std::string_view::npos ? end : begin + static_cast<uint32_t>(lf);
      if (part > begin) {
        if (runs.size() >= max_runs) return std::unexpected(Error::Limit);
        runs.push_back({begin, part, node.kind, node.kind == K::Heading ? node.value : 0});
      }
      begin = part + 1;
    }
  }
  // Preorder emits outer nodes first; a stable sort keeps that order between runs with the same start.
  std::ranges::stable_sort(runs, {}, &StyleRun::begin);
  return runs;
} catch (const std::bad_alloc&) {
  return std::unexpected(Error::NoMemory);
}

std::span<const StyleRun> runs_in(std::span<const StyleRun> runs, uint32_t begin, uint32_t end) {
  const auto first = std::ranges::lower_bound(runs, begin, {}, &StyleRun::begin);
  const auto last = std::ranges::lower_bound(first, runs.end(), end, {}, &StyleRun::begin);
  return {first, last};
}
}  // namespace markdow::md
