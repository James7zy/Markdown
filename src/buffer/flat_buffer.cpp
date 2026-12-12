#include "buffer/flat_buffer.hpp"

#include <algorithm>
#include <cstring>

#include "buffer/utf8.hpp"

namespace markdow {

// The reference reads everything up front; it does not keep the source.
bool FlatBuffer::load(std::shared_ptr<const ByteSource> src) {
  undo_.clear();
  redo_.clear();
  lines_dirty_ = true;
  data_.assign(src->size(), '\0');
  if (src->read_at(0, std::span<char>(data_.data(), data_.size()))) return true;
  data_.clear();
  return false;
}

uint64_t FlatBuffer::resident_bytes() const {
  uint64_t n = data_.capacity() + line_starts_.capacity() * sizeof(uint64_t);
  for (const auto* stack : {&undo_, &redo_})
    for (const UndoRecord& r : *stack) n += sizeof r + r.other.capacity();
  return n;
}

EditStatus FlatBuffer::replace(uint64_t start, uint64_t end, std::string_view bytes) {
  if (start > end || end > data_.size()) return EditStatus::OutOfRange;
  if (!is_char_boundary(data_, start) || !is_char_boundary(data_, end)) return EditStatus::NotCharBoundary;
  if (!is_valid_utf8(bytes)) return EditStatus::InvalidUtf8;
  if (start == end && bytes.empty()) return EditStatus::Ok;  // no-op: not recorded
  undo_.push_back(swap({start, std::string(bytes), end - start}));
  redo_.clear();
  return EditStatus::Ok;
}

FlatBuffer::UndoRecord FlatBuffer::swap(UndoRecord r) {
  UndoRecord back{r.start, data_.substr(r.start, r.cur_len), r.other.size()};
  data_.replace(r.start, r.cur_len, r.other);
  lines_dirty_ = true;
  return back;
}

EditStatus FlatBuffer::undo() {
  if (undo_.empty()) return EditStatus::NothingToUndo;
  UndoRecord r = std::move(undo_.back());
  undo_.pop_back();
  redo_.push_back(swap(std::move(r)));
  return EditStatus::Ok;
}

EditStatus FlatBuffer::redo() {
  if (redo_.empty()) return EditStatus::NothingToRedo;
  UndoRecord r = std::move(redo_.back());
  redo_.pop_back();
  undo_.push_back(swap(std::move(r)));
  return EditStatus::Ok;
}

uint64_t FlatBuffer::size() const { return data_.size(); }

void FlatBuffer::ensure_lines() const {
  if (!lines_dirty_) return;
  line_starts_.clear();
  line_starts_.push_back(0);
  const char* base = data_.data();
  const char* p = base;
  const char* end = base + data_.size();
  while (p < end) {
    const void* nl = std::memchr(p, '\n', static_cast<size_t>(end - p));
    if (!nl) break;
    p = static_cast<const char*>(nl) + 1;
    line_starts_.push_back(static_cast<uint64_t>(p - base));
  }
  lines_dirty_ = false;
}

uint64_t FlatBuffer::line_count() const {
  ensure_lines();
  return line_starts_.size();
}

std::optional<uint64_t> FlatBuffer::line_start(uint64_t line) const {
  ensure_lines();
  if (line >= line_starts_.size()) return std::nullopt;
  return line_starts_[line];
}

std::optional<uint64_t> FlatBuffer::line_of(uint64_t offset) const {
  if (offset > data_.size()) return std::nullopt;
  ensure_lines();
  // Last line start <= offset.
  const auto it = std::upper_bound(line_starts_.begin(), line_starts_.end(), offset);
  return static_cast<uint64_t>(it - line_starts_.begin()) - 1;
}

std::string FlatBuffer::read(uint64_t start, uint64_t end) const {
  if (start > end || end > data_.size()) return {};
  return data_.substr(start, end - start);
}

}  // namespace markdow
