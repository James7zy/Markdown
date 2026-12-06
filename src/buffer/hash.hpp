#pragma once
#include <cstdint>
#include <string_view>

#include "buffer/text_buffer.hpp"

namespace markdow {

inline constexpr uint64_t kFnvOffset = 0xcbf29ce484222325ull;
inline constexpr uint64_t kFnvPrime = 0x100000001b3ull;

// FNV-1a 64; pass a previous result as seed to hash incrementally.
inline uint64_t fnv1a64(std::string_view bytes, uint64_t seed = kFnvOffset) {
  uint64_t h = seed;
  for (unsigned char c : bytes) {
    h ^= c;
    h *= kFnvPrime;
  }
  return h;
}

// Hash of the whole buffer content, read in 1 MiB chunks.
inline uint64_t hash_buffer(const TextBuffer& b) {
  constexpr uint64_t kChunk = 1u << 20;
  uint64_t h = kFnvOffset;
  const uint64_t n = b.size();
  for (uint64_t off = 0; off < n; off += kChunk)
    h = fnv1a64(b.read(off, off + kChunk < n ? off + kChunk : n), h);
  return h;
}

}  // namespace markdow
