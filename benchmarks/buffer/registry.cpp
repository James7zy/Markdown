#include "buffer/registry.hpp"

#include <optional>

#include "buffer/docgen.hpp"
#include "buffer/flat_buffer.hpp"
#include "buffer/piece_tree.hpp"

namespace markdow {

std::unique_ptr<TextBuffer> make_buffer(std::string_view name) {
  if (name == "flat") return std::make_unique<FlatBuffer>();
  if (name == "piecetree") return std::make_unique<PieceTree>();
  return nullptr;
}

std::span<const std::string_view> buffer_names() {
  static constexpr std::string_view kNames[] = {"flat", "piecetree"};
  return kNames;
}

bool metadata_grows(TextBuffer& small, TextBuffer& large) {
  constexpr uint64_t kSlack = 64u << 10;
  // A candidate that does not actually load the document fails the gate (gate-2 review).
  const auto touch = [](TextBuffer& b, uint64_t size) -> std::optional<uint64_t> {
    if (!b.load(memory_source(bench::generate_document(size, 1))) || b.size() != size) return std::nullopt;
    (void)b.line_count();
    (void)b.read(0, 4096);
    return b.resident_bytes();
  };
  const auto s = touch(small, 64u << 10);
  const auto l = touch(large, 4u << 20);
  return !s || !l || *l > *s + kSlack;
}

}  // namespace markdow
