// Experiment 003. When does skipping to a byte pay? 32 MiB of random bytes, of which this share is the needle's first one;
// a miss, median of seven. Linked with the version that never skips (kmp) and the one that always does (first).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <random>
#include <string>

#include "editor/literal_search.hpp"

using namespace markdow;

int main() {
  for (const int percent : {10, 17, 22, 25, 30, 33, 40, 45, 50, 60, 67}) {
    std::mt19937_64 rng(percent);
    std::string text(32u << 20, ' ');
    for (char& c : text) c = static_cast<int>(rng() % 100) < percent ? 'a' : static_cast<char>('b' + rng() % 20);
    const auto src = memory_source(text);
    double ms[7];
    for (double& t : ms) {
      const auto start = std::chrono::steady_clock::now();
      if (find_literal(*src, {}, "a#", true, true, {}).state != FindState::NotFound) return 1;
      t = (std::chrono::steady_clock::now() - start).count() / 1e6;
    }
    std::sort(ms, ms + 7);
    std::printf("%d\t%.1f\n", percent, ms[3]);
  }
}
