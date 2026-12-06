// TextBuffer contract shared by every Experiment 001 candidate.
// Semantics: docs/specs/s001-buffer-harness.md ("TextBuffer 语义").
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace markdow {

enum class EditStatus : uint8_t { Ok, OutOfRange, NotCharBoundary, InvalidUtf8, NothingToUndo };

// Serialized form of "no value" for optional query results.
inline constexpr uint64_t kNone = UINT64_MAX;

class TextBuffer {
 public:
  virtual ~TextBuffer() = default;
  // Replaces the whole content and clears the undo stack.
  virtual void load(std::string bytes) = 0;
  // Replaces byte range [start, end) with bytes; records one undo entry unless rejected or a no-op.
  virtual EditStatus replace(uint64_t start, uint64_t end, std::string_view bytes) = 0;
  virtual EditStatus undo() = 0;
  virtual uint64_t size() const = 0;
  // Number of '\n' bytes plus one.
  virtual uint64_t line_count() const = 0;
  virtual std::optional<uint64_t> line_start(uint64_t line) const = 0;
  virtual std::optional<uint64_t> line_of(uint64_t offset) const = 0;
  // Copies [start, end); empty when out of range.
  virtual std::string read(uint64_t start, uint64_t end) const = 0;
};

}  // namespace markdow
