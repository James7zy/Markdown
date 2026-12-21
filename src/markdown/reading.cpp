#include "markdown/reading.hpp"

#include <algorithm>
#include <charconv>

namespace markdow::md {
namespace {
struct Writer {
  Reading& out;
  const std::atomic_bool& stop;
  uint32_t limit;

  uint32_t position() const { return static_cast<uint32_t>(out.text.size()); }

  void append(std::string_view s) {
    if (s.size() > limit - position()) throw Error::Limit;
    out.text.append(s);
  }

  // The parent owns separators. A cell or a styled span never includes its neighbour's delimiter.
  void siblings(uint32_t first, uint32_t end, std::string_view separator, bool ordered = false,
                uint32_t number = 0) {
    for (auto i = first; i < end; i = out.source.nodes[i].next) {
      if (stop.load(std::memory_order_relaxed)) throw Error::Cancelled;
      if (i != first) append(separator);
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
        case K::HardBreak: append("\n"); break;
        case K::Rule: append("───"); break;
        case K::Item:
        case K::Task:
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
          siblings(i + 1, n.next, "\n");
          break;
        case K::OrderedList:
          siblings(i + 1, n.next, "\n", true, n.value);
          break;
        case K::Quote:
        case K::BulletList:
        case K::CodeBlock:
        case K::Table:
          siblings(i + 1, n.next, "\n");
          break;
        case K::Header:
        case K::Row:
          siblings(i + 1, n.next, "\t");
          break;
        case K::Image:
          append("[");
          siblings(i + 1, n.next, "");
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
          siblings(i + 1, n.next, "");
          break;
      }
      out.visible[i] = {begin, position()};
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
  writer.siblings(0, count, "\n");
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
      case K::Heading: case K::Quote: case K::CodeLine: case K::Code: case K::Emphasis:
      case K::Strong: case K::Strike: case K::Link: case K::Image:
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
