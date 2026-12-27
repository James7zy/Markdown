// MKD-27: characters as a reader sees them, docs/specs/mkd-27-graphemes.md.
#include <chrono>
#include <memory>
#include <string>
#include <vector>

#include "buffer/byte_source.hpp"
#include "buffer/piece_tree.hpp"
#include "editor/editor.hpp"
#include "editor/graphemes.hpp"
#include "test.hpp"

using namespace markdow;

namespace {
Editor open_text(std::string_view text) {
  Editor e([] { return std::make_unique<PieceTree>(8); });
  CHECK(e.open(memory_source(std::string(text))));
  return e;
}
std::string all(const Editor& e) { return e.buffer().read(0, e.buffer().size()); }
constexpr const char* kOne[] = {"👨‍👩‍👧", "👍🏽", "🇨🇳", "1️⃣", "❤️", "e\u0301", "a\u0323\u0302", "क्षि", "กำ", "\u1112\u1161\u11AB", "한", "中", "😀", "x", "\r\n"};
struct Sample { std::string_view text, lengths; };
template <size_t N, size_t M> constexpr Sample sample(const char (&a)[N], const char (&b)[M]) { return {{a, N - 1}, {b, M - 1}}; }
}  // namespace

TEST(graphemes_are_one_character) {
  for (const std::string one : kOne) {
    CHECK_EQ(grapheme_end(one), one.size());
    CHECK_EQ(grapheme_end(one + "b"), one.size());
    CHECK_EQ(last_grapheme("a" + one), 1u);
  }
  CHECK_EQ(grapheme_end(""), 0u);
  CHECK_EQ(grapheme_end("\xE4\xB8"), 1u);              // cut off
  CHECK_EQ(grapheme_end("🇨🇳🇺🇸"), 8u);                  // two flags
  CHECK_EQ(grapheme_end("👨👩"), 4u);                   // no joiner
  CHECK_EQ(grapheme_end("क\u094D\u200Cष"), 9u);        // kept apart on purpose
}

TEST(graphemes_join_consonants_by_a_virama) {
  for (const std::string one : {"क\u094Dष", "ক\u09CDষ", "ક\u0ACDષ", "କ\u0B4Dଷ", "క\u0C4Dష", "ക\u0D4D\u0D3A"}) CHECK_EQ(grapheme_end(one), 9u);
  CHECK_EQ(grapheme_end("किष"), 6u);  // a vowel sign, no virama
  CHECK_EQ(grapheme_end("क\u0941ष"), 6u);
  CHECK_EQ(grapheme_end("क\u094Da"), 6u);
}

TEST(graphemes_as_perl_cuts_them) {
  const struct { Sample s; } samples[] = {
#define S(a, b) {sample(a, b)}
#include "grapheme_samples.inc"
#undef S
  };
  size_t clusters = 0;
  for (const auto& [s] : samples) {
    std::string_view rest = s.text;
    std::vector<uint64_t> ends;
    for (const char n : s.lengths) {
      CHECK_EQ(grapheme_end(rest), static_cast<size_t>(static_cast<unsigned char>(n)));
      rest.remove_prefix(static_cast<unsigned char>(n));
      ends.push_back(s.text.size() - rest.size());
      ++clusters;
    }
    CHECK(rest.empty());
    // The editor finds the same places in both directions.
    Editor e = open_text(s.text);
    for (const uint64_t end : ends) {
      e.move_right(false);
      CHECK_EQ(e.caret(), end);
    }
    for (size_t i = ends.size(); i-- > 0;) {
      e.move_left(false);
      CHECK_EQ(e.caret(), i ? ends[i - 1] : 0);
    }
  }
  CHECK(clusters > 1000);
}

TEST(editor_moves_and_deletes_whole_characters) {
  for (const std::string one : kOne) {
    const std::string text = "a" + one + "b";
    Editor e = open_text(text);
    e.move_right(false);
    e.move_right(true);
    CHECK_EQ(e.selected_text(), one);
    e.move_right(false);
    e.move_left(false);
    CHECK_EQ(e.caret(), 1u);
    CHECK(e.delete_forward() == EditResult::Ok);
    CHECK_EQ(all(e), "ab");
    CHECK(e.undo());
    CHECK_EQ(all(e), text);
  }
}

TEST(editor_backspace_takes_emoji_whole_and_marks_alone) {
  const auto after = [](const std::string& one) {
    Editor e = open_text("a" + one);
    e.move_doc_end(false);
    CHECK(e.backspace() == EditResult::Ok);
    return all(e);
  };
  for (const std::string one : {"👨‍👩‍👧", "👍🏽", "🇨🇳", "1️⃣", "❤️", "\r\n", "中", "😀"}) CHECK_EQ(after(one), "a");
  CHECK_EQ(after("e\u0301"), "ae");
  CHECK_EQ(after("a\u0323\u0302"), "aa\u0323");
  CHECK_EQ(after("กำ"), "aก");
}

TEST(editor_long_clusters_end_somewhere_between_characters) {
  std::string marks;
  for (int i = 0; i < 3000; ++i) marks += "\u0301";
  Editor e = open_text("e" + marks + "b");
  const auto between = [&] { return e.caret() == e.buffer().size() || (e.buffer().read(e.caret(), e.caret() + 1)[0] & 0xC0) != 0x80; };
  uint64_t steps = 0;
  for (; e.caret() < e.buffer().size() && steps < 100; ++steps) {
    e.move_right(false);
    CHECK(between());
  }
  CHECK(steps < 20);
  for (steps = 0; e.caret() && steps < 100; ++steps) {
    e.move_left(false);
    CHECK(between());
  }
  CHECK(steps < 20);
}

TEST(editor_word_moves_are_quick_and_end_between_characters) {
  std::string line;
  for (int i = 0; i < 1000000; ++i) line += "中";
  Editor e = open_text("a " + line + " b");
  const auto start = std::chrono::steady_clock::now();
  e.move_doc_end(false);
  for (const uint64_t at : {uint64_t{3000003}, uint64_t{2}, uint64_t{0}}) {
    e.move_word_left(false);
    CHECK_EQ(e.caret(), at);
  }
  for (const uint64_t at : {uint64_t{2}, uint64_t{3000003}, uint64_t{3000004}}) {
    e.move_word_right(false);
    CHECK_EQ(e.caret(), at);
  }
  CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(3));  // cluster by cluster: 12 s and more
  // The mark belongs to the space, the sign to the keycap.
  Editor m = open_text("ab \u0301cd #️⃣ x");
  std::vector<uint64_t> right, left;
  while (m.caret() < m.buffer().size()) m.move_word_right(false), right.push_back(m.caret());
  while (m.caret()) m.move_word_left(false), left.push_back(m.caret());
  for (const auto& stops : {right, left})
    for (const uint64_t at : stops) CHECK(at != 3 && at != 9 && at != 12);
}

TEST(editor_word_moves_go_on_over_the_blocks_they_read) {
  // 64 KiB are read at a time, from the caret. The word, and the separators, end exactly there.
  const std::string word(64u << 10, 'w'), gap(64u << 10, ' ');
  Editor left = open_text("a " + word);
  left.move_doc_end(false);
  left.move_word_left(false);
  CHECK_EQ(left.caret(), 2u);
  Editor right = open_text(gap + "b c");
  right.move_word_right(false);
  CHECK_EQ(right.caret(), gap.size());
}

TEST(editor_vertical_moves_do_not_stop_inside) {
  Editor e = open_text("abc\n👨‍👩‍👧b\n");
  e.move_right(false), e.move_right(false);
  e.move_lines(1, false);
  CHECK_EQ(e.caret(), 4u);
}
