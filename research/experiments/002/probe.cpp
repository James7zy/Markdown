// Experiment 002. One process per warm, case-sensitive forward search.
#include <chrono>
#include <cstdio>
#include <string>

#include "buffer/hash.hpp"
#include "buffer/docgen.hpp"
#include "editor/literal_search.hpp"
#include "platform/platform.hpp"

using namespace markdow;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  const std::string path = argv[1], mode = argv[2];
  constexpr std::string_view needle = "终点🙂";
  if (mode != "run") {
    auto doc = bench::generate_document(100ull << 20, std::stoull(mode));
    return doc.find(needle) == std::string::npos && platform::write_file(path, doc) ? 0 : 1;
  }
  auto src = platform::open_file_source(path);
  if (!src || src->size() != (100ull << 20)) return 1;
  std::string block(1u << 20, ' ');
  uint64_t hash = kFnvOffset;
  for (uint64_t at = 0; at < src->size(); at += block.size()) {
    if (!src->read_at(at, block)) return 1;
    hash = fnv1a64(block, hash);
  }
  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  const auto r = find_literal(*src, {}, needle, true, true, {});
  const auto elapsed = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start);
  if (r.state != FindState::NotFound) return 1;
  std::printf("%016llx\t%016llx\t%lld\t%llu\n", (unsigned long long)hash,
              (unsigned long long)fnv1a64(needle), (long long)elapsed.count(),
              (unsigned long long)platform::memory_stats().peak_rss_kib.value_or(0));
}
