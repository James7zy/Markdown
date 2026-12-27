// Editor core (ADR-0005 §5, MD-015 editing chain): caret, selection, edits, undo/redo, find, line endings.
#include "buffer/byte_source.hpp"
#include "buffer/flat_buffer.hpp"
#include "buffer/piece_tree.hpp"
#include "editor/editor.hpp"
#include "test.hpp"

#include <random>

using namespace markdow;

namespace {
Editor open_text(std::string_view text) {
  Editor e([] { return std::make_unique<PieceTree>(8); });
  CHECK(e.open(memory_source(std::string(text))));
  return e;
}
std::string all(const Editor& e) { return e.buffer().read(0, e.buffer().size()); }
}  // namespace

TEST(editor_new_document_is_empty_lf_clean) {
  Editor e([] { return std::make_unique<PieceTree>(); });
  e.new_document();
  CHECK_EQ(e.buffer().size(), 0u);
  CHECK(e.line_ending() == LineEnding::Lf);
  CHECK(!e.dirty());
}

TEST(editor_detects_crlf_and_normalises_inserted_breaks) {
  Editor e = open_text("a\r\nb\r\n");
  CHECK(e.line_ending() == LineEnding::CrLf);
  e.move_doc_end(false);
  CHECK(e.insert("x\ny\r\nz\r") == EditResult::Ok);
  CHECK(all(e) == "a\r\nb\r\nx\r\ny\r\nz\r\n");
  CHECK(e.newline() == EditResult::Ok);
  CHECK(all(e).ends_with("z\r\n\r\n"));
}

TEST(editor_lf_document_normalises_pasted_crlf) {
  Editor e = open_text("a\nb\n");
  e.move_doc_end(false);
  CHECK(e.insert("1\r\n2\r\n") == EditResult::Ok);
  CHECK(all(e) == "a\nb\n1\n2\n");
}

TEST(editor_moves_by_character_and_treats_crlf_as_one) {
  Editor e = open_text("中a\r\nb");
  e.move_right(false);
  CHECK_EQ(e.caret(), 3u);  // over the 3-byte character
  e.move_right(false);
  e.move_right(false);
  CHECK_EQ(e.caret(), 6u);  // over "\r\n" in one step
  e.move_left(false);
  CHECK_EQ(e.caret(), 4u);
  e.move_left(false);
  e.move_left(false);
  CHECK_EQ(e.caret(), 0u);
  e.move_left(false);
  CHECK_EQ(e.caret(), 0u);
}

TEST(editor_up_down_keep_preferred_column_in_characters) {
  Editor e = open_text("abcdef\nxy\n中文字符串\n");
  e.set_caret(5, false);  // line 0, column 5
  e.move_down(false);
  CHECK_EQ(e.caret_line(), 1u);
  CHECK_EQ(e.caret_column(), 2u);  // clamped to "xy"
  e.move_down(false);
  CHECK_EQ(e.caret_line(), 2u);
  CHECK_EQ(e.caret_column(), 5u);  // preferred column restored
  CHECK_EQ(e.caret(), 10u + 15u);
  e.move_up(false);
  e.move_up(false);
  CHECK_EQ(e.caret(), 5u);
}

TEST(editor_home_end_and_document_ends) {
  Editor e = open_text("ab\r\ncd");
  e.set_caret(1, false);
  e.move_line_end(false);
  CHECK_EQ(e.caret(), 2u);  // before "\r\n"
  e.move_line_start(false);
  CHECK_EQ(e.caret(), 0u);
  e.move_doc_end(false);
  CHECK_EQ(e.caret(), 6u);
  e.move_doc_start(true);
  CHECK_EQ(e.sel_start(), 0u);
  CHECK_EQ(e.sel_end(), 6u);
}

TEST(editor_typing_replaces_selection_and_backspace_deletes_characters) {
  Editor e = open_text("hello 世界");
  e.set_caret(0, false);
  e.set_caret(5, true);
  CHECK(e.insert("bye") == EditResult::Ok);
  CHECK(all(e) == "bye 世界");
  e.move_doc_end(false);
  CHECK(e.backspace() == EditResult::Ok);
  CHECK(all(e) == "bye 世");
  e.move_doc_start(false);
  CHECK(e.backspace() == EditResult::NoChange);
  CHECK(e.delete_forward() == EditResult::Ok);
  CHECK(all(e) == "ye 世");
  CHECK(e.dirty());
}

TEST(editor_backspace_removes_crlf_as_one) {
  Editor e = open_text("a\r\nb");
  e.set_caret(3, false);
  CHECK(e.backspace() == EditResult::Ok);
  CHECK(all(e) == "ab");
}

TEST(editor_undo_redo_restore_text_and_caret) {
  Editor e = open_text("abc");
  e.move_doc_end(false);
  CHECK(e.insert("d") == EditResult::Ok);
  CHECK(e.insert("e") == EditResult::Ok);
  CHECK(e.undo());
  CHECK(all(e) == "abcd");
  CHECK_EQ(e.caret(), 4u);
  CHECK(e.redo());
  CHECK(all(e) == "abcde");
  CHECK_EQ(e.caret(), 5u);
  CHECK(e.undo());
  CHECK(e.undo());
  CHECK(!e.undo());
  CHECK(all(e) == "abc");
  CHECK(!e.dirty());  // back to the saved state
  CHECK(e.redo());
  CHECK(e.insert("X") == EditResult::Ok);
  CHECK(!e.redo());  // a new edit clears redo
}

TEST(editor_cut_copy_select_all) {
  Editor e = open_text("one\ntwo\n");
  e.select_all();
  CHECK(e.selected_text() == "one\ntwo\n");
  std::string cut;
  CHECK(e.cut(&cut) == EditResult::Ok);
  CHECK(cut == "one\ntwo\n");
  CHECK_EQ(e.buffer().size(), 0u);
}

TEST(editor_rejects_invalid_and_oversized_paste) {
  Editor e = open_text("x");
  CHECK(e.insert("\xff") == EditResult::Rejected);
  CHECK(e.insert(std::string(kMaxPasteBytes + 1, 'a')) == EditResult::Rejected);
  CHECK(all(e) == "x");
  CHECK(!e.dirty());
}

TEST(editor_find_forward_backward_wraps_and_ascii_case) {
  Editor e = open_text("Foo bar foo BAR");
  CHECK(e.find("foo", true, true));
  CHECK_EQ(e.sel_start(), 8u);
  CHECK(e.find("foo", true, true));  // wraps around to the only other exact match? none: stays
  CHECK_EQ(e.sel_start(), 8u);
  CHECK(e.find("bar", false, true));
  CHECK_EQ(e.sel_start(), 12u);
  CHECK(e.find("bar", false, false));
  CHECK_EQ(e.sel_start(), 4u);
  CHECK(!e.find("zzz", false, true));
  CHECK(e.find("中", true, true) == false);
}

TEST(editor_find_across_pieces) {
  Editor e = open_text("0123456789abcdefghij");  // block size 8: needle spans pieces
  CHECK(e.find("6789ab", true, true));
  CHECK_EQ(e.sel_start(), 6u);
  CHECK_EQ(e.sel_end(), 12u);
}

TEST(editor_goto_line) {
  Editor e = open_text("a\nbb\nccc");
  CHECK(e.goto_line(3));
  CHECK_EQ(e.caret(), 5u);
  CHECK(!e.goto_line(4));
  CHECK(!e.goto_line(0));
  CHECK_EQ(e.caret(), 5u);
}

TEST(editor_mark_saved_clears_dirty) {
  Editor e = open_text("a");
  e.move_doc_end(false);
  CHECK(e.insert("b") == EditResult::Ok);
  CHECK(e.dirty());
  e.mark_saved();
  CHECK(!e.dirty());
  CHECK(e.undo());
  CHECK(e.dirty());
}

TEST(editor_find_across_scan_chunks_both_directions) {
  std::string doc(65534, 'x');
  doc += "needle";
  doc += std::string(100, 'x');
  Editor e([] { return std::make_unique<PieceTree>(); });
  CHECK(e.open(memory_source(doc)));
  CHECK(e.find("NEEDLE", false, true));
  CHECK_EQ(e.sel_start(), 65534u);
  e.move_doc_end(false);
  CHECK(e.find("needle", true, false));
  CHECK_EQ(e.sel_start(), 65534u);
}

TEST(editor_word_moves_stop_at_word_starts) {
  Editor e = open_text("foo_bar, 中文 baz");  // 中文 occupies bytes 9..15
  e.move_word_right(false);
  CHECK_EQ(e.caret(), 9u);
  e.move_word_right(false);
  CHECK_EQ(e.caret(), 16u);
  e.move_word_right(true);
  CHECK_EQ(e.caret(), 19u);  // end of document
  CHECK_EQ(e.sel_start(), 16u);
  e.move_word_left(false);
  CHECK_EQ(e.caret(), 16u);  // from the end back to the start of "baz"; the selection collapses
  e.move_word_left(false);
  CHECK_EQ(e.caret(), 9u);
  e.move_word_left(false);
  CHECK_EQ(e.caret(), 0u);
}

// Gate-2 findings (MKD-50 part 1).
TEST(editor_find_never_splits_crlf) {  // Major: a match may not start or end inside "\r\n"
  Editor e = open_text("ab\r\ncd\r\nx\n");
  CHECK(e.find("\n", true, true));  // only the bare "\n" at the end qualifies
  CHECK_EQ(e.sel_start(), 9u);
  Editor f = open_text("ab\r\ncd");
  CHECK(!f.find("b\r", true, true));
  CHECK(!f.find("\ncd", true, false));
  CHECK(f.find("b\r\nc", true, true));  // whole pairs are fine
  CHECK_EQ(f.sel_start(), 1u);
}

TEST(editor_find_rejects_invalid_utf8_needle) {  // Minor
  Editor e = open_text("中x");
  CHECK(!e.find("\xb8\xad", true, true));
  CHECK_EQ(e.caret(), 0u);
}

TEST(editor_edit_joining_cr_and_lf_keeps_caret_off_the_pair) {  // Minor: mixed line endings
  Editor e = open_text("a\rX\nb");
  e.set_caret(3, false);
  CHECK(e.backspace() == EditResult::Ok);
  CHECK(all(e) == "a\r\nb");
  CHECK(e.caret() != 2u);
  CHECK(e.undo());
  CHECK(e.caret() <= 5u);
}

namespace {
// Inspection succeeds. Only the following load can encounter this failure.
class FailsOnReload final : public ByteSource {
 public:
  uint64_t size() const override { return 3; }
  bool read_at(uint64_t at, std::span<char> out) const override {
    if (read_ || at != 0 || out.size() != 3) return false;
    read_ = true;
    out[0] = 'a';
    out[1] = '\n';
    out[2] = 'b';
    return true;
  }
 private:
  mutable bool read_ = false;
};

void expect_preserved(std::shared_ptr<const ByteSource> source, TextInputError error, uint64_t at) {
  Editor e = open_text("old\r\n");
  e.move_doc_end(false);
  CHECK_EQ(e.insert("甲"), EditResult::Ok);
  CHECK_EQ(e.insert("乙"), EditResult::Ok);
  CHECK(e.undo());
  e.set_caret(5, false);
  e.set_caret(8, true);
  CHECK(!e.open(std::move(source)));
  CHECK_EQ(e.last_open_result().error, error);
  CHECK_EQ(e.last_open_result().offset, at);
  CHECK_EQ(all(e), "old\r\n甲");
  CHECK_EQ(e.caret(), 8u);
  CHECK_EQ(e.anchor(), 5u);
  CHECK_EQ(e.selected_text(), "甲");
  CHECK_EQ(e.line_ending(), LineEnding::CrLf);
  CHECK(e.dirty());
  CHECK(e.redo());
  CHECK_EQ(all(e), "old\r\n甲乙");
  CHECK(e.undo());
  CHECK(e.undo());
  CHECK(!e.dirty());
  CHECK_EQ(all(e), "old\r\n");
}
}  // namespace

TEST(editor_open_rejection_preserves_history_and_selection) {
  expect_preserved(memory_source("x\xC0"), TextInputError::InvalidUtf8, 1);
  expect_preserved(memory_source(std::string(65537, 'b') + '\0'), TextInputError::Binary, 65537);
  expect_preserved(memory_source("\xFF\xFE"), TextInputError::UnsupportedEncoding, 0);
}

TEST(editor_open_load_error_is_transactional) {
  expect_preserved(std::make_shared<FailsOnReload>(), TextInputError::ReadFailed, 0);
}

TEST(editor_open_reset_and_bom) {
  Editor e = open_text("old");
  CHECK(!e.open(memory_source("\xFF")));
  e.new_document();
  CHECK_EQ(e.last_open_result().error, TextInputError::None);
  CHECK(!e.open(memory_source("\xFF")));
  const std::string doc = "\xEF\xBB\xBF中\r\nx\n";
  CHECK(e.open(memory_source(doc)));
  CHECK_EQ(e.last_open_result().error, TextInputError::None);
  CHECK(e.last_open_result().utf8_bom);
  CHECK_EQ(all(e), doc);
  CHECK_EQ(e.line_ending(), LineEnding::CrLf);
  CHECK_EQ(e.caret(), 3u);
  CHECK(!e.undo() && !e.redo() && !e.dirty());
  e.new_document();
  CHECK(!e.last_open_result().utf8_bom);
}

TEST(editor_bom_is_outside_the_editable_range) {
  const std::string bom = "\xEF\xBB\xBF";
  Editor e = open_text(bom + "a\r\n中");
  CHECK_EQ(e.caret(), 3u);
  CHECK_EQ(e.caret_column(), 0u);
  CHECK(e.insert("本地") == EditResult::Ok);
  CHECK_EQ(all(e), bom + "本地a\r\n中");
  CHECK(e.undo());
  e.move_doc_start(false);
  e.move_word_left(true);
  e.move_left(true);
  CHECK(!e.has_selection());
  CHECK(e.backspace() == EditResult::NoChange);
  CHECK(e.redo());
  CHECK(e.undo());
  e.move_right(false);
  e.move_lines(1, false);
  CHECK_EQ(e.caret(), 9u);
  e.move_lines(-1, false);
  CHECK_EQ(e.caret(), 4u);
  e.move_word_left(false);
  CHECK_EQ(e.caret(), 3u);
  e.move_line_start(false);
  CHECK_EQ(e.caret(), 3u);
  e.move_lines(1, false);
  CHECK_EQ(e.caret(), 6u);
  CHECK(e.goto_line(1));
  CHECK_EQ(e.caret(), 3u);
  CHECK(!e.open(memory_source("\xff")));
  for (uint64_t pos = 0; pos <= 3; ++pos) {
    e.set_caret(pos, false);
    CHECK_EQ(e.caret(), 3u);
  }
  e.select_all();
  CHECK_EQ(e.selected_text(), "a\r\n中");
  CHECK(e.insert("x") == EditResult::Ok);
  CHECK_EQ(all(e), bom + "x");
  e.select_all();
  std::string copied;
  CHECK(e.cut(&copied) == EditResult::Ok);
  CHECK_EQ(copied, "x");
  CHECK_EQ(all(e), bom);
  CHECK(e.undo());
  CHECK_EQ(all(e), bom + "x");
}

TEST(editor_bom_only_and_interior_feff) {
  const std::string bom = "\xEF\xBB\xBF";
  Editor e = open_text(bom);
  e.select_all();
  CHECK(!e.has_selection());
  CHECK(e.delete_forward() == EditResult::NoChange);
  CHECK(!e.find(bom, true, true));
  CHECK(!e.find(bom, true, false));
  CHECK(e.open(memory_source(bom + "x" + bom)));
  e.move_doc_end(false);
  CHECK(e.find(bom, true, true));
  CHECK_EQ(e.sel_start(), 4u);
  CHECK(e.find(bom, true, false));
  CHECK_EQ(e.sel_start(), 4u);
  CHECK(e.delete_forward() == EditResult::Ok);
  CHECK_EQ(all(e), bom + "x");
  e.new_document();
  CHECK_EQ(e.caret(), 0u);
  CHECK(e.insert("x") == EditResult::Ok);
  CHECK_EQ(all(e), "x");
  CHECK(e.open(memory_source(bom)));
  CHECK(e.open(memory_source("plain")));
  CHECK_EQ(e.caret(), 0u);
}

TEST(editor_history_storage_released_only_on_successful_switch) {
  for (bool use_new : {false, true}) {
    Editor e = open_text("");
    const auto empty = e.history_bytes();
    const auto blank = e.buffer().resident_bytes();
    auto src = memory_source("base");
    std::weak_ptr<const ByteSource> original = src;
    CHECK(e.open(std::move(src)));
    for (int i = 0; i < 512; ++i) CHECK_EQ(e.insert("x"), EditResult::Ok);
    for (int i = 0; i < 512; ++i) CHECK(e.undo());
    CHECK(e.redo());
    const auto active = e.history_bytes();
    CHECK(active.undo > empty.undo && active.redo > empty.redo);
    CHECK(!e.open(memory_source("\xff")));
    CHECK(!e.open(std::make_shared<FailsOnReload>()));
    CHECK(!original.expired());
    CHECK_EQ(e.history_bytes().undo, active.undo);
    CHECK_EQ(e.history_bytes().redo, active.redo);
    CHECK(e.redo());
    CHECK_EQ(all(e), "xxbase");
    CHECK(e.undo());
    CHECK_EQ(all(e), "xbase");
    if (use_new) e.new_document();
    else CHECK(e.open(memory_source("")));
    CHECK(original.expired());
    CHECK_EQ(e.history_bytes().undo, empty.undo);
    CHECK_EQ(e.history_bytes().redo, empty.redo);
    CHECK_EQ(e.buffer().resident_bytes(), blank);
    CHECK(!e.undo() && !e.redo() && !e.dirty());
    CHECK_EQ(all(e), "");
  }
}

TEST(editor_snapshot_isolated_bounded_and_released) {
  Editor a = open_text("same");
  Editor b = open_text("same");
  auto small = a.snapshot(0, std::nullopt);
  CHECK(!small && small.error() == SnapshotError::BudgetExceeded);
  auto first = a.snapshot(512, std::nullopt);
  auto second = b.snapshot(512, std::nullopt);
  CHECK(first && second);
  if (!first || !second) return;
  CHECK_EQ(first->revision(), second->revision());
  CHECK(!first->disk());
  CHECK(a.is_current(*first, std::nullopt));
  CHECK(!a.is_current(*second, std::nullopt));
  CHECK(!b.is_current(*first, std::nullopt));
  CHECK(!a.is_current(*first, platform::FileVersion{}));
  auto reader = first->bytes().source;
  first = std::unexpected(SnapshotError::Busy);
  a.new_document();
  auto busy = a.snapshot(512, std::nullopt);
  CHECK(!busy && busy.error() == SnapshotError::Busy);
  std::string out(4, '?');
  CHECK(reader->read_at(0, out));
  CHECK_EQ(out, "same");
  reader.reset();
  auto next = a.snapshot(0, std::nullopt);
  CHECK(next && next->bytes().source->size() == 0);
  Editor oracle([] { return std::make_unique<FlatBuffer>(); });
  auto unsupported = oracle.snapshot(512, std::nullopt);
  CHECK(!unsupported && unsupported.error() == SnapshotError::Unsupported);
}

TEST(editor_snapshot_revision_is_independent_of_undo_save_point) {
  Editor e = open_text("a");
  uint64_t last = 0;
  auto invalidated_by = [&](auto action) {
    auto snap = e.snapshot(2048, std::nullopt);
    CHECK(snap);
    if (!snap) return;
    CHECK(snap->revision() > last);
    last = snap->revision();
    CHECK(e.is_current(*snap, std::nullopt));
    action();
    CHECK(!e.is_current(*snap, std::nullopt));
  };
  {
    auto snap = e.snapshot(512, std::nullopt);
    CHECK(snap);
    if (!snap) return;
    e.move_doc_end(false);
    CHECK_EQ(e.delete_forward(), EditResult::NoChange);
    CHECK_EQ(e.insert("\xff"), EditResult::Rejected);
    CHECK(!e.undo() && !e.redo());
    CHECK(!e.open(memory_source("\xff")));
    CHECK(!e.open(std::make_shared<FailsOnReload>()));
    CHECK(e.is_current(*snap, std::nullopt));
    CHECK_EQ(e.insert("b"), EditResult::Ok);
    CHECK(!e.is_current(*snap, std::nullopt));
    CHECK(e.undo());
    CHECK(!e.dirty());
    CHECK(!e.is_current(*snap, std::nullopt));
  }
  invalidated_by([&] { CHECK(e.redo()); });
  invalidated_by([&] { CHECK(e.undo()); });
  invalidated_by([&] { CHECK_EQ(e.insert("b"), EditResult::Ok); });
  CHECK(e.dirty());
  invalidated_by([&] { e.mark_saved(); });
  CHECK(!e.dirty());
  invalidated_by([&] { CHECK(e.open(memory_source("ab"))); });
  invalidated_by([&] { e.new_document(); });
  invalidated_by([&] { e.new_document(); });
}

TEST(editor_snapshot_unavailable_disk_cannot_confirm_a_result) {
  Editor e = open_text("local");
  for (auto state : {platform::FileState::Missing, platform::FileState::Unavailable}) {
    const platform::FileVersion disk{state};
    auto snap = e.snapshot(512, disk);
    CHECK(snap && !e.is_current(*snap, disk));
  }
}

namespace {
template <typename T>
concept CanCaptureSnapshot = requires(T& buffer) { buffer.snapshot(512); };
}  // namespace

TEST(editor_read_only_buffer_cannot_bypass_snapshot_budget) {
  Editor e = open_text("x");
  CHECK(!CanCaptureSnapshot<decltype(e.buffer())>);
  CHECK(!CanCaptureSnapshot<const PieceTree>);
  CHECK(CanCaptureSnapshot<PieceTree>);
}

// ---- MKD-75a: Enter goes on with lists and quotes -----------------------------------------------

namespace {
// `before` and `after` hold the caret as '|'. Undo and redo must give back the bytes and the caret.
void check_enter(std::string_view before, std::string_view after) {
  const auto split = [](std::string_view s) {
    const size_t at = s.find('|');
    return std::pair{std::string(s.substr(0, at)) + std::string(s.substr(at + 1)), static_cast<uint64_t>(at)};
  };
  const auto [text, caret] = split(before);
  const auto [want, want_caret] = split(after);
  Editor e = open_text(text);
  e.set_caret(caret, false);
  CHECK(e.newline_continued() == EditResult::Ok);
  CHECK_EQ(all(e), want);
  CHECK_EQ(e.caret(), want_caret);
  CHECK(!e.has_selection());
  CHECK(e.undo());
  CHECK_EQ(all(e), text);
  CHECK_EQ(e.caret(), caret);
  CHECK(!e.dirty());
  CHECK(!e.undo());  // it was one step
  CHECK(e.redo());
  CHECK_EQ(all(e), want);
  CHECK_EQ(e.caret(), want_caret);
}
}  // namespace

TEST(enter_goes_on_with_a_list_item) {
  check_enter("- a|", "- a\n- |");
  check_enter("* a|\nb", "* a\n* |\nb");
  check_enter("  +\ta|", "  +\ta\n  +\t|");
  check_enter("- 中|文", "- 中\n- |文");
  check_enter("- a|  b", "- a\n- |  b");
  check_enter("- |a", "- \n- |a");
  check_enter("-   a|", "-   a\n-   |");
}

TEST(enter_counts_on_in_an_ordered_list) {
  check_enter("1. a|", "1. a\n2. |");
  check_enter("9) a|\n10) b", "9) a\n10) |\n10) b");  // the items below keep their numbers
  check_enter("  99.  a|", "  99.  a\n  100.  |");
  check_enter("999999998. a|", "999999998. a\n999999999. |");
  check_enter("999999999. a|", "999999999. a\n|");
  check_enter("1234567890. a|", "1234567890. a\n|");  // ten digits are no list
}

TEST(enter_goes_on_with_an_open_task) {
  check_enter("- [ ] a|", "- [ ] a\n- [ ] |");
  check_enter("- [x] a|", "- [x] a\n- [ ] |");
  check_enter("3. [X] a|", "3. [X] a\n4. [ ] |");
  check_enter("- [x]  a|", "- [x]  a\n- [ ]  |");
  check_enter("> [x] a|", "> [x] a\n> |");  // no list, no task
  check_enter("- [x](u)|", "- [x](u)\n- |");  // a link
}

TEST(enter_goes_on_with_a_quote) {
  check_enter("> a|", "> a\n> |");
  check_enter(">a|", ">a\n>|");
  check_enter("> > a|", "> > a\n> > |");
  check_enter("> - a|", "> - a\n> - |");
  check_enter(" > 1. [x] a|", " > 1. [x] a\n > 2. [ ] |");
}

TEST(enter_on_an_empty_item_ends_it) {
  check_enter("- a\n- |", "- a\n|");
  check_enter("- a\n  - |\nb", "- a\n|\nb");
  check_enter("1. |", "|");
  check_enter("- [ ] |", "|");
  check_enter("> - |", "> |");
  check_enter("> > 2. |\nb", "> > |\nb");
  check_enter("999999999. |", "|");  // no item follows this one, but it can be left
  check_enter("> |", "|");
  check_enter("> a\n>|", "> a\n|");
}

TEST(enter_is_a_plain_break_elsewhere) {
  check_enter("a|", "a\n|");
  check_enter("  a|", "  a\n|");
  check_enter("|", "\n|");
  check_enter("|- a", "\n|- a");
  check_enter("-| a", "-\n| a");
  check_enter("- [| ] a", "- [\n| ] a");
  check_enter("-a|", "-a\n|");
  check_enter("-|", "-\n|");
  check_enter("1.a|", "1.a\n|");
  check_enter("- - -|", "- - -\n|");
  check_enter("* * *|", "* * *\n|");
  check_enter("***|", "***\n|");
  check_enter("-\t-\t-|", "-\t-\t-\n|");
  check_enter("- -|", "- -\n- |");  // two are no rule, and + never makes one
  check_enter("+ + +|", "+ + +\n+ |");
  check_enter("> - - -|", "> - - -\n> |");  // a rule in a quote: the quote goes on
  check_enter("- - a|", "- - a\n- |");
}

TEST(enter_keeps_the_line_ending_and_the_signature) {
  check_enter("- a|\r\n- b\r\n", "- a\r\n- |\r\n- b\r\n");
  check_enter("x\r\n- |\r\ny", "x\r\n|\r\ny");
  check_enter("\xEF\xBB\xBF- a|", "\xEF\xBB\xBF- a\n- |");
  check_enter("\xEF\xBB\xBF- |", "\xEF\xBB\xBF|");
}

TEST(enter_replaces_a_selection_and_does_not_go_on) {
  Editor e = open_text("- abc");
  e.set_caret(3, false);
  e.set_caret(4, true);
  CHECK(e.newline_continued() == EditResult::Ok);
  CHECK_EQ(all(e), std::string("- a\nc"));
}

TEST(enter_looks_at_the_first_kilobyte_only) {
  const std::string text(5000, 'a'), spaces(1100, ' '), few(1000, ' ');
  check_enter("- " + text + "|", "- " + text + "\n- |");
  check_enter(spaces + "- a|", spaces + "- a\n|");
  check_enter("-" + spaces + "a|", "-" + spaces + "a\n|");
  check_enter(few + "- a|", few + "- a\n" + few + "- |");
  // The marks may end right there, but not after it, and none is judged by a part of it.
  const auto blanks = [](size_t n) { return std::string(n, ' '); };
  check_enter(blanks(1022) + "- a|", blanks(1022) + "- a\n" + blanks(1022) + "- |");
  check_enter(blanks(1023) + "- a|", blanks(1023) + "- a\n|");
  check_enter(blanks(1022) + ">- a|", blanks(1022) + ">- a\n|");
  check_enter(blanks(1018) + "- [x] a|", blanks(1018) + "- [x] a\n" + blanks(1018) + "- [ ] |");
  check_enter(blanks(1019) + "- [x] a|", blanks(1019) + "- [x] a\n|");
  check_enter(blanks(1023) + ">123456789. a|", blanks(1023) + ">123456789. a\n|");
  check_enter(blanks(1020) + "- -" + blanks(16) + "-|", blanks(1020) + "- -" + blanks(16) + "-\n|");
  check_enter(blanks(1020) + "- - -|", blanks(1020) + "- - -\n|");
  check_enter(blanks(1013) + "123456789. a|", blanks(1013) + "123456789. a\n" + blanks(1013) + "123456790. |");
  check_enter(blanks(1014) + "123456789. a|", blanks(1014) + "123456789. a\n|");
}

// ---- MKD-75b: Tab and Shift+Tab, and undo with the selection -------------------------------------

namespace {
struct Marked {
  std::string text;
  uint64_t anchor, caret;
};
// '<' is the anchor and '|' the caret; without '<' there is no selection.
Marked marked(std::string_view s) {
  Marked m{std::string(s), 0, 0};
  const size_t a = m.text.find('<'), c = m.text.find('|');
  CHECK(c != std::string::npos);
  if (a == std::string::npos) {
    m.text.erase(c, 1);
    m.anchor = m.caret = c;
  } else {
    m.text.erase(std::max(a, c), 1);
    m.text.erase(std::min(a, c), 1);
    m.anchor = a - (c < a);
    m.caret = c - (a < c);
  }
  return m;
}
void check_state(const Editor& e, const Marked& want) {
  CHECK_EQ(all(e), want.text);
  CHECK_EQ(e.anchor(), want.anchor);
  CHECK_EQ(e.caret(), want.caret);
}
Editor open_marked(const Marked& m) {
  Editor e = open_text(m.text);
  e.set_caret(m.anchor, false);
  e.set_caret(m.caret, true);
  check_state(e, m);
  return e;
}
void check_edit(EditResult (Editor::*op)(), std::string_view before, std::string_view after) {
  const Marked was = marked(before), want = marked(after);
  Editor e = open_marked(was);
  CHECK((e.*op)() == EditResult::Ok);
  check_state(e, want);
  CHECK(e.undo());
  check_state(e, was);
  CHECK(!e.dirty());
  CHECK(!e.undo());  // it was one step
  CHECK(e.redo());
  check_state(e, want);
}
void check_no_edit(EditResult (Editor::*op)(), std::string_view at) {
  const Marked was = marked(at);
  Editor e = open_marked(was);
  CHECK((e.*op)() == EditResult::NoChange);
  check_state(e, was);
  CHECK(!e.dirty());
  CHECK(!e.undo());
}
}  // namespace

TEST(tab_indents_the_lines_of_a_selection) {
  check_edit(&Editor::tab, "a\nx<b\nc|d\ne", "a\n    x<b\n    c|d\ne");
  check_edit(&Editor::tab, "a\nx|b\nc<d\ne", "a\n    x|b\n    c<d\ne");
  check_edit(&Editor::tab, "<- a\n- b\n|- c", "<    - a\n    - b\n|- c");  // the last line is not in it
  check_edit(&Editor::tab, "|- a\n- b<", "|    - a\n    - b<");
  check_edit(&Editor::tab, "a <中| b", "    a <中| b");  // not replaced
  check_edit(&Editor::tab, "<a|", "<    a|");
}

TEST(tab_leaves_blank_lines_alone) {
  check_edit(&Editor::tab, "<a\n\n  \n>\n> \nb|", "<    a\n\n  \n>\n> \n    b|");
  check_no_edit(&Editor::tab, "<\n  \n|");
  check_edit(&Editor::tab, "<a\r\n\r\n\t\r\n> \r\nb|", "<    a\r\n\r\n\t\r\n> \r\n    b|");
}

TEST(tab_nests_a_list_item_from_its_marks) {
  check_edit(&Editor::tab, "- a\n- |", "- a\n    - |");
  check_edit(&Editor::tab, "- a\n- |b", "- a\n    - |b");
  check_edit(&Editor::tab, "- a\n|- b", "- a\n    |- b");
  check_edit(&Editor::tab, "1. [ ] |b", "    1. [ ] |b");
  check_edit(&Editor::tab, "> 2. |b", ">     2. |b");
  check_edit(&Editor::tab, "\xEF\xBB\xBF- |b", "\xEF\xBB\xBF    - |b");
  const std::string blanks(1022, ' ');  // the marks end at the limit, and behind it
  check_edit(&Editor::tab, blanks + "- |b", "    " + blanks + "- |b");
  check_edit(&Editor::tab, blanks + " - |b", blanks + " - \t|b");
}

TEST(tab_is_a_tab_elsewhere) {
  check_edit(&Editor::tab, "|", "\t|");
  check_edit(&Editor::tab, "a|b", "a\t|b");
  check_edit(&Editor::tab, "- a|", "- a\t|");
  check_edit(&Editor::tab, "> |a", "> \t|a");
  check_edit(&Editor::tab, "- - -|", "- - -\t|");
}

TEST(tab_goes_behind_quote_marks) {
  check_edit(&Editor::tab, "<> - a\n> > b\n>c|", "<>     - a\n> >     b\n>    c|");
  // What is selected stays selected, without the new blanks.
  check_edit(&Editor::tab, "> <foo|", ">     <foo|");
  check_edit(&Editor::tab, "> |foo<", ">     |foo<");
  check_edit(&Editor::tab, "<> |foo", "<> |    foo");
  check_edit(&Editor::tab, "<a\n> |foo", "<    a\n> |    foo");
  std::string deep;
  for (int i = 0; i < 30; ++i) deep += "> ";
  check_edit(&Editor::tab, "<" + deep + "a\n" + deep + "b|", "<" + deep + "    a\n" + deep + "    b|");
  check_edit(&Editor::outdent, "<>     - a\n> > \tb\n>  c|", "<> - a\n> > b\n> c|");
}

TEST(shift_tab_takes_one_level_away) {
  check_edit(&Editor::outdent, "    a|", "a|");
  check_edit(&Editor::outdent, "      a|", "  a|");
  check_edit(&Editor::outdent, "  a|", "a|");
  check_edit(&Editor::outdent, "\t\ta|", "\ta|");
  check_edit(&Editor::outdent, "  \ta|", "a|");
  check_edit(&Editor::outdent, "    \ta|", "\ta|");
  check_edit(&Editor::outdent, "  |  a", "|a");  // the caret was in what went away
  check_edit(&Editor::outdent, "    |", "|");
  check_edit(&Editor::outdent, "\t<a\nb\n  c|\n\td", "<a\nb\nc|\n\td");
  check_edit(&Editor::outdent, " <   a\n    b|", "<a\nb|");
  check_no_edit(&Editor::outdent, "a|");
  check_no_edit(&Editor::outdent, "<> a\nb\n|\tc");
}

TEST(indentation_keeps_line_ending_and_signature) {
  check_edit(&Editor::tab, "x\r\n<a\r\nb|\r\nc", "x\r\n<    a\r\n    b|\r\nc");
  check_edit(&Editor::outdent, "<  a\r\n\r\n  b\r\n|c", "<a\r\n\r\nb\r\n|c");
  Editor e = open_text("\xEF\xBB\xBF" "a");
  e.select_all();
  CHECK(e.tab() == EditResult::Ok);
  CHECK_EQ(all(e), std::string("\xEF\xBB\xBF    a"));
  CHECK_EQ(e.selected_text(), std::string("    a"));
  CHECK(e.outdent() == EditResult::Ok);
  CHECK_EQ(all(e), std::string("\xEF\xBB\xBF" "a"));
}

TEST(indentation_has_the_limit_of_a_paste) {
  std::string big(kMaxPasteBytes + 1, 'a');
  {  // one long line is only touched at its start
    Editor e = open_text(big);
    e.select_all();
    CHECK(e.tab() == EditResult::Ok);
    CHECK_EQ(e.buffer().size(), big.size() + 4);
  }
  big.append(2 << 20, 'a');  // the last line that changes starts behind the limit
  for (size_t i = 0; i < big.size(); i += 1 << 20) big[i] = '\n';
  Editor e = open_text(big);
  e.select_all();
  CHECK(e.tab() == EditResult::Rejected);
  CHECK(!e.dirty());
  CHECK_EQ(e.buffer().size(), big.size());
  // Nothing needs to go, but that is not looked for in a text of that size.
  CHECK(e.outdent() == EditResult::Rejected);
  // Short enough before, but not after.
  std::string lines;
  while (lines.size() < kMaxPasteBytes / 2) lines += "a\n";
  Editor f = open_text(lines);
  f.select_all();
  CHECK(f.tab() == EditResult::Rejected);
  CHECK(!f.dirty());
}

TEST(undo_and_redo_give_the_selection_back) {
  check_edit(&Editor::newline, "a<bc|d", "a\n|d");
  check_edit(&Editor::newline, "a|bc<d", "a\n|d");
  check_edit(&Editor::backspace, "a<bc|d", "a|d");
  check_edit(&Editor::backspace, "ab|c", "a|c");
  check_edit(&Editor::delete_forward, "a|bc", "a|c");
  Editor e = open_marked(marked("a<bc|d"));
  CHECK(e.insert("X") == EditResult::Ok);
  CHECK(e.insert("Y") == EditResult::Ok);
  e.move_doc_start(false);
  CHECK(e.undo());
  check_state(e, marked("aX|d"));
  CHECK(e.undo());
  check_state(e, marked("a<bc|d"));
  e.move_doc_start(false);
  CHECK(e.redo());
  check_state(e, marked("aX|d"));
}

// ---- MKD-75c: pairs of brackets and quotes ------------------------------------------------------

namespace {
void check_type(char c, std::string_view before, std::string_view after) {
  const Marked was = marked(before), want = marked(after);
  Editor e = open_marked(was);
  const EditResult result = e.type(std::string_view(&c, 1));
  check_state(e, want);
  if (was.text == want.text) {  // over a closing one
    CHECK(result == EditResult::NoChange);
    CHECK(!e.dirty());
    CHECK(!e.undo());
    return;
  }
  CHECK(result == EditResult::Ok);
  CHECK(e.undo());
  check_state(e, was);
  CHECK(!e.dirty());
  CHECK(!e.undo());  // it was one step
  CHECK(e.redo());
  check_state(e, want);
}
std::string typed(std::string_view keys) {
  Editor e = open_text("");
  for (char c : keys) e.type(std::string_view(&c, 1));
  return all(e);
}
}  // namespace

TEST(brackets_and_quotes_are_closed) {
  check_type('(', "|", "(|)");
  check_type('[', "a|", "a[|]");
  check_type('{', "a| b", "a{|} b");
  check_type('(', "a|\tb", "a(|)\tb");
  check_type('(', "a|\nb", "a(|)\nb");
  check_type('(', "a|\r\nb", "a(|)\r\nb");
  check_type('[', "(|)", "([|])");
  check_type('(', "{[|]}", "{[(|)]}");
  check_type('(', "中|", "中(|)");
  check_type('(', "{|}", "{(|)}");
  check_type('"', "[|]", "[\"|\"]");
  check_type('"', "{|}", "{\"|\"}");
  check_type('"', "|", "\"|\"");
  check_type('"', "a |", "a \"|\"");
  check_type('`', "a\n|\nb", "a\n`|`\nb");
  check_type('`', "\t|", "\t`|`");
  check_type('"', "(|)", "(\"|\")");
  check_type('"', "\xEF\xBB\xBF|", "\xEF\xBB\xBF\"|\"");
}

TEST(brackets_and_quotes_stay_single) {
  check_type('(', "|a", "(|a");
  check_type('(', "|中", "(|中");
  check_type('(', "|\"", "(|\"");
  check_type('"', "a|", "a\"|");
  check_type('"', "中|", "中\"|");
  check_type('"', ")|", ")\"|");
  check_type('"', "|a", "\"|a");
  check_type('\'', "|", "'|");
  check_type('*', "|", "*|");
  check_type(')', "|", ")|");
  check_type('(', "\\|", "\\(|");
  check_type('"', "\\|", "\\\"|");
}

TEST(closing_ones_are_passed) {
  check_type(')', "(a|)", "(a)|");
  check_type(']', "[|]b", "[]|b");
  check_type('}', "|}", "}|");
  check_type('"', "\"a |\"", "\"a \"|");
  check_type('`', "`|`", "``|");
  check_type(')', "(a|])", "(a)|])");
  check_type(')', "(\\|)", "(\\)|");  // also behind a backslash: `C:\`
  check_type('\'', "'|'", "''|'");
  check_type(')', "(a|\n)", "(a)|\n)");
}

TEST(a_selection_in_a_line_is_wrapped) {
  check_type('(', "a<bc|d", "a(<bc|)d");
  check_type('[', "|中<", "[|中<]");
  check_type('{', "<a|", "{<a|}");
  check_type('"', "a<b|", "a\"<b|\"");
  check_type('`', "a<b|c", "a`<b|`c");
  check_type('*', "*<b|*", "**<b|**");
  check_type('_', "<b|", "_<b|_");
  check_type('~', "<b|", "~<b|~");
  check_type('(', "\\<b|", "\\(<b|)");
  check_type(')', "(<b|)", "()|)");     // no opening one: replaced
  check_type('\'', "<b|", "'|");
  check_type('x', "<b|", "x|");
  check_type('*', "<a\nb|", "*|");      // over lines: replaced
  check_type('(', "<a\r\n|b", "(|b");
}

TEST(backspace_takes_an_empty_pair) {
  check_edit(&Editor::backspace_pair, "a(|)b", "a|b");
  check_edit(&Editor::backspace_pair, "[|]", "|");
  check_edit(&Editor::backspace_pair, "{|}", "|");
  check_edit(&Editor::backspace_pair, "\"|\"", "|");
  check_edit(&Editor::backspace_pair, "`|`", "|");
  check_edit(&Editor::backspace_pair, "([|])", "(|)");
  check_edit(&Editor::backspace_pair, "(|]", "|]");
  check_edit(&Editor::backspace_pair, "(a|)", "(|)");
  check_edit(&Editor::backspace_pair, "()|", "(|");
  check_edit(&Editor::backspace_pair, "*|*", "|*");
  check_edit(&Editor::backspace_pair, "\\(|)", "\\|)");
  check_edit(&Editor::backspace_pair, "(|\n)", "|\n)");
  check_edit(&Editor::backspace_pair, "<(|)", "|)");
  check_edit(&Editor::backspace_pair, "中|", "|");
  check_edit(&Editor::backspace_pair, "\xEF\xBB\xBF(|)", "\xEF\xBB\xBF|");
  check_no_edit(&Editor::backspace_pair, "|)");
}

TEST(typing_a_whole_text_gives_that_text) {
  for (std::string_view text : {"```", "- [ ] a", "[a](b)", "![a](b \"c\")", "f(g(x), [y])", "say \"a b\" and `c d`", "\\(a\\)",
                                "it's", "`C:\\`", "\"C:\\dir\\\"", "(\\)", "{\"re\": \"\\\\\"}", "\"say \\\"hi\\\"\"", "**b** _i_ ~~s~~", "((a))", "{\"a\": [1, 2]}"})
    CHECK_EQ(typed(text), std::string(text));
}

TEST(a_huge_selection_is_not_wrapped) {
  std::string big(kMaxPasteBytes, 'a');
  Editor most = open_text(big);
  most.select_all();
  CHECK(most.type("*") == EditResult::Ok);
  big += 'a';
  Editor e = open_text(big);
  e.select_all();
  CHECK(e.type("*") == EditResult::Rejected);
  CHECK(!e.dirty());
  CHECK(e.has_selection());
}

// ---- MKD-75d: code blocks -----------------------------------------------------------------------

TEST(a_code_block_takes_the_place_of_a_blank_line) {
  check_edit(&Editor::insert_code_block, "|", "```\n|\n```");
  check_edit(&Editor::insert_code_block, "a\n|\nb", "a\n```\n|\n```\nb");
  check_edit(&Editor::insert_code_block, "a\n |  \nb", "a\n   ```\n   |\n   ```\nb");
  check_edit(&Editor::insert_code_block, "> |", "> ```\n> |\n> ```");
  check_edit(&Editor::insert_code_block, ">|\nb", ">```\n>|\n>```\nb");
  check_edit(&Editor::insert_code_block, "a\r\n|\r\nb", "a\r\n```\r\n|\r\n```\r\nb");
  check_edit(&Editor::insert_code_block, "\xEF\xBB\xBF|", "\xEF\xBB\xBF```\n|\n```");
}

TEST(a_code_block_goes_below_a_line_with_text) {
  check_edit(&Editor::insert_code_block, "a|b", "ab\n```\n|\n```");
  check_edit(&Editor::insert_code_block, "|ab\nc", "ab\n```\n|\n```\nc");
  check_edit(&Editor::insert_code_block, "a\r\n中|\r\nc", "a\r\n中\r\n```\r\n|\r\n```\r\nc");
  check_edit(&Editor::insert_code_block, "  > a|", "  > a\n  > ```\n  > |\n  > ```");
  check_edit(&Editor::insert_code_block, "- a|\n- b", "- a\n  ```\n  |\n  ```\n- b");
  check_edit(&Editor::insert_code_block, " 10.  a|", " 10.  a\n      ```\n      |\n      ```");
  check_edit(&Editor::insert_code_block, "-\ta|", "-\ta\n \t```\n \t|\n \t```");
  check_edit(&Editor::insert_code_block, "- [ ] a|", "- [ ] a\n  ```\n  |\n  ```");
  check_edit(&Editor::insert_code_block, "> - a|", "> - a\n>   ```\n>   |\n>   ```");
  check_edit(&Editor::insert_code_block, "- a\n- |", "- a\n- \n  ```\n  |\n  ```");  // an empty item is no blank line
  check_edit(&Editor::insert_code_block, "- - -|", "- - -\n```\n|\n```");
  check_edit(&Editor::insert_code_block, "````|", "````\n```\n|\n```");
}

TEST(a_code_block_goes_around_the_selected_lines) {
  check_edit(&Editor::insert_code_block, "x\na<b\nc|d\ny", "x\n```\na<b\nc|d\n```\ny");
  check_edit(&Editor::insert_code_block, "a|b<", "```\na|b<\n```");
  check_edit(&Editor::insert_code_block, "<a\n|b", "```\n<a\n|```\nb");
  check_edit(&Editor::insert_code_block, "<a\r\nb|\r\nc", "```\r\n<a\r\nb|\r\n```\r\nc");
  check_edit(&Editor::insert_code_block, "<  a\n    b|", "  ```\n<  a\n    b|\n  ```");
  check_edit(&Editor::insert_code_block, "<> a\n> b|", "> ```\n<> a\n> b|\n> ```");
  check_edit(&Editor::insert_code_block, "<- a\n- b|", "```\n<- a\n- b|\n```");  // a list as text
  check_edit(&Editor::insert_code_block, "<\n|", "```\n<\n|```\n");
  check_edit(&Editor::insert_code_block, "\xEF\xBB\xBF<a|", "\xEF\xBB\xBF```\n<a|\n```");
}

TEST(a_code_block_around_indented_code_starts_at_the_margin) {
  check_edit(&Editor::insert_code_block, "<    int x;\n    int y;|", "```\n<    int x;\n    int y;|\n```");
  check_edit(&Editor::insert_code_block, "a\n\n<\tint x;|\nb", "a\n\n```\n<\tint x;|\n```\nb");
  check_edit(&Editor::insert_code_block, "<>     x|", "> ```\n<>     x|\n> ```");
  check_edit(&Editor::insert_code_block, "    x|", "    x\n```\n|\n```");
  check_edit(&Editor::insert_code_block, "a\n    |", "a\n```\n|\n```");
  check_edit(&Editor::insert_code_block, "    - x|", "    - x\n```\n|\n```");
  check_edit(&Editor::insert_code_block, "- a\n\nb\n\n<    x|", "- a\n\nb\n\n```\n<    x|\n```");  // the list has ended
  check_edit(&Editor::insert_code_block, "   <x|", "   ```\n   <x|\n   ```");  // three are no code
  check_edit(&Editor::insert_code_block, "    - a\n    - b|", "    - a\n    - b\n```\n|\n```");  // no deeper than the one above
  check_edit(&Editor::insert_code_block, ">   a|", ">   a\n>   ```\n>   |\n>   ```");  // two columns behind the mark's own blank
  // In a list item the same blanks are its indentation.
  check_edit(&Editor::insert_code_block, "\xEF\xBB\xBF- a\n    - b|", "\xEF\xBB\xBF- a\n    - b\n      ```\n      |\n      ```");
  check_edit(&Editor::insert_code_block, "- a\n    - b|", "- a\n    - b\n      ```\n      |\n      ```");
  check_edit(&Editor::insert_code_block, "1. a\n\n   c\n\n<    x|", "1. a\n\n   c\n\n    ```\n<    x|\n    ```");
  check_edit(&Editor::insert_code_block, "- a\n\t|", "- a\n\t```\n\t|\n\t```");
  check_edit(&Editor::insert_code_block, "   - a\n\t|", "   - a\n\t```\n\t|\n\t```");
  check_edit(&Editor::insert_code_block, "> - a\n>     |", "> - a\n>     ```\n>     |\n>     ```");
  std::string far = "- a\n";
  for (int i = 0; i < 99; ++i) far += "\n";
  check_edit(&Editor::insert_code_block, far + "    |", far + "    ```\n    |\n    ```");
  check_edit(&Editor::insert_code_block, far + "\n    |", far + "\n```\n|\n```");
}

TEST(a_code_block_has_a_longer_fence_than_its_text) {
  check_edit(&Editor::insert_code_block, "<```\na\n```|", "````\n<```\na\n```|\n````");
  check_edit(&Editor::insert_code_block, "<a\n  `````c\n````|", "``````\n<a\n  `````c\n````|\n``````");
  check_edit(&Editor::insert_code_block, "<> ```\n> a|", "> ````\n<> ```\n> a|\n> ````");
  check_edit(&Editor::insert_code_block, "<``a``\nb ````|", "```\n<``a``\nb ````|\n```");
  check_edit(&Editor::insert_code_block, "<- `````|", "```\n<- `````|\n```");
  const std::string run(40, '`');
  check_edit(&Editor::insert_code_block, "<" + run + "|", run + "`\n<" + run + "|\n" + run + "`");
}

TEST(a_code_block_has_limits) {
  std::string big(kMaxPasteBytes, 'a');
  big[10] = '\n';
  Editor most = open_text(big);
  most.select_all();
  CHECK(most.insert_code_block() == EditResult::Ok);
  CHECK_EQ(most.buffer().size(), big.size() + 8);
  big += 'a';
  Editor e = open_text(big);
  e.select_all();
  CHECK(e.insert_code_block() == EditResult::Rejected);
  CHECK(!e.dirty());
  // The lines count, not what is selected of them; and nothing is counted without a selection.
  Editor line = open_text(std::string(kMaxPasteBytes + 1, 'a'));
  line.move_right(true);
  CHECK(line.insert_code_block() == EditResult::Rejected);
  line.move_doc_end(false);
  CHECK(line.insert_code_block() == EditResult::Ok);
  CHECK_EQ(line.buffer().size(), kMaxPasteBytes + 10);
  const std::string blanks(1022, ' '), more = blanks + "  ";
  check_edit(&Editor::insert_code_block, ">" + blanks + " a|", ">" + blanks + " a\n> ```\n> |\n> ```");  // indented code
  check_edit(&Editor::insert_code_block, "- a\n" + more + "b|", "- a\n" + more + "b\n" + more + "```\n" + more + "|\n" + more + "```");
  check_edit(&Editor::insert_code_block, "- a\n" + more + " b|", "- a\n" + more + " b\n```\n|\n```");
  check_edit(&Editor::insert_code_block, "- a\n" + blanks + "- b|", "- a\n" + blanks + "- b\n" + more + "```\n" + more + "|\n" + more + "```");
}

// ---- MKD-56: typed words and repeated deletes are one step -----------------------------------------

namespace {
void type_all(Editor& e, std::string_view text) {  // a character at a time, as the keyboard gives them
  for (size_t i = 0; i < text.size();) {
    size_t n = 1;
    while (i + n < text.size() && (static_cast<unsigned char>(text[i + n]) & 0xC0) == 0x80) ++n;
    CHECK(e.type(text.substr(i, n)) != EditResult::Rejected);
    i += n;
  }
}
// The texts that undo goes back through, the newest first; then redo must return the same way.
std::vector<std::string> steps(Editor& e) {
  std::vector<std::string> back{all(e)};
  while (e.undo()) back.push_back(all(e));
  for (size_t i = back.size() - 1; i-- > 0;) {
    CHECK(e.redo());
    CHECK_EQ(all(e), back[i]);
  }
  CHECK(!e.redo());
  back.erase(back.begin());
  return back;
}
using Steps = std::vector<std::string>;
}  // namespace

TEST(undo_steps_are_words_and_clauses) {
  Editor e = open_text("");
  type_all(e, "one two  three");
  CHECK(steps(e) == (Steps{"one two  ", "one ", ""}));
  CHECK(e.undo() && e.undo() && e.undo() && !e.dirty());
  type_all(e, "今天，天气🙂好。明天");
  CHECK(steps(e) == (Steps{"今天，天气🙂好。", "今天，", ""}));
  Editor marks = open_text("");
  type_all(marks, "他说：“好（对）”然后—再《书》走,x");
  CHECK(steps(marks) == (Steps{"他说：“好（对）”然后—再《书》", "他说：“好（对）”然后—", "他说：“好（对）”", "他说：", ""}));
  Editor lead = open_text("");
  type_all(lead, "  x");
  CHECK(steps(lead) == (Steps{"  ", ""}));
}

TEST(undo_steps_of_repeated_deletes) {
  Editor e = open_text("abc 🙂def");
  e.move_doc_end(false);
  for (int i = 0; i < 5; ++i) CHECK(e.backspace() == EditResult::Ok);
  CHECK_EQ(all(e), "abc");
  CHECK(e.undo());
  CHECK_EQ(all(e), "abc 🙂def");
  CHECK_EQ(e.caret(), 11u);
  CHECK(!e.undo());
  CHECK(e.redo());
  CHECK_EQ(e.caret(), 3u);
  CHECK(e.undo());
  e.move_doc_start(false);
  for (int i = 0; i < 4; ++i) CHECK(e.delete_forward() == EditResult::Ok);
  CHECK(e.backspace() == EditResult::NoChange);
  CHECK(e.delete_forward() == EditResult::Ok);
  CHECK(steps(e) == (Steps{"abc 🙂def"}));
  Editor both = open_text("abcd");
  both.set_caret(2, false);
  both.backspace();
  both.delete_forward();
  type_all(both, "x");
  both.backspace();
  CHECK(steps(both) == (Steps{"axd", "ad", "acd", "abcd"}));
}

TEST(undo_steps_end_where_something_else_happens) {
  const auto between = [](auto&& act, Steps want) {
    Editor e = open_text("");
    type_all(e, "ab");
    act(e);
    type_all(e, "cd");
    CHECK(steps(e) == want);
  };
  between([](Editor& e) { e.move_left(false), e.move_right(false); }, {"ab", ""});
  between([](Editor& e) { e.set_caret(2, false); }, {"ab", ""});
  between([](Editor& e) { e.select_all(), e.set_caret(2, false); }, {"ab", ""});
  between([](Editor& e) { e.undo(), e.redo(); }, {"ab", ""});
  between([](Editor& e) { e.mark_saved(); }, {"ab", ""});
  between([](Editor& e) { e.insert("P"); }, {"abP", "ab", ""});
  between([](Editor& e) { e.newline(); }, {"ab\n", "ab", ""});
  between([](Editor& e) { e.newline_continued(); }, {"ab\n", "ab", ""});
  between([](Editor& e) { e.tab(); }, {"ab\t", "ab", ""});
  between([](Editor& e) { e.type("("); }, {"ab()", "ab", ""});
  between([](Editor& e) { e.type("("), e.type(")"); }, {"ab()", "ab", ""});
  between([](Editor& e) { e.type("("), e.backspace_pair(); }, {"ab", "ab()", "ab", ""});
  between([](Editor& e) { e.find("a", true, true), e.set_caret(2, false); }, {"ab", ""});
  Editor column = open_text("xx\n");  // up and down between two lines; in a single one they go to its ends
  column.move_doc_end(false);
  type_all(column, "ab");
  column.move_up(false);
  column.move_down(false);
  CHECK_EQ(column.caret(), 5u);
  type_all(column, "c");
  CHECK(steps(column) == (Steps{"xx\nab", "xx\n"}));
}

TEST(undo_steps_start_with_the_replaced_selection) {
  Editor e = open_marked(marked("a<bc|d"));
  type_all(e, "xy z");
  CHECK(e.undo());
  check_state(e, marked("axy |d"));
  CHECK(e.undo());
  check_state(e, marked("a<bc|d"));
  CHECK(!e.dirty());
  CHECK(e.redo());
  check_state(e, marked("axy |d"));
}

TEST(undo_steps_keep_the_saved_text_reachable) {
  Editor e = open_text("");
  type_all(e, "ab");
  e.mark_saved();
  type_all(e, "cd");
  CHECK(e.undo());
  CHECK_EQ(all(e), "ab");
  CHECK(!e.dirty());
  CHECK(e.undo());
  CHECK(e.dirty());
  CHECK(e.redo());
  CHECK(!e.dirty());
  e.backspace();
  e.mark_saved();
  e.backspace();
  CHECK(e.undo());
  CHECK(!e.dirty());
}

TEST(undo_steps_report_one_span) {  // what the draft, the colours and the counts follow
  std::mt19937 random(56);
  for (int round = 0; round < 200; ++round) {
    Editor e = open_text("start 正文 (x)\r\nline");
    const std::string first = all(e);
    std::string before = first;
    uint64_t revision = e.revision();
    for (int i = 0; i < 80; ++i) {
      const auto pick = random() % 14;
      bool moved = false;
      EditResult result = EditResult::NoChange;
      switch (pick) {
        case 0: e.set_caret(random() % (e.buffer().size() + 1), random() % 3 == 0); break;
        case 1: e.move_left(false); break;
        case 2: moved = e.undo(); break;
        case 3: moved = e.redo(); break;
        case 4: result = e.insert("贴 p"); break;
        case 5: result = e.newline(); break;
        case 6: case 7: result = e.backspace(); break;
        case 8: result = e.delete_forward(); break;
        case 9: result = e.type(" "); break;
        case 10: result = e.type("，"); break;
        case 11: result = e.type("("); break;
        default: result = e.type(random() % 2 ? "k" : "字"); break;
      }
      const std::string now = all(e);
      if (moved || result == EditResult::Ok) {
        CHECK_EQ(e.revision(), revision + 1);
        const auto span = *e.last_edit();
        CHECK_EQ(before.substr(0, span.start) + now.substr(span.start, span.inserted) + before.substr(span.start + span.removed), now);
        CHECK(e.dirty() || now == first);
      } else {
        CHECK_EQ(now, before);
      }
      before = now;
      revision = e.revision();
    }
    const std::string last = all(e);
    int back = 0;
    while (e.undo()) ++back;
    CHECK_EQ(all(e), first);
    CHECK(!e.dirty());
    while (back-- > 0) CHECK(e.redo());
    CHECK_EQ(all(e), last);
  }
}
