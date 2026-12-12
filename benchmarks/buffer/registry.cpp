#include "buffer/registry.hpp"

#include "buffer/docgen.hpp"
#include "buffer/flat_buffer.hpp"

namespace markdow {

std::unique_ptr<TextBuffer> make_buffer(std::string_view name) {
  if (name == "flat") return std::make_unique<FlatBuffer>();
  return nullptr;
}

std::span<const std::string_view> buffer_names() {
  static constexpr std::string_view kNames[] = {"flat"};
  return kNames;
}

bool metadata_grows(TextBuffer& small, TextBuffer& large) {
  constexpr uint64_t kSlack = 64u << 10;
  const auto touch = [](TextBuffer& b, uint64_t size) {
    b.load(memory_source(bench::generate_document(size, 1)));
    (void)b.line_count();
    (void)b.read(0, 4096);
    return b.resident_bytes();
  };
  const uint64_t s = touch(small, 64u << 10);
  const uint64_t l = touch(large, 4u << 20);
  return l > s + kSlack;
}

}  // namespace markdow
