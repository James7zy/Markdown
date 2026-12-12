// L2 byte source (ADR-0003 §1): random access to the bytes a buffer is loaded from.
// Backends: memory (tests, trace generation), platform file sources (L1).
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace markdow {

// Content is assumed not to change while the source is alive (ADR-0003 §5).
class ByteSource {
 public:
  virtual ~ByteSource() = default;
  virtual uint64_t size() const = 0;
  // Fills out with [offset, offset + out.size()). False when the range is out of bounds or the
  // read fails; out is then unspecified. An empty read at offset <= size() succeeds.
  virtual bool read_at(uint64_t offset, std::span<char> out) const = 0;
};

std::shared_ptr<const ByteSource> memory_source(std::string bytes);

}  // namespace markdow
