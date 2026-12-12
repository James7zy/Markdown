#pragma once
#include <memory>
#include <span>
#include <string_view>

#include "buffer/text_buffer.hpp"

namespace markdow {

// Candidate implementations by name: "flat" now; "piece-tree" (MKD-59) next, "rope" (MKD-60) only if needed.
std::unique_ptr<TextBuffer> make_buffer(std::string_view name);

// Every registered implementation name, the reference included.
std::span<const std::string_view> buffer_names();
// Correctness oracle; exempt from the memory gates (ADR-0003 §2).
inline constexpr std::string_view kReferenceImpl = "flat";

// Metadata gate (spec): loads 64 KiB into small and 4 MiB into large (generated, seed 1), touches
// line_count() and read(0, 4096) on each, and reports whether large holds more than 64 KiB more
// resident bytes than small. A failed load or a wrong size() also counts as failing the gate.
bool metadata_grows(TextBuffer& small, TextBuffer& large);

}  // namespace markdow
