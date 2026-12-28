// Experiment 003. One process per warm, case-sensitive forward search.
//   probe FILE doc SEED | words SEED | csv SEED | log SEED (added for 004) | ab | ab-end     write 100 MiB
//   probe FILE run NEEDLE miss|end|fold|all    fold: a miss that ignores case; all: every hit, up to the limit of 1M. FNV of file and needle, ns, peak RSS in KiB
#include <chrono>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "buffer/docgen.hpp"
#include "buffer/hash.hpp"
#include "editor/literal_search.hpp"
#include "platform/platform.hpp"

using namespace markdow;

#ifdef NO_FIND_ALL  // 1705c82 has none
namespace markdow {
FindState find_all_literals(const ByteSource&, uint64_t, std::string_view, bool, const std::atomic_bool&, std::vector<uint64_t>&) { return FindState::Invalid; }
}
#endif

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  constexpr uint64_t size = 100ull << 20;
  constexpr std::string_view last = "a终点🙂";
  const std::string path = argv[1], mode = argv[2];
  if (mode != "run") {
    std::string doc;
    if (mode == "doc") {
      doc = bench::generate_document(size, std::stoull(argv[3]));
    } else if (mode == "words" || mode == "csv") {
      static constexpr std::string_view words[] = {"the", "of", "and", "to", "in", "is", "that", "it", "was", "for", "on", "are", "with", "as",
          "his", "they", "be", "at", "one", "have", "this", "from", "or", "had", "by", "word", "but", "what", "some", "we", "can", "out", "other",
          "were", "all", "there", "when", "up", "use", "your", "how", "said", "an", "each", "she", "which", "do", "their", "time", "if"};
      std::mt19937_64 rng(std::stoull(argv[3]));
      while (doc.size() < size) {
        if (mode == "words") doc.append(words[rng() % std::size(words)]).append(rng() % 12 ? " " : ". The ");
        else doc.append(std::to_string(rng() % 100000)).append(rng() % 8 ? "," : "\n");
      }
      doc.resize(size);
    } else if (mode == "log") {
      static constexpr std::string_view levels[] = {"INFO", "INFO", "INFO", "DEBUG", "WARN", "ERROR"}, parts[] = {"net.http", "db.pool", "auth", "cache", "worker"};
      std::mt19937_64 rng(std::stoull(argv[3]));
      const auto two = [&](uint64_t v) { return std::string{static_cast<char>('0' + v / 10 % 10), static_cast<char>('0' + v % 10)}; };
      while (doc.size() < size)
        doc.append("2026-12-").append(two(1 + rng() % 28)).append("T").append(two(rng() % 24)).append(":").append(two(rng() % 60)).append(":").append(two(rng() % 60))
            .append("Z ").append(levels[rng() % std::size(levels)]).append(" [").append(parts[rng() % std::size(parts)]).append("] request id=")
            .append(std::to_string(rng() % 1000000)).append(" took ").append(std::to_string(rng() % 900)).append(" ms\n");
      doc.resize(size);
    } else {
      while (doc.size() < size) doc += "ab";
      if (mode == "ab-end") doc.replace(size - last.size(), last.size(), last);
    }
    return doc.size() == size && platform::write_file(path, doc) ? 0 : 1;
  }
  const std::string_view needle = argv[3];
  const std::string_view kind = argv[4];
  const bool end = kind == "end";
  std::vector<uint64_t> hits;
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
  const auto r = kind == "all" ? FindResult{find_all_literals(*src, 0, needle, true, {}, hits)} : find_literal(*src, {}, needle, kind != "fold", true, {});
  const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - start).count();
  if (kind == "all" ? r.state != FindState::Found && r.state != FindState::BudgetExceeded : end ? r.state != FindState::Found || r.offset != size - needle.size() : r.state != FindState::NotFound) return 1;
  std::printf("%016llx\t%016llx\t%lld\t%llu\n", (unsigned long long)hash, (unsigned long long)fnv1a64(needle), (long long)ns,
              (unsigned long long)platform::memory_stats().peak_rss_kib.value_or(0));
}
