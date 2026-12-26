// MKD-77: the counting rules of docs/specs/mkd-77-statistics.md, each sample counted by hand.
#include "buffer/byte_source.hpp"
#include "editor/text_stats.hpp"
#include "test.hpp"

using namespace markdow;

namespace {
TextStats count(std::string_view text, size_t block = 1u << 20) {
  TextCounter c;
  for (size_t i = 0; i < text.size(); i += block) c.feed(text.substr(i, block));
  return c.stats();
}
bool is(std::string_view text, uint64_t han, uint64_t words, uint64_t chars, uint64_t crlf, uint64_t lf) {
  const TextStats want{han, words, chars, crlf, lf};
  bool ok = true;
  for (size_t block : {size_t{1}, size_t{2}, size_t{3}, size_t{5}, size_t{1} << 20}) ok &= count(text, block) == want;
  return ok;
}
}  // namespace

TEST(stats_han_words_and_characters) {
  // Extensions C and G, and the supplement of compatibility characters.
  CHECK(is("\xF0\xAA\x9C\x80\xF0\xB0\x80\x80\xF0\xAF\xA0\x80", 3, 0, 3, 0, 0));
  CHECK(is("e\xEF\xAC\x83" "cient n\xC2\xBA \xC9\x99", 0, 3, 12, 0, 0));  // a ligature as copied from a PDF, an ordinal, a schwa
  CHECK(is("\xC2\xBA \xE2\xB1\xA0 \xEA\x9C\xB2", 0, 3, 5, 0, 0));  // an ordinal alone, extended Latin C and D
  CHECK(is("", 0, 0, 0, 0, 0));
  CHECK(is("你好，world!", 2, 1, 9, 0, 0));
  CHECK(is("# 标题 one two\n正文", 4, 2, 14, 0, 1));
  CHECK(is("かな 한글 〇𠮷\xEF\xA4\x80", 3, 0, 9, 0, 0));  // kana and hangul are no Han; zero, extension B and compatibility are
  CHECK(is("😀👨‍👩‍👧", 0, 0, 6, 0, 0));        // a family is five code points
}

TEST(stats_what_a_word_is) {
  CHECK(is("don't re-use it’s", 0, 3, 17, 0, 0));
  CHECK(is("snake_case", 0, 2, 10, 0, 0));
  CHECK(is("2026 3.14 x86 3D", 0, 2, 16, 0, 0));
  CHECK(is("a--b c- -d '", 0, 4, 12, 0, 0));
  CHECK(is("café naïve Ｗｉｄｅ × ÷", 0, 3, 19, 0, 0));
  CHECK(is("e\xCC\x81t\xC3\xA9", 0, 1, 4, 0, 0));  // a combining accent does not split
  CHECK(is("中a中b", 2, 2, 4, 0, 0));
}

TEST(stats_line_breaks) {
  CHECK(is("a\r\nb\nc\rd", 0, 4, 5, 1, 1));  // a lone CR is a character
  CHECK(is("\n\n\r\n", 0, 0, 0, 1, 2));
  CHECK(is("\r\r\n", 0, 0, 1, 1, 0));
}

TEST(stats_skip_the_byte_order_mark_and_stop_when_told) {
  const auto text = memory_source("\xEF\xBB\xBF中a");
  std::atomic_bool stop{false};
  const auto got = count_text(*text, 3, stop);
  CHECK(got && *got == (TextStats{1, 1, 2, 0, 0}));
  stop = true;
  CHECK(count_text(*text, 3, stop).error() == StatsError::Cancelled);
  struct Bad : ByteSource {
    uint64_t size() const override { return 10; }
    bool read_at(uint64_t, std::span<char>) const override { return false; }
  } bad;
  stop = false;
  CHECK(count_text(bad, 0, stop).error() == StatsError::ReadFailed);
}
