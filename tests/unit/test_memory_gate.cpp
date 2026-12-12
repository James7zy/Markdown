// Spec metadata gate (ADR-0003 §2): candidate memory must not grow with file size.
#include "buffer/flat_buffer.hpp"
#include "buffer/registry.hpp"
#include "test.hpp"

using namespace markdow;

TEST(metadata_gate_candidates_do_not_grow) {
  for (std::string_view name : buffer_names()) {
    if (name == kReferenceImpl) continue;
    auto small = make_buffer(name);
    auto large = make_buffer(name);
    const bool grows = metadata_grows(*small, *large);
    if (grows) std::fprintf(stderr, "  %.*s grows with file size\n", static_cast<int>(name.size()), name.data());
    CHECK(!grows);
  }
}

TEST(metadata_gate_detects_flat_growth) {
  FlatBuffer small, large;
  CHECK(metadata_grows(small, large));
}

TEST(registry_lists_reference) {
  bool found = false;
  for (std::string_view name : buffer_names()) found |= name == kReferenceImpl;
  CHECK(found);
}

namespace {
// A candidate that silently fails to load would otherwise hold almost nothing and pass the gate.
class NoLoadBuffer final : public TextBuffer {
 public:
  bool load(std::shared_ptr<const ByteSource>) override { return false; }
  EditStatus replace(uint64_t, uint64_t, std::string_view) override { return EditStatus::OutOfRange; }
  EditStatus undo() override { return EditStatus::NothingToUndo; }
  EditStatus redo() override { return EditStatus::NothingToRedo; }
  uint64_t size() const override { return 0; }
  uint64_t line_count() const override { return 1; }
  std::optional<uint64_t> line_start(uint64_t l) const override { return l == 0 ? std::optional<uint64_t>(0) : std::nullopt; }
  std::optional<uint64_t> line_of(uint64_t o) const override { return o == 0 ? std::optional<uint64_t>(0) : std::nullopt; }
  std::string read(uint64_t, uint64_t) const override { return {}; }
  uint64_t resident_bytes() const override { return 0; }
};
}  // namespace

TEST(metadata_gate_fails_candidate_that_does_not_load) {
  NoLoadBuffer small, large;
  CHECK(metadata_grows(small, large));
}
