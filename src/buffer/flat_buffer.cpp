#include "buffer/flat_buffer.hpp"

namespace markdow {

// RED stub: compiles, behaves wrongly.
void FlatBuffer::load(std::string bytes) { (void)bytes; }
EditStatus FlatBuffer::replace(uint64_t, uint64_t, std::string_view) { return EditStatus::Ok; }
EditStatus FlatBuffer::undo() { return EditStatus::Ok; }
uint64_t FlatBuffer::size() const { return 0; }
uint64_t FlatBuffer::line_count() const { return 0; }
std::optional<uint64_t> FlatBuffer::line_start(uint64_t) const { return std::nullopt; }
std::optional<uint64_t> FlatBuffer::line_of(uint64_t) const { return std::nullopt; }
std::string FlatBuffer::read(uint64_t, uint64_t) const { return {}; }
void FlatBuffer::ensure_lines() const {}

}  // namespace markdow
