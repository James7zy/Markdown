// splitmix64: deterministic across compilers and platforms (no <random> distributions, ADR-0001).
#pragma once
#include <cstdint>

namespace markdow::bench {

struct SplitMix64 {
  explicit SplitMix64(uint64_t seed) : state(seed) {}
  uint64_t next() { return 0; }  // stub
  // Uniform-ish value in [0, n); n must be > 0. Modulo bias is accepted: determinism matters, not uniformity.
  uint64_t below(uint64_t n) { return next() % n; }
  uint64_t state;
};

}  // namespace markdow::bench
