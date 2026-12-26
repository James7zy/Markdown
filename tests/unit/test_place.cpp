// MKD-80a: where the user was in a file, and what that means for the file as it is now.
#include "buffer/byte_source.hpp"
#include "buffer/piece_tree.hpp"
#include "editor/place.hpp"
#include "test.hpp"

using namespace markdow;

namespace {
Editor open_text(std::string_view text) {
  Editor e([] { return std::make_unique<PieceTree>(8); });
  CHECK(e.open(memory_source(std::string(text))));
  return e;
}
const platform::FileVersion kDisk{platform::FileState::Present, 1, 2, 30, 4};
}  // namespace

TEST(place_is_exact_for_the_same_content) {
  Editor e = open_text("a\nb中c\nd\n");
  e.set_caret(6, false);  // behind the 中
  const Place p = place_of(e, 1, 3, kDisk);
  CHECK(!p.in_reading);
  Editor again = open_text("a\nb中c\nd\n");
  const ViewTop top = go_to_spot(again, p.source, same_content(p, kDisk));
  CHECK_EQ(again.caret(), 6u);
  CHECK(!again.has_selection());
  CHECK_EQ(top.line, 1u);
  CHECK_EQ(top.row, 3u);
  CHECK(top.same);
  CHECK(!again.dirty());
}

TEST(place_keeps_only_the_line_when_the_file_changed) {
  Editor e = open_text("a\nbbbb\nc\nd\n");
  e.set_caret(5, false);
  const Place p = place_of(e, 2, 3, kDisk);
  for (int what = 0; what < 5; ++what) {
    platform::FileVersion now = kDisk;
    if (what == 0) now.size = 31;
    if (what == 1) now.modified = 5;
    if (what == 2) now.file = 3;
    if (what == 3) now.volume = 2;
    if (what == 4) now.state = platform::FileState::Unavailable;
    Editor other = open_text("中文\n中文\nc\nd\n");
    const ViewTop top = go_to_spot(other, p.source, same_content(p, now));
    CHECK_EQ(other.caret(), 7u);
    CHECK_EQ(top.line, 2u);
    CHECK_EQ(top.row, 0u);
    CHECK(!top.same);
  }
}

TEST(place_of_unsaved_text_is_not_exact) {
  Editor e = open_text("a\nb\n");
  e.set_caret(3, false);
  e.insert("xyz");
  const Place p = place_of(e, 0, 2, kDisk);  // the changes are thrown away afterwards
  Editor disk = open_text("a\nb\n");
  const ViewTop top = go_to_spot(disk, p.source, same_content(p, kDisk));
  CHECK_EQ(disk.caret(), 2u);
  CHECK_EQ(top.row, 0u);
}

TEST(place_in_a_shorter_or_empty_file_is_its_last_line) {
  Editor e = open_text("a\nb\nc\nd\ne");
  e.move_doc_end(false);
  const Place p = place_of(e, 3, 0, kDisk);
  auto now = kDisk;
  now.size = 3;
  Editor shorter = open_text("a\nb");
  CHECK_EQ(go_to_spot(shorter, p.source, same_content(p, now)).line, 1u);
  CHECK_EQ(shorter.caret(), 2u);
  Editor empty = open_text("");
  CHECK_EQ(go_to_spot(empty, p.source, same_content(p, now)).line, 0u);
  CHECK_EQ(empty.caret(), 0u);
  Editor bom = open_text("\xEF\xBB\xBF");
  go_to_spot(bom, p.source, same_content(p, now));
  CHECK_EQ(bom.caret(), 3u);  // never before the mark
}

TEST(place_never_lands_inside_a_character_or_line_break) {
  // The same version by accident, or a damaged record: the offset is only a wish.
  Place p = place_of(open_text("abcdefgh"), 0, 0, kDisk);
  p.source.caret = 2;
  Editor emoji = open_text("😀x");
  go_to_spot(emoji, p.source, same_content(p, kDisk));
  CHECK_EQ(emoji.caret(), 0u);
  Editor crlf = open_text("a\r\nb");
  go_to_spot(crlf, p.source, same_content(p, kDisk));
  CHECK_EQ(crlf.caret(), 1u);
  p.source = {~0ull, ~0ull, ~0ull, ~0ull};
  Editor end = open_text("a\nb");
  const ViewTop top = go_to_spot(end, p.source, same_content(p, kDisk));
  CHECK_EQ(end.caret(), 3u);
  CHECK_EQ(top.line, 1u);
}

TEST(place_bytes_survive_and_damaged_ones_are_refused) {
  Editor e = open_text("a\nb");
  Place p = place_of(e, 1, 2, kDisk);
  p.used = 77;
  p.in_reading = 1;
  p.reading = {3, 2, 1, 4};
  const std::string bytes = encode_place(p);
  const auto back = decode_place(bytes);
  CHECK(back && *back == p);
  CHECK(!decode_place(""));
  CHECK(!decode_place(bytes.substr(1)));
  CHECK(!decode_place(bytes + "x"));
  std::string newer = bytes;
  ++newer[0];
  CHECK(!decode_place(newer));
}
