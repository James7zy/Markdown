#include "buffer/flat_buffer.hpp"
#include "buffer/hash.hpp"
#include "test.hpp"

using namespace markdow;

static FlatBuffer make(std::string s) {
  FlatBuffer b;
  b.load(memory_source(std::move(s)));
  return b;
}

TEST(flat_empty_document) {
  auto b = make("");
  CHECK_EQ(b.size(), 0u);
  CHECK_EQ(b.line_count(), 1u);
  CHECK(b.line_start(0) == std::optional<uint64_t>(0));
  CHECK(!b.line_start(1).has_value());
  CHECK(b.line_of(0) == std::optional<uint64_t>(0));
  CHECK(b.replace(0, 1, "") == EditStatus::OutOfRange);
  CHECK(b.undo() == EditStatus::NothingToUndo);
}

TEST(flat_line_semantics) {
  auto b = make("a\r\nb\n");
  CHECK_EQ(b.line_count(), 3u);
  CHECK(b.line_start(1) == std::optional<uint64_t>(3));
  CHECK(b.line_start(2) == std::optional<uint64_t>(5));
  CHECK(!b.line_start(3).has_value());
  CHECK(b.line_of(2) == std::optional<uint64_t>(0));  // '\n' belongs to line 0
  CHECK(b.line_of(5) == std::optional<uint64_t>(2));  // end of doc -> last line
  CHECK(!b.line_of(6).has_value());
}

TEST(flat_replace_validation) {
  const std::string orig = "a\xE4\xB8\xAD" "b";  // a中b, 5 bytes
  auto b = make(orig);
  CHECK(b.replace(2, 2, "x") == EditStatus::NotCharBoundary);
  CHECK(b.replace(0, 9, "") == EditStatus::OutOfRange);
  CHECK(b.replace(3, 1, "") == EditStatus::OutOfRange);
  CHECK(b.replace(0, 0, "\xC3") == EditStatus::InvalidUtf8);
  CHECK(b.bytes() == orig);
  CHECK(b.undo() == EditStatus::NothingToUndo);  // rejections are not recorded
}

TEST(flat_noop_not_recorded) {
  auto b = make("abc");
  CHECK(b.replace(1, 1, "") == EditStatus::Ok);
  CHECK(b.undo() == EditStatus::NothingToUndo);
}

TEST(flat_multi_undo_restores_bytes) {
  const std::string orig = "hello\nworld";
  auto b = make(orig);
  CHECK(b.replace(0, 0, "\xF0\x9F\x98\x80") == EditStatus::Ok);  // insert 😀
  CHECK(b.replace(4, 9, "") == EditStatus::Ok);                   // delete "hello"
  CHECK(b.replace(5, 10, "\xE4\xB8\xAD") == EditStatus::Ok);      // replace "world" with 中
  CHECK(b.bytes() == "\xF0\x9F\x98\x80\n\xE4\xB8\xAD");
  CHECK(b.undo() == EditStatus::Ok);
  CHECK(b.undo() == EditStatus::Ok);
  CHECK(b.undo() == EditStatus::Ok);
  CHECK(b.bytes() == orig);
  CHECK_EQ(b.line_count(), 2u);
  CHECK(b.undo() == EditStatus::NothingToUndo);
}

TEST(flat_crlf_split_and_undo) {
  auto b = make("a\r\nb");
  CHECK(b.replace(2, 2, "x") == EditStatus::Ok);
  CHECK(b.bytes() == "a\rx\nb");
  CHECK_EQ(b.line_count(), 2u);
  CHECK(b.line_start(1) == std::optional<uint64_t>(4));
  CHECK(b.undo() == EditStatus::Ok);
  CHECK(b.bytes() == "a\r\nb");
}

TEST(flat_line_index_tracks_edits) {
  auto b = make("a\nb");
  CHECK_EQ(b.line_count(), 2u);
  CHECK(b.replace(1, 1, "\n\n") == EditStatus::Ok);
  CHECK_EQ(b.line_count(), 4u);
  CHECK(b.line_start(3) == std::optional<uint64_t>(4));
}

TEST(flat_read_out_of_range_empty) {
  auto b = make("abc");
  CHECK(b.read(1, 3) == "bc");
  CHECK(b.read(2, 99) == "");
  CHECK(b.read(2, 1) == "");
}

TEST(flat_load_clears_undo) {
  auto b = make("abc");
  CHECK(b.replace(0, 1, "") == EditStatus::Ok);
  b.load(memory_source("xyz"));
  CHECK(b.undo() == EditStatus::NothingToUndo);
  CHECK_EQ(hash_buffer(b), fnv1a64("xyz"));
}
