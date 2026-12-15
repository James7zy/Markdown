#include "buffer/piece_tree.hpp"

#include <algorithm>
#include <cstring>

#include "buffer/utf8.hpp"

namespace markdow {

struct PieceTree::Node {
  Piece piece;
  uint64_t prio = 0;
  uint64_t bytes = 0;  // subtree totals
  uint64_t lines = 0;
  Tree left, right;
};

namespace {

using Node = PieceTree::Node;

uint64_t bytes_of(const Node* n) { return n ? n->bytes : 0; }
uint64_t lines_of(const Node* n) { return n ? n->lines : 0; }

uint64_t count_nodes(const Node* n) { return n ? 1 + count_nodes(n->left.get()) + count_nodes(n->right.get()) : 0; }

uint64_t count_lf(std::string_view s) { return static_cast<uint64_t>(std::count(s.begin(), s.end(), '\n')); }

}  // namespace

void PieceTree::update(Node* n) {
  n->bytes = n->piece.length + bytes_of(n->left.get()) + bytes_of(n->right.get());
  n->lines = n->piece.newlines + lines_of(n->left.get()) + lines_of(n->right.get());
}

PieceTree::PieceTree(uint64_t block_size) : block_size_(block_size ? block_size : 1) {}

PieceTree::~PieceTree() = default;

PieceTree::Tree PieceTree::make_node(const Piece& p) {
  // xorshift64*: deterministic priorities, so equal edit sequences build equal trees.
  prio_state_ ^= prio_state_ >> 12;
  prio_state_ ^= prio_state_ << 25;
  prio_state_ ^= prio_state_ >> 27;
  auto n = std::make_unique<Node>();
  n->piece = p;
  n->prio = prio_state_ * 0x2545F4914F6CDD1Dull;
  update(n.get());
  ++nodes_;
  return n;
}

std::string_view PieceTree::piece_bytes(const Piece& p, uint64_t offset, uint64_t len, bool* ok) const {
  if (p.added) return std::string_view(add_).substr(p.offset + offset, len);
  // Source pieces never cross a block boundary (load aligns them; splits only shrink), so one
  // cached block serves every read inside a piece.
  const uint64_t at = p.offset + offset;
  const uint64_t block = at / block_size_;
  if (block != cache_block_) {
    const uint64_t start = block * block_size_;
    const uint64_t n = std::min(block_size_, src_->size() - start);
    cache_.resize(n);
    if (src_->read_at(start, std::span<char>(cache_.data(), n))) {
      cache_block_ = block;
    } else {
      // Navigation still needs a bounded view of the requested length. Checked readers
      // must reject the entire range even when subsequent blocks succeed.
      if (ok) *ok = false;
      std::fill(cache_.begin(), cache_.end(), '\0');
      cache_block_ = UINT64_MAX;
    }
  }
  return std::string_view(cache_).substr(at - block * block_size_, len);
}

uint64_t PieceTree::count_newlines(const Piece& p, uint64_t from, uint64_t to) const {
  return count_lf(piece_bytes(p, from, to - from));
}

std::pair<PieceTree::Tree, PieceTree::Tree> PieceTree::split(Tree t, uint64_t pos) {
  if (!t) return {nullptr, nullptr};
  const uint64_t lb = bytes_of(t->left.get());
  const uint64_t len = t->piece.length;
  if (pos <= lb) {
    auto [a, b] = split(std::move(t->left), pos);
    t->left = std::move(b);
    update(t.get());
    return {std::move(a), std::move(t)};
  }
  if (pos >= lb + len) {
    auto [a, b] = split(std::move(t->right), pos - lb - len);
    t->right = std::move(a);
    update(t.get());
    return {std::move(t), std::move(b)};
  }
  // pos falls inside this node's piece: cut the piece in two.
  const uint64_t k = pos - lb;
  Piece right = t->piece;
  right.offset += k;
  right.length = len - k;
  right.newlines = count_newlines(t->piece, k, len);
  t->piece.length = k;
  t->piece.newlines -= right.newlines;
  Tree rest = std::move(t->right);
  update(t.get());
  return {std::move(t), merge(make_node(right), std::move(rest))};
}

PieceTree::Tree PieceTree::merge(Tree a, Tree b) {
  if (!a) return b;
  if (!b) return a;
  if (a->prio > b->prio) {
    a->right = merge(std::move(a->right), std::move(b));
    update(a.get());
    return a;
  }
  b->left = merge(std::move(a), std::move(b->left));
  update(b.get());
  return b;
}

void PieceTree::reset() {
  snapshot_key_.reset();
  root_.reset();
  std::vector<UndoRecord>().swap(undo_);
  std::vector<UndoRecord>().swap(redo_);
  std::string().swap(add_);
  src_.reset();
  std::string().swap(cache_);
  cache_block_ = UINT64_MAX;
  nodes_ = 0;
}

void PieceTree::append_block(std::string_view bytes) {
  auto next = make_node({false, size(), bytes.size(), count_lf(bytes)});
  root_ = merge(std::move(root_), std::move(next));
}

bool PieceTree::Builder::fits(uint64_t length, uint64_t node_budget) {
  return length / block_size + (length % block_size != 0) <= node_budget / sizeof(Node);
}

bool PieceTree::Builder::append(std::string_view bytes) {
  if (!tree_ || bytes.empty() || bytes.size() > block_size || tree_->size() % block_size) return false;
  tree_->append_block(bytes);
  return true;
}

std::unique_ptr<PieceTree> PieceTree::Builder::finish(std::shared_ptr<const ByteSource> stable) {
  if (!tree_ || !stable || tree_->size() != stable->size()) return {};
  tree_->src_ = std::move(stable);
  return std::move(tree_);
}

bool PieceTree::load(std::shared_ptr<const ByteSource> src) {
  reset();
  src_ = std::move(src);
  const uint64_t size = src_->size();
  std::string block;
  for (uint64_t at = 0; at < size; at += block_size_) {
    const uint64_t n = std::min(block_size_, size - at);
    block.resize(n);
    if (!src_->read_at(at, std::span<char>(block.data(), n))) {
      reset();
      return false;
    }
    append_block(block);
  }
  return true;
}

uint64_t PieceTree::size() const { return bytes_of(root_.get()); }

uint64_t PieceTree::line_count() const { return lines_of(root_.get()) + 1; }

bool PieceTree::is_boundary(uint64_t pos) const {
  if (pos >= size()) return pos == size();
  const Node* n = root_.get();
  while (n) {
    const uint64_t lb = bytes_of(n->left.get());
    if (pos < lb) {
      n = n->left.get();
    } else if (pos < lb + n->piece.length) {
      const auto c = static_cast<unsigned char>(piece_bytes(n->piece, pos - lb, 1)[0]);
      return (c & 0xC0) != 0x80;
    } else {
      pos -= lb + n->piece.length;
      n = n->right.get();
    }
  }
  return false;
}

EditStatus PieceTree::replace(uint64_t start, uint64_t end, std::string_view bytes) {
  if (start > end || end > size()) return EditStatus::OutOfRange;
  if (!is_boundary(start) || !is_boundary(end)) return EditStatus::NotCharBoundary;
  if (!is_valid_utf8(bytes)) return EditStatus::InvalidUtf8;
  if (start == end && bytes.empty()) return EditStatus::Ok;  // no-op: not recorded
  Tree inserted;
  if (!bytes.empty()) {
    inserted = make_node({true, add_.size(), bytes.size(), count_lf(bytes)});
    add_.append(bytes);
  }
  undo_.push_back(swap({start, end - start, std::move(inserted)}));
  drop_redo();
  return EditStatus::Ok;
}

PieceTree::UndoRecord PieceTree::swap(UndoRecord r) {
  snapshot_key_.reset();
  const uint64_t len = bytes_of(r.other.get());
  auto [left, rest] = split(std::move(root_), r.start);
  auto [cur, right] = split(std::move(rest), r.cur_len);
  root_ = merge(merge(std::move(left), std::move(r.other)), std::move(right));
  return {r.start, len, std::move(cur)};
}

void PieceTree::drop_redo() {
  for (const UndoRecord& r : redo_) nodes_ -= count_nodes(r.other.get());  // add-buffer bytes stay (append-only)
  redo_.clear();
}

EditStatus PieceTree::undo() {
  if (undo_.empty()) return EditStatus::NothingToUndo;
  UndoRecord r = std::move(undo_.back());
  undo_.pop_back();
  redo_.push_back(swap(std::move(r)));
  return EditStatus::Ok;
}

EditStatus PieceTree::redo() {
  if (redo_.empty()) return EditStatus::NothingToRedo;
  UndoRecord r = std::move(redo_.back());
  redo_.pop_back();
  undo_.push_back(swap(std::move(r)));
  return EditStatus::Ok;
}

std::optional<uint64_t> PieceTree::line_start(uint64_t line) const {
  if (line == 0) return 0;
  if (line >= line_count()) return std::nullopt;
  uint64_t k = line;  // find the k-th newline; the line starts right after it
  uint64_t base = 0;
  const Node* n = root_.get();
  while (n) {
    const uint64_t ll = lines_of(n->left.get());
    if (k <= ll) {
      n = n->left.get();
      continue;
    }
    k -= ll;
    base += bytes_of(n->left.get());
    if (k <= n->piece.newlines) {
      const std::string_view s = piece_bytes(n->piece, 0, n->piece.length);
      for (uint64_t i = 0; i < s.size(); ++i)
        if (s[i] == '\n' && --k == 0) return base + i + 1;
      return std::nullopt;  // counts out of sync with the bytes: source changed (ADR-0003 §5)
    }
    k -= n->piece.newlines;
    base += n->piece.length;
    n = n->right.get();
  }
  return std::nullopt;
}

std::optional<uint64_t> PieceTree::line_of(uint64_t offset) const {
  if (offset > size()) return std::nullopt;
  uint64_t lines = 0;  // newlines strictly before offset
  const Node* n = root_.get();
  while (n) {
    const uint64_t lb = bytes_of(n->left.get());
    if (offset < lb) {
      n = n->left.get();
      continue;
    }
    lines += lines_of(n->left.get());
    offset -= lb;
    if (offset <= n->piece.length) {
      lines += count_newlines(n->piece, 0, offset);
      break;
    }
    lines += n->piece.newlines;
    offset -= n->piece.length;
    n = n->right.get();
  }
  return lines;
}

std::string PieceTree::read(uint64_t start, uint64_t end) const {
  if (start > end || end > size()) return {};
  std::string out(end - start, '\0');
  read_exact(start, out);
  return out;
}

bool PieceTree::read_exact(uint64_t start, std::span<char> out) const {
  if (start > size() || out.size() > size() - start) return false;
  if (out.empty()) return true;
  const uint64_t end = start + out.size();
  bool ok = true;
  // In-order walk over the pieces that overlap [start, end); base is the subtree's first offset.
  const auto walk = [&](auto&& self, const Node* n, uint64_t base) -> void {
    if (!n || base >= end || base + n->bytes <= start) return;
    const uint64_t lb = bytes_of(n->left.get());
    self(self, n->left.get(), base);
    const uint64_t ps = base + lb;
    const uint64_t pe = ps + n->piece.length;
    const uint64_t s = std::max(ps, start), e = std::min(pe, end);
    if (s < e) {
      const auto bytes = piece_bytes(n->piece, s - ps, e - s, &ok);
      std::memcpy(out.data() + (s - start), bytes.data(), bytes.size());
    }
    self(self, n->right.get(), pe);
  };
  walk(walk, root_.get(), 0);
  return ok;
}

namespace {

// The next entry's start (or EOF) is the current run's end.
struct Run {
  uint64_t start;
  uint64_t offset;
  uint64_t live_add;  // UINT64_MAX for original file bytes; offset otherwise
};

struct SnapshotSource final : ByteSource {
  std::shared_ptr<const ByteSource> original;
  std::unique_ptr<Run[]> runs;
  std::unique_ptr<char[]> additions;
  std::shared_ptr<const int> key;
  uint64_t add_end = 0, priority = 0;
  uint64_t count = 0;
  uint64_t length = 0;

  uint64_t size() const override { return length; }

  bool read_at(uint64_t offset, std::span<char> out) const override {
    if (offset > length || out.size() > length - offset) return false;
    if (out.empty()) return true;
    const Run* end = runs.get() + count;
    const Run* first = runs.get();
    auto run = std::upper_bound(first, end, offset, [](uint64_t at, const Run& r) { return at < r.start; }) - 1;
    while (!out.empty()) {
      const uint64_t limit = run + 1 == end ? length : (run + 1)->start;
      const auto n = std::min<uint64_t>(limit - offset, out.size());
      const auto from = run->offset + (offset - run->start);
      if (run->live_add != UINT64_MAX) {
        std::memcpy(out.data(), additions.get() + from, n);
      } else if (!original->read_at(from, out.first(n))) {
        return false;
      }
      out = out.subspan(n);
      offset += n;
      ++run;
    }
    return true;
  }
};

}  // namespace

std::expected<BufferSnapshot, SnapshotError> PieceTree::snapshot(uint64_t budget) {
  const auto walk = [](auto&& self, const Node* node, const auto& visit) -> bool {
    return !node || (self(self, node->left.get(), visit) && visit(node->piece) &&
                     self(self, node->right.get(), visit));
  };

  // Charge each run before allocating. Deleted and undone pieces do not count.
  uint64_t count = 0, added = 0;
  const auto charge = [&](const Piece& p) {
    if (budget < sizeof(Run)) return false;
    budget -= sizeof(Run);
    ++count;
    if (p.added) {
      if (budget < p.length) return false;
      budget -= p.length;
      added += p.length;
    }
    return true;
  };
  if (!walk(walk, root_.get(), charge)) return std::unexpected(SnapshotError::BudgetExceeded);

  try {
    auto view = std::make_shared<SnapshotSource>();
    view->key = snapshot_key_.lock();
    if (!view->key) snapshot_key_ = view->key = std::make_shared<const int>(0);
    view->add_end = add_.size();
    view->priority = prio_state_;
    if (count) view->runs = std::make_unique_for_overwrite<Run[]>(count);
    if (added) view->additions = std::make_unique_for_overwrite<char[]>(added);
    if (size() > added) view->original = src_;
    uint64_t cursor = 0;
    walk(walk, root_.get(), [&](const Piece& p) {
      view->runs[view->count++] = {view->length, p.added ? cursor : p.offset, p.added ? p.offset : UINT64_MAX};
      if (p.added) {
        std::memcpy(view->additions.get() + cursor, add_.data() + p.offset, p.length);
        cursor += p.length;
      }
      view->length += p.length;
      return true;
    });
    return BufferSnapshot{std::move(view), count * sizeof(Run), added};
  } catch (const std::bad_alloc&) {
    return std::unexpected(SnapshotError::AllocationFailed);
  }
}

std::expected<PieceTree::Patch, PieceTree::PatchError> PieceTree::prepare_patch(
    const ByteSource& snapshot, std::span<const uint64_t> hits, uint64_t removed, std::string replacement,
    const std::atomic_bool& stop, uint64_t node_budget) {
  using E = PatchError;
  const auto* view = dynamic_cast<const SnapshotSource*>(&snapshot);
  if (!view || hits.empty() || !removed || !is_valid_utf8(replacement)) return std::unexpected(E::Invalid);
  uint64_t next = 0;
  for (auto at : hits) {
    if (stop.load()) return std::unexpected(E::Cancelled);
    if (at < next || at > view->length || removed > view->length - at) return std::unexpected(E::Invalid);
    next = at + removed;
  }
  if (replacement.size() > (UINT64_MAX - view->length) / hits.size()) return std::unexpected(E::BudgetExceeded);

  // Include each touched piece in full. This makes both commit splits land on existing boundaries.
  auto* end = view->runs.get() + view->count;
  auto containing = [&](uint64_t at) {
    return std::upper_bound(view->runs.get(), end, at, [](uint64_t pos, const Run& r) { return pos < r.start; }) - 1;
  };
  auto run = containing(hits.front());
  const auto last = containing(next - 1);
  const auto limit = last + 1 == end ? view->length : (last + 1)->start;
  Patch patch;
  patch.key_ = view->key;
  patch.start_ = run->start;
  patch.length_ = limit - run->start;
  patch.staged_ = std::make_unique<PieceTree>();
  auto& tree = *patch.staged_;
  tree.prio_state_ = view->priority;
  tree.add_ = std::move(replacement);
  const Piece inserted{true, view->add_end, tree.add_.size(), count_lf(tree.add_)};
  auto append = [&](Piece piece) {
    if (node_budget < sizeof(Node)) return false;
    node_budget -= sizeof(Node);
    auto node = tree.make_node(piece);
    tree.root_ = merge(std::move(tree.root_), std::move(node));
    return true;
  };

  // Cache one logical block, even when each individual gap is only one byte.
  char block[65536];
  uint64_t base = 0, high = 0;
  E error = E::ReadFailed;
  auto load = [&](uint64_t at) {
    if (stop.load()) { error = E::Cancelled; return false; }
    if (base <= at && at < high) return true;
    base = at - at % sizeof block;
    high = base + std::min<uint64_t>(view->length - base, sizeof block);
    return view->read_at(base, std::span(block).first(high - base));
  };
  uint64_t pos = patch.start_;
  char left = 0;
  auto keep = [&](uint64_t to) {
    while (pos < to) {
      if (!load(pos)) return false;
      while (run + 1 != end && (run + 1)->start <= pos) ++run;
      const auto until = std::min({to, high, run + 1 == end ? view->length : (run + 1)->start});
      const bool added = run->live_add != UINT64_MAX;
      const auto offset = (added ? run->live_add : run->offset) + (pos - run->start);
      const std::string_view part(block + (pos - base), until - pos);
      if (!append({added, offset, part.size(), count_lf(part)})) { error = E::BudgetExceeded; return false; }
      left = part.back();
      pos = until;
    }
    return true;
  };
  if (pos && pos == hits.front() && tree.add_.empty()) {
    if (!load(pos - 1)) return std::unexpected(error);
    left = block[pos - 1 - base];
  }
  for (auto at : hits) {
    if (!keep(at)) return std::unexpected(error);
    const auto after = at + removed;
    if (!load(at)) return std::unexpected(error);
    if (!is_char_boundary({block, high - base}, at - base)) return std::unexpected(E::Invalid);
    if (removed != tree.add_.size()) patch.changed_ = true;
    while (!patch.changed_ && pos < after) {
      if (!load(pos)) return std::unexpected(error);
      const auto n = std::min(after, high) - pos;
      patch.changed_ = std::memcmp(block + (pos - base), tree.add_.data() + (pos - at), n) != 0;
      pos += n;
    }
    pos = after;
    if (pos < view->length) {
      if (!load(pos)) return std::unexpected(error);
      if (!is_char_boundary({block, high - base}, pos - base)) return std::unexpected(E::Invalid);
    }
    if (inserted.length) {
      if (!append(inserted)) return std::unexpected(E::BudgetExceeded);
      left = tree.add_.back();
    }
  }
  patch.caret_ = patch.start_ + tree.size();
  if (left == '\r' && pos < view->length && block[pos - base] == '\n') --patch.caret_;
  if (!keep(limit)) return std::unexpected(error);
  if (stop.load()) return std::unexpected(E::Cancelled);
  return patch;
}

bool PieceTree::commit(Patch&& patch) {
  if (!patch.changed_ || !patch.staged_ || snapshot_key_.lock() != patch.key_) return false;
  auto& staged = *patch.staged_;
  // All throwing operations precede the first mutation. Only re-link existing nodes below.
  if (undo_.size() == undo_.capacity()) undo_.reserve(undo_.size() * 2 + 1);
  add_.append(staged.add_);
  nodes_ += staged.nodes_;
  prio_state_ = staged.prio_state_;
  undo_.push_back(swap({patch.start_, patch.length_, std::move(staged.root_)}));
  drop_redo();
  patch.staged_.reset();
  return true;
}

PieceTree::Storage PieceTree::storage_bytes() const {
  return {nodes_ * sizeof(Node), add_.capacity(), cache_.capacity(),
          undo_.capacity() * sizeof(UndoRecord), redo_.capacity() * sizeof(UndoRecord)};
}

uint64_t PieceTree::resident_bytes() const { return storage_bytes().total(); }

}  // namespace markdow
