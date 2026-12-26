#include "markdown/reading.hpp"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <string>
#include <unordered_map>
#include <utility>

namespace markdow::md {
namespace {
constexpr std::string_view kRule = "────────────────";

// East Asian Wide and Fullwidth ranges of Unicode 15 (EastAsianWidth.txt), merged where adjacent; emoji
// with default emoji presentation are W there too.
constexpr std::pair<uint32_t, uint32_t> kWide[] = {
    {0x1100, 0x115F},   {0x231A, 0x231B},   {0x2329, 0x232A},   {0x23E9, 0x23EC},   {0x23F0, 0x23F0},
    {0x23F3, 0x23F3},   {0x25FD, 0x25FE},   {0x2614, 0x2615},   {0x2648, 0x2653},   {0x267F, 0x267F},
    {0x2693, 0x2693},   {0x26A1, 0x26A1},   {0x26AA, 0x26AB},   {0x26BD, 0x26BE},   {0x26C4, 0x26C5},
    {0x26CE, 0x26CE},   {0x26D4, 0x26D4},   {0x26EA, 0x26EA},   {0x26F2, 0x26F3},   {0x26F5, 0x26F5},
    {0x26FA, 0x26FA},   {0x26FD, 0x26FD},   {0x2705, 0x2705},   {0x270A, 0x270B},   {0x2728, 0x2728},
    {0x274C, 0x274C},   {0x274E, 0x274E},   {0x2753, 0x2755},   {0x2757, 0x2757},   {0x2795, 0x2797},
    {0x27B0, 0x27B0},   {0x27BF, 0x27BF},   {0x2B1B, 0x2B1C},   {0x2B50, 0x2B50},   {0x2B55, 0x2B55},
    {0x2E80, 0x303E},   {0x3041, 0x33FF},   {0x3400, 0x4DBF},   {0x4E00, 0x9FFF},   {0xA000, 0xA4CF},
    {0xA960, 0xA97F},   {0xAC00, 0xD7A3},   {0xF900, 0xFAFF},   {0xFE10, 0xFE19},   {0xFE30, 0xFE6F},
    {0xFF00, 0xFF60},   {0xFFE0, 0xFFE6},   {0x16FE0, 0x18CFF}, {0x1B000, 0x1B2FF}, {0x1F004, 0x1F004},
    {0x1F0CF, 0x1F0CF}, {0x1F18E, 0x1F18E}, {0x1F191, 0x1F19A}, {0x1F200, 0x1F2FF}, {0x1F300, 0x1F320},
    {0x1F32D, 0x1F335}, {0x1F337, 0x1F37C}, {0x1F37E, 0x1F393}, {0x1F3A0, 0x1F3CA}, {0x1F3CF, 0x1F3D3},
    {0x1F3E0, 0x1F3F0}, {0x1F3F4, 0x1F3F4}, {0x1F3F8, 0x1F43E}, {0x1F440, 0x1F440}, {0x1F442, 0x1F4FC},
    {0x1F4FF, 0x1F53D}, {0x1F54B, 0x1F54E}, {0x1F550, 0x1F567}, {0x1F57A, 0x1F57A}, {0x1F595, 0x1F596},
    {0x1F5A4, 0x1F5A4}, {0x1F5FB, 0x1F64F}, {0x1F680, 0x1F6C5}, {0x1F6CC, 0x1F6CC}, {0x1F6D0, 0x1F6D2},
    {0x1F6D5, 0x1F6D7}, {0x1F6DC, 0x1F6DF}, {0x1F6EB, 0x1F6EC}, {0x1F6F4, 0x1F6FC}, {0x1F7E0, 0x1F7EB},
    {0x1F7F0, 0x1F7F0}, {0x1F90C, 0x1F93A}, {0x1F93C, 0x1F945}, {0x1F947, 0x1F9FF}, {0x1FA70, 0x1FAFF},
    {0x20000, 0x3FFFD}};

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
  std::string prefix{};  // follows every LF inside quotes and list items
  // ASCII separators stay one column wide in every font, so rows line up even where box drawing falls back to
  // a full-width CJK font. A table is written twice: the first pass measures each cell, the second pads columns to their widest cell.
  bool measuring = false;
  std::vector<uint32_t> widths{}, cells{};
  size_t next_cell = 0;
  // Pictures on the current line; their rows follow the line's end, before any other break.
  const FigureRows* rows_of = nullptr;
  uint32_t tables = 0;
  std::vector<Figure> waiting{};

  uint32_t position() const { return static_cast<uint32_t>(out.text.size()); }
  std::string_view written(uint32_t begin) const { return std::string_view(out.text).substr(begin); }

  void append(std::string_view s) {
    if (s.size() > limit - position()) throw Error::Limit;
    out.text.append(s);
  }
  void spaces(uint32_t n) {
    for (; n > 0; --n) append(" ");
  }
  std::string_view bars() const { return std::string_view(prefix).substr(0, prefix.find_last_not_of(' ') + 1); }
  void flush() {
    for (auto& f : waiting) {
      for (uint32_t r = 0; r < f.rows; ++r) {
        append("\n");
        if (r == 0) f.line = position();
        append(bars());
      }
      out.figures.push_back(f);
    }
    waiting.clear();
  }
  void newline() {
    flush();
    append("\n");
    append(prefix);
  }
  void blank_line() {
    flush();
    append("\n");
    append(std::string_view(prefix).substr(0, prefix.find_last_not_of(' ') + 1));
    newline();
  }
  void one(uint32_t i) { siblings(i, out.source.nodes[i].next, Sep::None); }

  // The parent owns separators and padding. A cell or a styled span never includes its neighbour's delimiter.
  void siblings(uint32_t first, uint32_t end, Sep separator, bool ordered = false, uint32_t number = 0) {
    for (auto i = first; i < end; i = out.source.nodes[i].next) {
      if (stop.load(std::memory_order_relaxed)) throw Error::Cancelled;
      const auto& n = out.source.nodes[i];
      // An empty code line keeps the bars of its quotes but no trailing space.
      if (i != first && separator == Sep::Line && n.kind == Kind::CodeLine && n.content.begin == n.content.end) {
        flush();
        append("\n");
        append(std::string_view(prefix).substr(0, prefix.find_last_not_of(' ') + 1));
      } else if (i != first && separator == Sep::Line) {
        newline();
      }
      if (i != first && separator == Sep::Block) blank_line();
      auto begin = position();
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
          flush();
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
          flush();
          prefix.resize(outer);
          break;
        }
        case K::CodeBlock:
          // The prefix before an empty first line was written by the container; drop its trailing spaces too.
          if (i + 1 < n.next && out.source.nodes[i + 1].content.begin == out.source.nodes[i + 1].content.end) {
            while (!out.text.empty() && out.text.back() == ' ') out.text.pop_back();
            begin = position();
          }
          siblings(i + 1, n.next, Sep::Line);
          break;
        case K::BulletList:
          siblings(i + 1, n.next, Sep::Line);
          break;
        case K::Table:
          ++tables;
          table(i);
          --tables;
          break;
        case K::Header:
        case K::Row: row(i); break;
        case K::Image:
          append("[");
          siblings(i + 1, n.next, Sep::None);
          if (position() == begin + 1) append("图片");
          append("]");
          if (rows_of && *rows_of && tables == 0) {
            if (const auto rows = (*rows_of)(out.source, i); rows > 0) waiting.push_back({i, 0, rows});
          }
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
        case K::Mark: break;  // never a node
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

bool wide(uint32_t c) {
  const auto it = std::ranges::upper_bound(kWide, c, {}, &std::pair<uint32_t, uint32_t>::first);
  return it != std::begin(kWide) && c <= std::prev(it)->second;
}

uint32_t figure_rows(Extent size) {
  if (size.width == 0 || size.height == 0) return 1;
  // Shown at most 640 DIPs wide, keeping the aspect ratio, on rows of 20 DIPs.
  const uint64_t shown = std::min<uint64_t>(size.width, 640), scale = uint64_t{size.width} * 20;
  const auto rows = (uint64_t{size.height} * shown + scale - 1) / scale;
  return static_cast<uint32_t>(std::clamp<uint64_t>(rows, 1, 24));
}

std::expected<Reading, Error> make_reading(const ByteSource& source, const std::atomic_bool& stop,
                                           uint32_t max_text_bytes, const FigureRows& rows) try {
  auto parsed = parse(source, stop);
  if (!parsed) return std::unexpected(parsed.error);
  const auto count = parsed.document.nodes.size();
  Reading out{std::move(parsed.document), {}, std::vector<Span>(count), {}};
  Writer writer{out, stop, std::min(max_text_bytes, 8u << 20)};
  writer.rows_of = &rows;
  writer.siblings(0, count, Sep::Block);
  writer.flush();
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
    auto [begin, end] = reading.visible[i];
    // A table's first line starts after a quote or item prefix; widen it to the line start like its other lines,
    // so every row is fixed-pitch from the same x.
    if (node.kind == K::Table && begin < end) {
      const auto lf = text.substr(0, begin).rfind('\n');
      begin = lf == std::string_view::npos ? 0 : static_cast<uint32_t>(lf) + 1;
    }
    // Only this node's own bytes are searched, so a long line is never rescanned per node.
    while (begin < end) {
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

namespace {
// Collects source runs line by line. text_at[i] is where line i's text starts once the quotes seen so far have taken
// their '>'; preorder visits outer quotes first, so each level finds its own.
class SourceRuns {
 public:
  SourceRuns(const Document& doc, const std::atomic_bool& stop, uint32_t max_runs)
      : s_(doc.bytes), nodes_(doc.nodes), stop_(stop), max_(max_runs) {
    starts_.push_back(0);
    for (uint32_t p = 0; p < s_.size();) {
      const auto eol = line_end(p, static_cast<uint32_t>(s_.size()));
      p = eol + (s_.substr(eol, 2) == "\r\n" ? 2 : 1);
      if (p <= s_.size()) starts_.push_back(p);
    }
    text_at_ = starts_;
  }

  std::vector<StyleRun> take() {
    for (uint32_t i = 0; i < nodes_.size(); ++i) node(i);
    // As in style_runs(): outer runs were added first and stay first where two start together.
    std::ranges::stable_sort(runs_, {}, &StyleRun::begin);
    check();
    return std::move(runs_);
  }

 private:
  void check() const {
    if (stop_.load(std::memory_order_relaxed)) throw Error::Cancelled;
  }
  uint32_t line_end(uint32_t from, uint32_t end) const {
    const auto n = s_.substr(from, end - from).find_first_of("\r\n");
    return n == std::string_view::npos ? end : from + static_cast<uint32_t>(n);
  }
  void add(uint32_t begin, uint32_t end, Kind kind, uint32_t value = 0) {
    if (kind == Kind::Mark) {
      while (begin < end && blank(begin)) ++begin;
      while (end > begin && blank(end - 1)) --end;
    }
    if (begin >= end) return;
    if (runs_.size() >= max_) throw Error::Limit;
    runs_.push_back({begin, end, kind, value});
  }
  bool blank(uint32_t p) const { return s_[p] == ' ' || s_[p] == '\t'; }

  // f(begin, end, line) for each line's part of span, without line breaks; later lines start at their text, after
  // any indentation.
  template <class F>
  void each_line(Span span, F f) {
    if (span.begin >= span.end) return;
    auto line = static_cast<size_t>(std::ranges::upper_bound(starts_, span.begin) - starts_.begin()) - 1;
    for (auto begin = span.begin; begin < span.end;) {
      check();
      f(begin, line_end(begin, span.end), line);
      if (++line == starts_.size()) break;
      begin = text_at_[line];
      while (begin < span.end && blank(begin)) ++begin;
    }
  }
  void style(Span span, Kind kind, uint32_t value = 0) {
    each_line(span, [&](uint32_t begin, uint32_t end, size_t) { add(begin, end, kind, value); });
  }

  void node(uint32_t i) {
    using K = Kind;
    check();
    const auto& n = nodes_[i];
    switch (n.kind) {
      case K::Quote:
        each_line(n.source, [&](uint32_t begin, uint32_t end, size_t line) {
          while (begin < end && blank(begin)) ++begin;
          add(begin, end, K::Quote);
          if (begin == end || s_[begin] != '>') return;
          add(begin, begin + 1, K::Mark);
          text_at_[line] = begin + 1;
        });
        return;
      case K::CodeBlock: return fences(i);
      case K::CodeLine: return style(n.source, n.kind);
      case K::Rule: return style(n.content, n.kind);
      case K::Table: return delimiter_row(i);
      case K::Header:
      case K::Row: {
        if (n.kind == K::Header) style(n.content, n.kind);
        auto from = n.source.begin;
        for (auto c = i + 1; c < n.next; c = nodes_[c].next) {  // the bars around the cells
          style({from, nodes_[c].source.begin}, K::Mark);
          from = nodes_[c].source.end;
        }
        return style({from, n.source.end}, K::Mark);
      }
      case K::Link:
      case K::Image: style(n.content, n.kind); break;
      case K::Heading:
      case K::Code:
      case K::Emphasis:
      case K::Strong:
      case K::Strike: style(n.source, n.kind, n.kind == K::Heading ? n.value : 0); break;
      case K::Item:
      case K::Task:
      case K::Text:
      case K::HardBreak: break;
      default: return;
    }
    style({n.source.begin, n.content.begin}, K::Mark);
    style({n.content.end, n.source.end}, K::Mark);
  }

  // A fenced block's first line holds no CodeLine; neither does its closing line, if there is one.
  void fences(uint32_t i) {
    const auto& n = nodes_[i];
    if (i + 1 < n.next && nodes_[i + 1].source.begin == n.source.begin) return;  // indented code
    const auto open = line_end(n.source.begin, n.source.end);
    style({n.source.begin, open}, Kind::Mark);
    style({i + 1 < n.next ? nodes_[n.next - 1].source.end : open, n.source.end}, Kind::Mark);
  }
  // It lies between the header row and the next row.
  void delimiter_row(uint32_t i) {
    const auto& n = nodes_[i];
    const auto row = nodes_[i + 1].next;
    style({nodes_[i + 1].source.end, row < n.next ? nodes_[row].source.begin : n.source.end}, Kind::Mark);
  }

  std::string_view s_;
  const std::vector<Node>& nodes_;
  const std::atomic_bool& stop_;
  uint32_t max_;
  std::vector<uint32_t> starts_, text_at_;
  std::vector<StyleRun> runs_;
};
}  // namespace

std::expected<std::vector<StyleRun>, Error> source_runs(const Document& doc, const std::atomic_bool& stop,
                                                        uint32_t max_runs) try {
  return SourceRuns(doc, stop, max_runs).take();
} catch (Error e) {
  return std::unexpected(e);
} catch (const std::bad_alloc&) {
  return std::unexpected(Error::NoMemory);
}

void shift_runs(std::vector<StyleRun>& runs, uint64_t at, uint64_t removed, uint64_t inserted) {
  const auto tail = at + removed;
  std::erase_if(runs, [&](StyleRun& r) {
    const bool line = r.kind == Kind::Heading || r.kind == Kind::Quote || r.kind == Kind::CodeLine;
    const bool joins = r.end > at || (line && removed == 0);
    if (r.end >= tail && joins) r.end = static_cast<uint32_t>(r.end - removed + inserted);
    else if (r.end > at) r.end = static_cast<uint32_t>(at);
    if (r.begin >= tail) r.begin = static_cast<uint32_t>(r.begin - removed + inserted);
    else if (r.begin >= at) r.begin = static_cast<uint32_t>(at + inserted);
    return r.begin >= r.end;
  });
}

std::span<const StyleRun> runs_in(std::span<const StyleRun> runs, uint32_t begin, uint32_t end) {
  const auto first = std::ranges::lower_bound(runs, begin, {}, &StyleRun::begin);
  const auto last = std::ranges::lower_bound(first, runs.end(), end, {}, &StyleRun::begin);
  return {first, last};
}
std::optional<uint32_t> link_at(const Reading& reading, uint32_t offset) {
  std::optional<uint32_t> found;  // preorder: a later match is nested deeper
  for (uint32_t i = 0; i < reading.source.nodes.size(); ++i) {
    const auto span = reading.visible[i];
    if (reading.source.nodes[i].kind == Kind::Link && span.begin <= offset && offset < span.end) found = i;
  }
  return found;
}

namespace {
bool punctuation(uint32_t c) {
  return (c >= 0x2000 && c <= 0x206F) || (c >= 0x3000 && c <= 0x303F) || (c >= 0xFF01 && c <= 0xFF0F) ||
         (c >= 0xFF1A && c <= 0xFF20) || (c >= 0xFF3B && c <= 0xFF40) || (c >= 0xFF5B && c <= 0xFF65);
}

std::string slug(std::string_view text) {
  std::string out;
  for (size_t i = 0; i < text.size();) {
    const auto lead = static_cast<unsigned char>(text[i]);
    if (lead < 0x80) {
      const char c = static_cast<char>(lead);
      if (c >= 'A' && c <= 'Z') out += static_cast<char>(c - 'A' + 'a');
      else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_') out += c;
      else if (c == ' ') out += '-';
      ++i;
      continue;
    }
    const size_t length = lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
    uint32_t c = lead & (0x7F >> length);
    for (size_t k = 1; k < length && i + k < text.size(); ++k) c = c << 6 | (static_cast<unsigned char>(text[i + k]) & 0x3F);
    if (!punctuation(c)) out += text.substr(i, length);
    i += length;
  }
  return out;
}
}  // namespace

std::optional<uint32_t> heading_for_anchor(const Reading& reading, std::string_view anchor) {
  if (anchor.empty()) return std::nullopt;
  std::string wanted(anchor);
  for (auto& c : wanted)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  std::unordered_map<std::string, uint32_t> seen;  // slug and how often it came before
  for (uint32_t i = 0; i < reading.source.nodes.size(); ++i) {
    if (reading.source.nodes[i].kind != Kind::Heading) continue;
    const auto [begin, end] = reading.visible[i];
    auto name = slug(std::string_view(reading.text).substr(begin, end - begin));
    const auto repeat = seen[name]++;
    if (repeat > 0) name += "-" + std::to_string(repeat);
    if (name == wanted) return i;
  }
  return std::nullopt;
}

std::vector<OutlineItem> outline(const Reading& reading) {
  std::vector<OutlineItem> items;
  for (size_t i = 0; i < reading.source.nodes.size(); ++i) {
    const auto& node = reading.source.nodes[i];
    if (node.kind != Kind::Heading) continue;
    const auto [begin, end] = reading.visible[i];
    auto shown = std::string_view(reading.text).substr(begin, end - begin);
    // A hard break: one space instead of the line end, the rows kept for a picture, quote bars and indentation.
    std::string title;
    for (size_t lf; (lf = shown.find('\n')) != std::string_view::npos;) {
      title.append(shown.substr(0, lf)).append(" ");
      shown.remove_prefix(lf + 1);
      constexpr std::string_view bar = "│";
      while (shown.starts_with(' ') || shown.starts_with('\n') || shown.starts_with(bar))
        shown.remove_prefix(shown.starts_with(bar) ? bar.size() : 1);
    }
    title.append(shown);
    items.push_back({node.value, node.source.begin, begin, std::move(title)});
  }
  return items;
}
}  // namespace markdow::md
