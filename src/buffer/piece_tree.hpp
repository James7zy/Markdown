// Piece Tree candidate (spec MKD-59, ADR-0003): pieces reference the source file or an append-only add buffer,
// kept in an implicit treap augmented with subtree byte and newline counts. The source is never copied whole.
#pragma once
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "buffer/text_buffer.hpp"

namespace markdow {

class PieceTree final : public TextBuffer {
 public:
  class Builder;
  class Patch;
  enum class PatchError { Invalid, ReadFailed, Cancelled, BudgetExceeded };
  // Build only on an immutable PieceTree snapshot. Offsets are sorted, non-overlapping UTF-8 matches.
  static std::expected<Patch, PatchError> prepare_patch(const ByteSource& snapshot, std::span<const uint64_t> hits,
      uint64_t removed, std::string replacement, const std::atomic_bool& stop, uint64_t node_budget);
  // Only the originating, still-current tree may consume this patch. No source reads.
  bool commit(Patch&& patch);

  // block_size: initial piece size and read-cache block; tests use tiny blocks to create many pieces.
  explicit PieceTree(uint64_t block_size = 64u << 10);
  ~PieceTree() override;
  PieceTree(const PieceTree&) = delete;
  PieceTree& operator=(const PieceTree&) = delete;

  bool load(std::shared_ptr<const ByteSource> src) override;
  EditStatus replace(uint64_t start, uint64_t end, std::string_view bytes) override;
  EditStatus undo() override;
  EditStatus redo() override;
  uint64_t size() const override;
  uint64_t line_count() const override;
  std::optional<uint64_t> line_start(uint64_t line) const override;
  std::optional<uint64_t> line_of(uint64_t offset) const override;
  std::string read(uint64_t start, uint64_t end) const override;
  bool read_exact(uint64_t offset, std::span<char> out) const override;
  // Capacity estimates exclude the shared source, container headers and allocator overhead.
  struct Storage {
    uint64_t nodes, additions, cache, undo, redo;
    uint64_t total() const { return nodes + additions + cache + undo + redo; }
  };
  Storage storage_bytes() const;
  // Captured on the editing thread. The budget covers the index and visible added bytes.
  std::expected<BufferSnapshot, SnapshotError> snapshot(uint64_t budget) override;
  uint64_t resident_bytes() const override;

 public:
  struct Node;  // treap node, defined in piece_tree.cpp

 private:
  struct Piece {
    bool added;       // false: source file, true: add buffer
    uint64_t offset;  // into the source or the add buffer
    uint64_t length;
    uint64_t newlines;
  };
  using Tree = std::unique_ptr<Node>;
  // The document holds cur_len bytes at start; swapping in the pieces `other` reverts the edit (undo
  // stack) or re-applies it (redo stack). Pieces move between the tree and the records: no byte copies.
  struct UndoRecord {
    uint64_t start;
    uint64_t cur_len;
    Tree other;
  };

  static void update(Node* n);
  Tree make_node(const Piece& p);
  std::pair<Tree, Tree> split(Tree t, uint64_t pos);
  static Tree merge(Tree a, Tree b);
  // Bytes of [offset, offset + len) inside one piece; valid until the next call.
  std::string_view piece_bytes(const Piece& p, uint64_t offset, uint64_t len, bool* ok = nullptr) const;
  uint64_t count_newlines(const Piece& p, uint64_t from, uint64_t to) const;
  bool is_boundary(uint64_t pos) const;
  void append_block(std::string_view bytes);
  void reset();
  UndoRecord swap(UndoRecord r);  // applies r, returns the record that reverses it
  void drop_redo();

  uint64_t block_size_;
  std::shared_ptr<const ByteSource> src_;
  std::string add_;
  Tree root_;
  std::weak_ptr<const int> snapshot_key_;
  std::vector<UndoRecord> undo_;
  std::vector<UndoRecord> redo_;
  uint64_t nodes_ = 0;
  uint64_t prio_state_ = 0x2545F4914F6CDD1Dull;
  mutable uint64_t cache_block_ = UINT64_MAX;
  mutable std::string cache_;
};

class PieceTree::Patch {
 public:
  bool changed() const { return changed_; }
  uint64_t caret() const { return caret_; }

 private:
  friend class PieceTree;
  std::shared_ptr<const int> key_;
  std::unique_ptr<PieceTree> staged_;
  uint64_t start_ = 0, length_ = 0, caret_ = 0;
  bool changed_ = false;
};

// Count newlines while copying blocks, before the private byte source can be opened.
// finish() must receive the stable copy of exactly the bytes appended in order.
class PieceTree::Builder {
 public:
  static constexpr uint64_t block_size = 64u << 10;
  static bool fits(uint64_t length, uint64_t node_budget);
  bool append(std::string_view bytes);
  std::unique_ptr<PieceTree> finish(std::shared_ptr<const ByteSource> stable);

 private:
  std::unique_ptr<PieceTree> tree_ = std::make_unique<PieceTree>(block_size);
};

}  // namespace markdow
