// Spec MKD-56 (MD-009 redo part, ADR-0004 §5): redo on every TextBuffer implementation.
#include "buffer/byte_source.hpp"
#include "buffer/registry.hpp"
#include "test.hpp"

using namespace markdow;

namespace {
template <typename F>
void for_each_impl(F f) {
  for (std::string_view name : buffer_names()) {
    auto b = make_buffer(name);
    CHECK(b->load(memory_source("hello\nworld\n")));
    f(*b, name);
  }
}
std::string all(const TextBuffer& b) { return b.read(0, b.size()); }
}  // namespace

TEST(redo_reapplies_undone_edits_in_order) {
  for_each_impl([](TextBuffer& b, std::string_view) {
    CHECK(b.replace(0, 5, "HELLO") == EditStatus::Ok);
    CHECK(b.replace(6, 11, "") == EditStatus::Ok);
    CHECK(b.undo() == EditStatus::Ok);
    CHECK(b.undo() == EditStatus::Ok);
    CHECK(all(b) == "hello\nworld\n");
    CHECK(b.redo() == EditStatus::Ok);
    CHECK(all(b) == "HELLO\nworld\n");
    CHECK(b.redo() == EditStatus::Ok);
    CHECK(all(b) == "HELLO\n\n");
    CHECK(b.redo() == EditStatus::NothingToRedo);
    CHECK(b.undo() == EditStatus::Ok);  // a redone edit can be undone again
    CHECK(all(b) == "HELLO\nworld\n");
  });
}

TEST(redo_empty_after_load) {
  for_each_impl([](TextBuffer& b, std::string_view) { CHECK(b.redo() == EditStatus::NothingToRedo); });
}

TEST(redo_cleared_by_new_edit_and_load) {
  for_each_impl([](TextBuffer& b, std::string_view) {
    CHECK(b.replace(0, 0, "x") == EditStatus::Ok);
    CHECK(b.undo() == EditStatus::Ok);
    CHECK(b.replace(0, 0, "y") == EditStatus::Ok);
    CHECK(b.redo() == EditStatus::NothingToRedo);
    CHECK(b.undo() == EditStatus::Ok);
    CHECK(b.load(memory_source("new")));
    CHECK(b.redo() == EditStatus::NothingToRedo);
  });
}

TEST(redo_kept_by_noop_and_rejected_edits) {
  for_each_impl([](TextBuffer& b, std::string_view) {
    CHECK(b.replace(0, 0, "x") == EditStatus::Ok);
    CHECK(b.undo() == EditStatus::Ok);
    CHECK(b.replace(3, 3, "") == EditStatus::Ok);               // no-op: not recorded
    CHECK(b.replace(100, 101, "z") == EditStatus::OutOfRange);  // rejected
    CHECK(b.redo() == EditStatus::Ok);
    CHECK(all(b) == "xhello\nworld\n");
  });
}
