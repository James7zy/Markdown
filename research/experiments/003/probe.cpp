// Experiment 003. One process per warm, case-sensitive forward search.
//   probe FILE doc SEED | ab | ab-end     write 100 MiB
//   probe FILE run NEEDLE miss|end        FNV of file and needle, ns, peak RSS in KiB
#include <chrono>
#include <cstdio>
#include <string>

#include "buffer/docgen.hpp"
#include "buffer/hash.hpp"
#include "editor/literal_search.hpp"
#include "platform/platform.hpp"

using namespace markdow;

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  constexpr uint64_t size = 100ull << 20;
  constexpr std::string_view last = "a终点🙂";
  const std::string path = argv[1], mode = argv[2];
  if (mode != "run") {
    std::string doc;
    if (mode == "doc") {
      doc = bench::generate_document(size, std::stoull(argv[3]));
    } else {
      while (doc.size() < size) doc += "ab";
      if (mode == "ab-end") doc.replace(size - last.size(), last.size(), last);
    }
    return doc.size() == size && platform::write_file(path, doc) ? 0 : 1;
  }
  const std::string_view needle = argv[3];
  const bool end = std::string_view(argv[4]) == "end";
  auto src = platform::open_file_source(path);
  if (!src || src->size() != size) return 1;
  std::string block(1u << 20, ' ');
  uint64_t hash = kFnvOffset;
  for (uint64_t at = 0; at < size; at += block.size()) {
    if (!src->read_at(at, block)) return 1;
    hash = fnv1a64(block, hash);
  }
  using Clock = std::chrono::steady_clock;
  const auto start = Clock::now();
  const auto r = find_literal(*src, {}, needle, true, true, {});
  const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
  if (end ? r.state != FindState::Found || r.offset != size - needle.size() : r.state != FindState::NotFound) return 1;
  std::printf("%016llx\t%016llx\t%lld\t%llu\n", (unsigned long long)hash, (unsigned long long)fnv1a64(needle), (long long)ns,
              (unsigned long long)platform::memory_stats().peak_rss_kib.value_or(0));
}
