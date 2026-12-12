// RED stub: replaced by the implementation in the GREEN commit (spec MKD-59).
#include "buffer/piece_tree.hpp"

namespace markdow {

struct PieceTree::Node {};

PieceTree::PieceTree(uint64_t block_size) : block_size_(block_size) {}
PieceTree::~PieceTree() = default;
bool PieceTree::load(std::shared_ptr<const ByteSource>) { return false; }
EditStatus PieceTree::replace(uint64_t, uint64_t, std::string_view) { return EditStatus::OutOfRange; }
EditStatus PieceTree::undo() { return EditStatus::NothingToUndo; }
uint64_t PieceTree::size() const { return 0; }
uint64_t PieceTree::line_count() const { return 1; }
std::optional<uint64_t> PieceTree::line_start(uint64_t) const { return std::nullopt; }
std::optional<uint64_t> PieceTree::line_of(uint64_t) const { return std::nullopt; }
std::string PieceTree::read(uint64_t, uint64_t) const { return {}; }
uint64_t PieceTree::resident_bytes() const { return 0; }

}  // namespace markdow
