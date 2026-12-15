#pragma once

#include <expected>
#include "markdown/parser.hpp"

namespace markdow::md {
// visible[i] covers the rendered UTF-8 bytes of source.nodes[i], including its children.
// A style may span zero bytes. Link and image targets stay in the original document.
struct Reading {
  Document source;
  std::string text;
  std::vector<Span> visible;
};

std::expected<Reading, Error> make_reading(const ByteSource& source, const std::atomic_bool& stop,
                                           uint32_t max_text_bytes = 8u << 20);
}  // namespace markdow::md
