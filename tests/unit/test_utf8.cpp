#include "buffer/hash.hpp"
#include "buffer/utf8.hpp"
#include "test.hpp"

using namespace markdow;

TEST(utf8_boundary) {
  const std::string_view s = "a\xE4\xB8\xAD";  // "a中"
  CHECK(is_char_boundary(s, 0));
  CHECK(is_char_boundary(s, 1));
  CHECK(!is_char_boundary(s, 2));
  CHECK(!is_char_boundary(s, 3));
  CHECK(is_char_boundary(s, 4));
}

TEST(utf8_validity) {
  CHECK(is_valid_utf8("\xE4\xB8\xAD\xF0\x9F\x98\x80"));  // 中😀
  CHECK(is_valid_utf8(""));
  CHECK(!is_valid_utf8("\xC3"));                // truncated
  CHECK(!is_valid_utf8("\xED\xA0\x80"));        // surrogate
  CHECK(!is_valid_utf8(std::string_view("\xC0\x80", 2)));  // overlong NUL
  CHECK(!is_valid_utf8("\xF4\x90\x80\x80"));    // > U+10FFFF
  CHECK(!is_valid_utf8("\x80"));                // lone continuation
}

TEST(hash_known_vector) {
  CHECK_EQ(fnv1a64(""), 0xcbf29ce484222325ull);
  CHECK_EQ(fnv1a64("a"), 0xaf63dc4c8601ec8cull);
  CHECK_EQ(fnv1a64("b", fnv1a64("a")), fnv1a64("ab"));
}
