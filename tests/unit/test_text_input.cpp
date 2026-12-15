#include <algorithm>

#include "buffer/flat_buffer.hpp"
#include "buffer/piece_tree.hpp"
#include "buffer/text_input.hpp"
#include "test.hpp"

using namespace markdow;

namespace {
constexpr size_t chunk = 65536;
using Error = TextInputError;

void expect(const std::string& bytes, Error error, uint64_t offset = 0) {
  const auto result = inspect_text(*memory_source(bytes));
  CHECK_EQ(result.error, error);
  CHECK_EQ(result.offset, offset);
}

class BoundedSource final : public ByteSource {
 public:
  explicit BoundedSource(bool fail) : fail_(fail) {}
  uint64_t size() const override { return chunk + 7; }
  bool read_at(uint64_t at, std::span<char> out) const override {
    if (out.size() > chunk || at + out.size() > size()) return false;
    if (fail_ && at >= chunk) return false;
    std::fill(out.begin(), out.end(), 'x');
    return true;
  }
 private:
  bool fail_;
};
}  // namespace

TEST(text_input_valid_and_line_endings) {
  expect("", Error::None);
  expect("A\rB\n中😀\r\n", Error::None);
  expect("\xC2\x80\xDF\xBF\xE0\xA0\x80\xED\x9F\xBF\xF0\x90\x80\x80\xF4\x8F\xBF\xBF", Error::None);
  const auto r = inspect_text(*memory_source("\xEF\xBB\xBF中文\r\nx\n"));
  CHECK_EQ(r.error, Error::None);
  CHECK(r.utf8_bom && r.first_break_crlf);
  CHECK(!inspect_text(*memory_source("a\nb\r\n")).first_break_crlf);
  CHECK(!inspect_text(*memory_source("x\xEF\xBB\xBF")).utf8_bom);
  CHECK(inspect_text(*memory_source(std::string(chunk - 1, 'a') + "\r\n")).first_break_crlf);
}

TEST(text_input_rejects_boms_and_nul) {
  expect("\xFF\xFE", Error::UnsupportedEncoding);
  expect("\xFE\xFF", Error::UnsupportedEncoding);
  expect(std::string("\xFF\xFE\0\0", 4), Error::UnsupportedEncoding);
  expect(std::string("\0\0\xFE\xFF", 4), Error::UnsupportedEncoding);
  expect(std::string(1, '\0'), Error::Binary);
  expect(std::string(chunk + 5, 'x') + '\0', Error::Binary, chunk + 5);
  expect(std::string("\xEF\xBB\xBF", 3) + '\0', Error::Binary, 3);
}

TEST(text_input_invalid_utf8_classes_and_offsets) {
  for (const char* bad : {"\x80", "\xBF", "\xC0\xAF", "\xC1\x80", "\xE0\x9F\xBF", "\xED\xA0\x80",
                          "\xF0\x8F\xBF\xBF", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xFF",
                          "\xC2", "\xE2\x82", "\xF0\x90\x80", "\xC2x", "\xE0\xA0y", "\xF0\x90\x80z"}) {
    expect(std::string("中") + bad, Error::InvalidUtf8, 3);
  }
}

TEST(text_input_cross_chunk_sequences) {
  for (std::string cp : {"é", "中", "😀"}) {
    for (size_t split = 1; split < cp.size(); ++split) {
      const std::string prefix(chunk - split, 'a');
      expect(prefix + cp + "!", Error::None);
      expect(prefix + cp.substr(0, split), Error::InvalidUtf8, prefix.size());
      expect(prefix + cp.substr(0, split) + "!", Error::InvalidUtf8, prefix.size());
    }
  }
  expect(std::string(chunk - 1, 'x') + "\xED\xA0\x80", Error::InvalidUtf8, chunk - 1);
}

TEST(text_input_bounded_reads_and_io_failure) {
  CHECK_EQ(inspect_text(BoundedSource(false)).error, Error::None);
  const auto r = inspect_text(BoundedSource(true));
  CHECK_EQ(r.error, Error::ReadFailed);
  CHECK_EQ(r.offset, chunk);
}

TEST(text_input_owned_range_survives_buffer_lifetime) {
  for (bool flat : {true, false}) {
    std::string owned;
    {
      std::unique_ptr<TextBuffer> b;
      if (flat) b = std::make_unique<FlatBuffer>();
      else b = std::make_unique<PieceTree>(4);
      CHECK(b->load(memory_source("ab中文cd")));
      owned = b->read(2, 8);
      CHECK_EQ(owned, "中文");
      CHECK_EQ(b->replace(2, 8, "z"), EditStatus::Ok);
      CHECK_EQ(b->read(0, 5), "abzcd");
      CHECK_EQ(owned, "中文");
      CHECK_EQ(b->undo(), EditStatus::Ok);
      CHECK_EQ(b->read(0, 10), "ab中文cd");
      CHECK(b->load(memory_source("other")));
      CHECK_EQ(b->read(0, 3), "oth");
    }
    CHECK_EQ(owned, "中文");
  }
}
