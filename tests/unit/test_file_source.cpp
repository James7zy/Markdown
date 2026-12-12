// Spec B2: posix file byte source (L1).
#include <filesystem>
#include <fstream>

#include "buffer/docgen.hpp"
#include "buffer/flat_buffer.hpp"
#include "platform/platform.hpp"
#include "test.hpp"

using namespace markdow;

namespace {
std::string temp_file(const std::string& name, const std::string& bytes) {
  const auto p = std::filesystem::temp_directory_path() / ("markdow-unit-" + name);
  std::ofstream(p, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  return p.string();
}

std::string read_str(const ByteSource& s, uint64_t off, size_t n, bool* ok) {
  std::string out(n, '\0');
  *ok = s.read_at(off, std::span<char>(out.data(), out.size()));
  return out;
}
}  // namespace

TEST(file_source_matches_bytes) {
  const std::string doc = bench::generate_document(65536, 3);
  const auto s = platform::open_file_source(temp_file("match", doc));
  CHECK(s != nullptr);
  if (!s) return;
  CHECK_EQ(s->size(), doc.size());
  bool ok = false;
  CHECK(read_str(*s, 1000, 5000, &ok) == doc.substr(1000, 5000));
  CHECK(ok);
}

TEST(file_source_reads_large_span) {
  const std::string doc = bench::generate_document(3u << 20, 3);
  const auto s = platform::open_file_source(temp_file("large", doc));
  CHECK(s != nullptr);
  if (!s) return;
  bool ok = false;
  CHECK(read_str(*s, 0, doc.size(), &ok) == doc);
  CHECK(ok);
}

TEST(file_source_missing_path) {
  CHECK(platform::open_file_source("/nonexistent/markdow-unit/none.md") == nullptr);
}

TEST(file_source_out_of_range) {
  const auto s = platform::open_file_source(temp_file("oor", "abc"));
  CHECK(s != nullptr);
  if (!s) return;
  bool ok = true;
  read_str(*s, 3, 1, &ok);
  CHECK(!ok);
}

TEST(file_source_empty_file) {
  const auto s = platform::open_file_source(temp_file("empty", ""));
  CHECK(s != nullptr);
  if (!s) return;
  CHECK_EQ(s->size(), 0u);
  FlatBuffer b;
  CHECK(b.load(s));
  CHECK_EQ(b.line_count(), 1u);
}
