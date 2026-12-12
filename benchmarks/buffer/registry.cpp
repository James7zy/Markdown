#include "buffer/registry.hpp"

#include "buffer/flat_buffer.hpp"

namespace markdow {

std::unique_ptr<TextBuffer> make_buffer(std::string_view name) {
  if (name == "flat") return std::make_unique<FlatBuffer>();
  return nullptr;
}

std::span<const std::string_view> buffer_names() { return {}; }  // RED stub
bool metadata_grows(TextBuffer&, TextBuffer&) { return false; }  // RED stub

}  // namespace markdow
