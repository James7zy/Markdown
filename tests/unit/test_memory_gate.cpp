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
