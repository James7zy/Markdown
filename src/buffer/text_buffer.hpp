// TextBuffer contract shared by every Experiment 001 candidate.
// Semantics: docs/specs/s001-buffer-harness.md ("TextBuffer 语义").
#pragma once
#include <algorithm>
#include <cstdint>
#include <expected>
#include <span>
#include <optional>
#include <string>
#include <string_view>

#include "buffer/byte_source.hpp"

namespace markdow {

enum class EditStatus : uint8_t { Ok, OutOfRange, NotCharBoundary, InvalidUtf8, NothingToUndo, NothingToRedo };

// Serialized form of "no value" for optional query results.
inline constexpr uint64_t kNone = UINT64_MAX;

enum class SnapshotError { BudgetExceeded, AllocationFailed, Unsupported, Busy };

struct BufferSnapshot {
  std::shared_ptr<const ByteSource> source;
  uint64_t index_bytes;
  uint64_t added_bytes;
};

class TextBuffer {
 public:
  virtual ~TextBuffer() = default;
  // Replaces the whole content with src's bytes and clears the undo and redo stacks. The buffer may keep src
  // until the next load or its destruction. On a failed read returns false and is left empty.
  virtual bool load(std::shared_ptr<const ByteSource> src) = 0;
  // Replaces byte range [start, end) with bytes; records one undo entry unless rejected or a no-op.
  // A recorded edit clears the redo stack (spec MKD-56).
  virtual EditStatus replace(uint64_t start, uint64_t end, std::string_view bytes) = 0;
  // Reverts the last recorded edit and makes it available to redo().
  virtual EditStatus undo() = 0;
  // Re-applies the last undone edit, which can then be undone again; NothingToRedo when there is none.
  virtual EditStatus redo() = 0;
  virtual uint64_t size() const = 0;
  // Number of '\n' bytes plus one.
  virtual uint64_t line_count() const = 0;
  virtual std::optional<uint64_t> line_start(uint64_t line) const = 0;
  virtual std::optional<uint64_t> line_of(uint64_t offset) const = 0;
  // Owns a copy of just [start, end); empty when out of range. Further reads, edits,
  // reloads and buffer destruction cannot invalidate it. Views into the result depend
  // only on the lifetime and mutations of that returned string.
  virtual std::string read(uint64_t start, uint64_t end) const = 0;
  // On failure out is unspecified. Backends with fallible lazy reads must report any failed block.
  virtual bool read_exact(uint64_t offset, std::span<char> out) const {
    if (offset > size() || out.size() > size() - offset) return false;
    const auto bytes = read(offset, offset + out.size());
    if (bytes.size() != out.size()) return false;
    std::copy(bytes.begin(), bytes.end(), out.begin());
    return true;
  }
  // Capture requires owner access. Read-only clients must use the editor's budgeted entry point.
  // Backends without a bounded snapshot must fail instead of copying the whole document.
  virtual std::expected<BufferSnapshot, SnapshotError> snapshot(uint64_t) {
    return std::unexpected(SnapshotError::Unsupported);
  }
  // Bytes the buffer itself holds in memory (content copies, metadata, caches, undo records),
  // excluding bytes still left in the source. Used by the metadata gate (ADR-0003 §2).
  virtual uint64_t resident_bytes() const = 0;
};

}  // namespace markdow
