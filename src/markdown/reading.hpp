#pragma once

#include <expected>
#include <optional>
#include <span>
#include <vector>

#include <functional>

#include "markdown/parser.hpp"
#include "markdown/resources.hpp"

namespace markdow::md {
// visible[i] covers the rendered UTF-8 bytes of source.nodes[i], including its children and the line prefixes
// and padding it writes. Blocks of the document and of a quote are separated by an empty line; quote lines carry
// "│ ", list item continuations are indented under the item's text, table columns are padded to their widest
// cell. A style may span zero bytes. Link and image targets stay in the original document.
// Empty lines reserved under a picture: they follow the line that holds the picture, in document order, and
// carry only the bars of enclosing quotes. line is the offset where the first of them starts.
struct Figure {
  uint32_t node = 0, line = 0, rows = 0;
  bool operator==(const Figure&) const = default;
};
struct Reading {
  Document source;
  std::string text;
  std::vector<Span> visible;
  std::vector<Figure> figures;
};
// Whether table columns count the code point as two: East Asian wide characters and pictographs.
bool wide(uint32_t c);
// Called on the generating thread for each picture outside a table; returns the rows to reserve, 0 for none.
using FigureRows = std::function<uint32_t(const Document&, uint32_t node)>;

std::expected<Reading, Error> make_reading(const ByteSource& source, const std::atomic_bool& stop,
                                           uint32_t max_text_bytes = 8u << 20, const FigureRows& rows = {});
// Rows of 20 DIPs for a picture shown at most 640 DIPs wide: 1 to 24.
uint32_t figure_rows(Extent size);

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
// The same kinds of parts, except Table, over the bytes of the source itself, for styling it as typed. Headings, quotes
// and paired delimiters include their markup, links and pictures only their label. Mark covers the markup:
// source minus content, a fence line, a table's bars and delimiter row, each quote's '>'. Blanks around a mark are
// left out. No part crosses a CR or LF. Ordering and errors as style_runs().
std::expected<std::vector<StyleRun>, Error> source_runs(const Document& doc, const std::atomic_bool& stop,
                                                        uint32_t max_runs = 1u << 20);
// Moves runs along with an edit that replaced removed bytes at at by inserted ones, until the text is parsed again.
// Runs keep their order. Text typed inside a run joins it; text typed right after one joins it only when the run
// styles the rest of its line (Heading, Quote, CodeLine). Runs with nothing left are dropped.
void shift_runs(std::vector<StyleRun>& runs, uint64_t at, uint64_t removed, uint64_t inserted);
// The runs that start in [begin, end), e.g. one line's runs.
std::span<const StyleRun> runs_in(std::span<const StyleRun> runs, uint32_t begin, uint32_t end);

// The innermost link node whose visible text contains offset, i.e. begin <= offset < end.
std::optional<uint32_t> link_at(const Reading& reading, uint32_t offset);
// The heading node whose GitHub-style anchor equals anchor with ASCII letters lowered. Anchors lower ASCII letters,
// turn spaces into '-', drop ASCII and common CJK punctuation, keep other text, '-' and '_', and number repeats
// "-1", "-2" in document order.
std::optional<uint32_t> heading_for_anchor(const Reading& reading, std::string_view anchor);

// Every heading in document order. title is its shown text on one line; source and visible are where the heading
// starts in the original document and in Reading::text.
struct OutlineItem {
  uint32_t level = 0, source = 0, visible = 0;
  std::string title;
  bool operator==(const OutlineItem&) const = default;
};
std::vector<OutlineItem> outline(const Reading& reading);
}  // namespace markdow::md
