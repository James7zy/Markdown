// What a reader sees as one character may be several code points: extended grapheme clusters (UAX #29), MKD-27.
#pragma once
#include <cstddef>
#include <string_view>

namespace markdow {

// The end of the cluster that starts at the beginning of `text` (UTF-8). 0 only for an empty text.
size_t grapheme_end(std::string_view text);

// The start of the last cluster of `text`. A text that begins inside a cluster is cut there.
size_t last_grapheme(std::string_view text);

// Whether Backspace takes this cluster as a whole: emoji, flags and line ends, but not letters with marks.
bool deleted_whole(std::string_view cluster);

}  // namespace markdow
