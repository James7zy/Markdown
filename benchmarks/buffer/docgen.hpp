#pragma once
#include <cstdint>
#include <string>

namespace markdow::bench {

// Deterministic Markdown-like document of exactly `size` bytes, valid UTF-8, not ending in '\n'.
// Contains Chinese, emoji, CRLF paragraphs, fenced code, lists, tables and one long single line.
std::string generate_document(uint64_t size, uint64_t seed);

}  // namespace markdow::bench
