#pragma once

#include <expected>
#include <span>
#include <vector>

#include "markdown/parser.hpp"

namespace markdow::md {
// visible[i] covers the rendered UTF-8 bytes of source.nodes[i], including its children and the line prefixes
// and padding it writes. Blocks of the document and of a quote are separated by an empty line; quote lines carry
// "│ ", list item continuations are indented under the item's text, table columns are padded to their widest
// cell. A style may span zero bytes. Link and image targets stay in the original document.
struct Reading {
  Document source;
  std::string text;
  std::vector<Span> visible;
};

std::expected<Reading, Error> make_reading(const ByteSource& source, const std::atomic_bool& stop,
                                           uint32_t max_text_bytes = 8u << 20);

// One styled part of a reading line: [begin, end) of Reading::text, never across a LF. Ordered by begin; at
// the same begin an outer node comes first, so applying runs in order lets inner styles win.
struct StyleRun {
  uint32_t begin = 0, end = 0;
  Kind kind = Kind::Text;
  uint32_t value = 0;  // Heading level
  bool operator==(const StyleRun&) const = default;
};
// Heading, Quote, CodeLine, Code, Emphasis, Strong, Strike, Link, Image, Rule, Table and Header only; empty
// parts are dropped.
// More than max_runs parts fail with Limit, never a truncated list.
std::expected<std::vector<StyleRun>, Error> style_runs(const Reading& reading, const std::atomic_bool& stop,
                                                       uint32_t max_runs = 1u << 20);
// The runs that start in [begin, end), e.g. one line's runs.
std::span<const StyleRun> runs_in(std::span<const StyleRun> runs, uint32_t begin, uint32_t end);
}  // namespace markdow::md
