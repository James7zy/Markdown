// Reference implementation: one contiguous byte array. Correctness oracle, not a product buffer.
#pragma once
#include <string>
#include <vector>

#include "buffer/text_buffer.hpp"

namespace markdow {

class FlatBuffer final : public TextBuffer {
 public:
  bool load(std::shared_ptr<const ByteSource> src) override;
  EditStatus replace(uint64_t start, uint64_t end, std::string_view bytes) override;
  EditStatus undo() override;
  EditStatus redo() override;
  uint64_t size() const override;
  uint64_t line_count() const override;
  std::optional<uint64_t> line_start(uint64_t line) const override;
  std::optional<uint64_t> line_of(uint64_t offset) const override;
  std::string read(uint64_t start, uint64_t end) const override;
  uint64_t resident_bytes() const override;
  const std::string& bytes() const { return data_; }

 private:
  // The document holds cur_len bytes at start; swapping in `other` reverts (undo) or re-applies (redo).
  struct UndoRecord {
    uint64_t start;
    std::string other;
    uint64_t cur_len;
  };
  void ensure_lines() const;
  UndoRecord swap(UndoRecord r);  // applies r, returns the record that reverses it

  std::string data_;
  std::vector<UndoRecord> undo_;
  std::vector<UndoRecord> redo_;
  mutable std::vector<uint64_t> line_starts_;
  mutable bool lines_dirty_ = true;
};

}  // namespace markdow
