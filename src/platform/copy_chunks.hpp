#pragma once
#include <algorithm>
#include <vector>

#include "buffer/byte_source.hpp"

namespace markdow::platform {

template <typename Write>
bool copy_chunks(const ByteSource& source, Write write) {
  const auto size = source.size();
  std::vector<char> block(static_cast<size_t>(std::min<uint64_t>(size, 1u << 20)));
  for (uint64_t offset = 0; offset < size;) {
    auto bytes = std::span(block).first(static_cast<size_t>(std::min<uint64_t>(block.size(), size - offset)));
    if (!source.read_at(offset, bytes) || !write(bytes)) return false;
    offset += bytes.size();
  }
  return true;
}

}  // namespace markdow::platform
