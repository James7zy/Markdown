// Spec B1/B3: memory byte source and FlatBuffer::load(ByteSource).
#include <array>

#include "buffer/byte_source.hpp"
#include "buffer/flat_buffer.hpp"
#include "test.hpp"

using namespace markdow;

namespace {
std::string read_str(const ByteSource& s, uint64_t off, size_t n, bool* ok) {
  std::string out(n, '\0');
  *ok = s.read_at(off, std::span<char>(out.data(), out.size()));
  return out;
}

class FailingSource final : public ByteSource {
 public:
  uint64_t size() const override { return 10; }
  bool read_at(uint64_t, std::span<char>) const override { return false; }
};
}  // namespace

TEST(memory_source_reads) {
  const auto s = memory_source("abc\xE4\xB8\xAD");  // "abc中"
  CHECK(s != nullptr);
  if (!s) return;
  CHECK_EQ(s->size(), 6u);
  bool ok = false;
  CHECK(read_str(*s, 1, 3, &ok) == "bc\xE4");
  CHECK(ok);
  read_str(*s, 6, 0, &ok);
  CHECK(ok);
  read_str(*s, 5, 2, &ok);
  CHECK(!ok);
}

TEST(memory_source_rejects_overflow) {
  const auto s = memory_source("abc");
  CHECK(s != nullptr);
  if (!s) return;
  std::array<char, 1> one{};
  CHECK(!s->read_at(UINT64_MAX, one));
  CHECK(!s->read_at(7, std::span<char>()));
}

TEST(flat_load_from_failing_source) {
  FlatBuffer b;
  CHECK(!b.load(std::make_shared<FailingSource>()));
  CHECK_EQ(b.size(), 0u);
  CHECK_EQ(b.line_count(), 1u);
}

TEST(flat_load_keeps_working_after_caller_drops_source) {
  FlatBuffer b;
  auto s = memory_source("a\nb");
  CHECK(b.load(s));
  s.reset();
  CHECK(b.read(0, 3) == "a\nb");
  CHECK_EQ(b.line_count(), 2u);
}

TEST(flat_resident_bytes_tracks_content) {
  FlatBuffer b;
  CHECK(b.load(memory_source(std::string(1000, 'x'))));
  CHECK(b.resident_bytes() >= 1000u);
}
