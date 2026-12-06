// splitmix64: deterministic across compilers and platforms (no <random> distributions, ADR-0001).
#pragma once
#include <cstdint>

namespace markdow::bench {

struct SplitMix64 {
  explicit SplitMix64(uint64_t seed) : state(seed) {}
  uint64_t next() {
    uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  // Uniform-ish value in [0, n); n must be > 0. Modulo bias is accepted: determinism matters, not uniformity.
  uint64_t below(uint64_t n) { return next() % n; }
  uint64_t state;
};

}  // namespace markdow::bench
