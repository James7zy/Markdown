// LineText (spec MKD-50 part 1): UTF-8 line <-> UTF-16 units for the view.
#include "editor/line_text.hpp"
#include "test.hpp"

using namespace markdow;

TEST(line_text_maps_ascii_cjk_and_surrogate_pairs) {
  const std::string s = "a中😀b";  // 1 + 3 + 4 + 1 bytes
  const LineText t = decode_line(s);
  CHECK(t.text == u"a中😀b");
  CHECK_EQ(t.text.size(), 5u);
  CHECK_EQ(t.byte_at.size(), 6u);  // one per unit plus the end
  if (t.byte_at.size() != 6u) return;
  CHECK_EQ(t.byte_at[0], 0u);
  CHECK_EQ(t.byte_at[1], 1u);
  CHECK_EQ(t.byte_at[2], 4u);
  CHECK_EQ(t.byte_at[3], 4u);  // both halves of the pair start at the emoji
  CHECK_EQ(t.byte_at[4], 8u);
  CHECK_EQ(t.byte_at[5], 9u);
  CHECK_EQ(t.unit_of(0), 0u);
  CHECK_EQ(t.unit_of(4), 2u);
  CHECK_EQ(t.unit_of(8), 4u);
  CHECK_EQ(t.unit_of(9), 5u);
}

TEST(line_text_shows_invalid_bytes_as_replacement) {
  const LineText t = decode_line("a\xff" "b\xe4\xb8");  // stray byte and a truncated sequence
  const char16_t want[] = {u'a', 0xFFFD, u'b', 0xFFFD, 0xFFFD, 0};  // one U+FFFD per invalid byte
  CHECK(t.text == want);
  CHECK(!t.byte_at.empty() && t.byte_at.back() == 5u);
}

TEST(line_text_encodes_utf16_back_to_utf8) {
  CHECK(encode_utf8(u"a中😀") == "a中😀");
  CHECK(encode_utf8(u"x\xD800y") == "x\xEF\xBF\xBDy");  // lone surrogate becomes U+FFFD
}
