#pragma once
#include <memory>
#include <string_view>

#include "buffer/text_buffer.hpp"

namespace markdow {

// Candidate implementations by name: "flat" now; "piece-tree" (S-003) and "rope" (S-004) later.
std::unique_ptr<TextBuffer> make_buffer(std::string_view name);

}  // namespace markdow
