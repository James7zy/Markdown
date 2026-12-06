#include <algorithm>

#include "buffer/docgen.hpp"
#include "buffer/rng.hpp"
#include "buffer/utf8.hpp"
#include "test.hpp"

using namespace markdow;
using namespace markdow::bench;

TEST(rng_known_sequence) {
  SplitMix64 r(0);
  CHECK_EQ(r.next(), 0xe220a8397b1dcdafull);
  SplitMix64 a(42), b(42);
  CHECK_EQ(a.next(), b.next());
}

TEST(docgen_deterministic) {
  CHECK(generate_document(65536, 7) == generate_document(65536, 7));
  CHECK(generate_document(65536, 7) != generate_document(65536, 8));
}

TEST(docgen_exact_size_and_valid_utf8) {
  for (uint64_t size : {1000ull, 65536ull, 65537ull}) {
    const auto d = generate_document(size, 1);
    CHECK_EQ(d.size(), size);
    CHECK(is_valid_utf8(d));
    CHECK(!d.empty() && d.back() != '\n');
  }
}

static uint64_t longest_line(const std::string& d) {
  uint64_t best = 0, cur = 0;
  for (char c : d) {
    if (c == '\n') { best = std::max(best, cur); cur = 0; } else { ++cur; }
  }
  return std::max(best, cur);
}

TEST(docgen_has_required_features) {
  const auto d = generate_document(65536, 1);
  CHECK(d.find("\r\n") != std::string::npos);
  CHECK(d.find("```") != std::string::npos);
  CHECK(d.find("\xE4\xB8\xAD") != std::string::npos || d.find("\xE6\x96\x87") != std::string::npos);
  CHECK(d.find('\xF0') != std::string::npos);
  CHECK(longest_line(d) >= 8192);
}
