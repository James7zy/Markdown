// A separate process so the allocator used by the rest of the test suite is unchanged. Every allocation of
// source_runs() in turn fails, or raises the stop flag: a cancel at a known point, also after the last node.
#include <cstdio>
#include <cstdlib>
#include <new>

#include "buffer/byte_source.hpp"
#include "markdown/reading.hpp"

using namespace markdow;
using namespace markdow::md;
namespace {
int countdown = -1;
bool fails = false;
std::atomic_bool stop{false};
}  // namespace

void* operator new(size_t n) {
  if (countdown >= 0 && countdown-- == 0) {
    if (fails) throw std::bad_alloc{};
    stop = true;
  }
  if (auto* p = std::malloc(n ? n : 1)) return p;
  throw std::bad_alloc{};
}

[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { ::operator delete(p); }

int main() {
  std::string text;
  for (int i = 0; i < 200; ++i) text += "> > **a** `b`\n";
  const auto doc = parse(*memory_source(std::string(text)), stop);
  const auto whole = doc ? source_runs(doc.document, stop) : std::unexpected(doc.error);
  if (!whole) return std::puts("no runs to compare"), 1;
  int refused = 0, cancelled = 0;
  for (fails = true;; fails = false) {
    for (int i = 0;; ++i) {
      stop = false;
      countdown = i;
      const auto runs = source_runs(doc.document, stop);
      const bool reached = countdown < 0;
      countdown = -1;
      if (!reached) break;  // fewer allocations than i
      // Sorting may go on without its buffer; then the result must be whole.
      const bool ok = fails ? runs == std::unexpected(Error::NoMemory) || runs == whole
                            : runs == std::unexpected(Error::Cancelled);
      if (!ok) return std::printf("%s at allocation %d: wrong result\n", fails ? "failure" : "cancel", i + 1), 1;
      ++(fails ? refused : cancelled);
    }
    if (!fails) break;
  }
  std::printf("%d failed and %d cancelled allocations\n", refused, cancelled);
  return refused > 5 && cancelled == refused ? 0 : 1;
}
