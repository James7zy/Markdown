// Spec MKD-59 P1, P3, P4, P6: Piece Tree against the FlatBuffer oracle.
#include <cstring>

#include "buffer/byte_source.hpp"
#include "buffer/docgen.hpp"
#include "buffer/flat_buffer.hpp"
#include "buffer/hash.hpp"
#include "buffer/piece_tree.hpp"
#include "buffer/rng.hpp"
#include "test.hpp"

using namespace markdow;

namespace {

bool same_queries(const TextBuffer& a, const TextBuffer& b, bench::SplitMix64& rng) {
  if (a.size() != b.size() || a.line_count() != b.line_count()) return false;
  for (int i = 0; i < 8; ++i) {
    const uint64_t line = rng.below(a.line_count() + 2);
    if (a.line_start(line) != b.line_start(line)) return false;
    const uint64_t off = rng.below(a.size() + 2);
    if (a.line_of(off) != b.line_of(off)) return false;
    const uint64_t s = rng.below(a.size() + 1);
    const uint64_t e = s + rng.below(a.size() - s + 2);
    if (a.read(s, e) != b.read(s, e)) return false;
  }
  return true;
}

const char* const kSnippets[] = {"", "a", "\n", "\r\n", "中文", "😀\n", "# 标题\r\n- item\n", "xyz\n\n\n"};

// Random edits and undos at arbitrary (often non-boundary) offsets, compared op by op.
void differential(uint64_t block, uint64_t doc_size, uint64_t seed, int ops) {
  const std::string doc = bench::generate_document(doc_size, seed);
  FlatBuffer flat;
  PieceTree tree(block);
  CHECK(flat.load(memory_source(doc)));
  CHECK(tree.load(memory_source(doc)));
  bench::SplitMix64 rng(seed * 7919 + block);
  for (int i = 0; i < ops; ++i) {
    EditStatus fs, ts;
    const uint64_t pick = rng.below(10);
    if (pick < 2) {
      fs = flat.undo();
      ts = tree.undo();
    } else if (pick < 4) {  // MKD-56 D4
      fs = flat.redo();
      ts = tree.redo();
    } else {
      const uint64_t s = rng.below(flat.size() + 2);
      const uint64_t e = s + rng.below(64);
      const std::string_view text = kSnippets[rng.below(std::size(kSnippets))];
      fs = flat.replace(s, e, text);
      ts = tree.replace(s, e, text);
    }
    CHECK(fs == ts);
    if (!same_queries(flat, tree, rng)) {
      std::fprintf(stderr, "  diverged: block %llu seed %llu op %d\n", static_cast<unsigned long long>(block),
                   static_cast<unsigned long long>(seed), i);
      CHECK(false);
      return;
    }
  }
  CHECK(tree.read(0, tree.size()) == flat.bytes());
  while (flat.undo() == EditStatus::Ok) CHECK(tree.undo() == EditStatus::Ok);
  CHECK(tree.undo() == EditStatus::NothingToUndo);
  CHECK(tree.read(0, tree.size()) == doc);
}

class FailingSource final : public ByteSource {
 public:
  uint64_t size() const override { return 100; }
  bool read_at(uint64_t, std::span<char>) const override { return false; }
};

}  // namespace

TEST(piecetree_matches_flat_random) {
  for (uint64_t block : {16ull, 1000ull, 65536ull})
    for (uint64_t seed : {1ull, 2ull, 7ull}) differential(block, 20000, seed, 600);
}

TEST(piecetree_empty_file) {
  PieceTree t(16);
  CHECK(t.load(memory_source("")));
  CHECK_EQ(t.size(), 0u);
  CHECK_EQ(t.line_count(), 1u);
  CHECK(t.line_start(0) == std::optional<uint64_t>(0));
  CHECK(!t.line_start(1).has_value());
  CHECK(t.line_of(0) == std::optional<uint64_t>(0));
  CHECK(!t.line_of(1).has_value());
  CHECK(t.replace(0, 0, "x\n") == EditStatus::Ok);
  CHECK_EQ(t.line_count(), 2u);
  CHECK(t.undo() == EditStatus::Ok);
  CHECK_EQ(t.size(), 0u);
}

TEST(piecetree_crlf_and_multibyte_across_blocks) {
  // Block size 4 splits "\r\n" and every 3-byte CJK character across pieces.
  const std::string doc = "ab\r\n中文字\r\n😀z\n";
  PieceTree t(4);
  FlatBuffer f;
  CHECK(t.load(memory_source(doc)));
  CHECK(f.load(memory_source(doc)));
  CHECK_EQ(t.line_count(), f.line_count());
  for (uint64_t l = 0; l <= f.line_count(); ++l) CHECK(t.line_start(l) == f.line_start(l));
  for (uint64_t o = 0; o <= doc.size() + 1; ++o) {
    CHECK(t.line_of(o) == f.line_of(o));
    CHECK(t.replace(o, o, "") == f.replace(o, o, ""));  // boundary check without changing content
  }
  CHECK(t.replace(5, 6, "x") == EditStatus::NotCharBoundary);
  CHECK(t.replace(0, 0, "\xC0\xAF") == EditStatus::InvalidUtf8);
  CHECK(t.undo() == EditStatus::NothingToUndo);
}

TEST(piecetree_edit_at_eof_and_undo_to_initial) {
  const std::string doc = bench::generate_document(5000, 3);
  PieceTree t(64);
  CHECK(t.load(memory_source(doc)));
  CHECK(t.replace(doc.size(), doc.size(), "tail\n") == EditStatus::Ok);
  CHECK(t.replace(0, 10, "") == EditStatus::Ok);
  CHECK(t.replace(t.size() + 1, t.size() + 1, "x") == EditStatus::OutOfRange);
  CHECK(t.read(t.size() - 5, t.size()) == "tail\n");
  CHECK(t.undo() == EditStatus::Ok);
  CHECK(t.undo() == EditStatus::Ok);
  CHECK(fnv1a64(t.read(0, t.size())) == fnv1a64(doc));
}

TEST(piecetree_load_resets_and_fails_cleanly) {
  PieceTree t(16);
  CHECK(t.load(memory_source("abc\n")));
  CHECK(t.replace(0, 0, "x") == EditStatus::Ok);
  CHECK(!t.load(std::make_shared<FailingSource>()));
  CHECK_EQ(t.size(), 0u);
  CHECK_EQ(t.line_count(), 1u);
  CHECK(t.undo() == EditStatus::NothingToUndo);
}

TEST(piecetree_undo_keeps_no_copy) {
  const std::string doc = bench::generate_document(4u << 20, 1);
  PieceTree t;
  CHECK(t.load(memory_source(doc)));
  (void)t.read(0, 1);  // the fixed 64 KiB read cache is not a copy; allocate it before measuring
  const uint64_t before = t.resident_bytes();
  CHECK(t.replace(0, t.size(), "") == EditStatus::Ok);
  CHECK(t.resident_bytes() <= before + (64u << 10));
  CHECK(t.undo() == EditStatus::Ok);
  CHECK(t.read(0, t.size()) == doc);
}

TEST(piecetree_redo_keeps_no_copy) {  // MKD-56 D5
  const std::string doc = bench::generate_document(4u << 20, 1);
  PieceTree t;
  CHECK(t.load(memory_source(doc)));
  (void)t.read(0, 1);
  const uint64_t before = t.resident_bytes();
  CHECK(t.replace(0, t.size(), "") == EditStatus::Ok);
  CHECK(t.undo() == EditStatus::Ok);
  CHECK(t.resident_bytes() <= before + (64u << 10));
  CHECK(t.redo() == EditStatus::Ok);
  CHECK(t.size() == 0);
  CHECK(t.resident_bytes() <= before + (64u << 10));
  CHECK(t.undo() == EditStatus::Ok);
  CHECK(t.read(0, t.size()) == doc);
}

TEST(piecetree_read_does_not_copy_source) {
  const std::string doc = bench::generate_document(4u << 20, 2);
  PieceTree t;
  CHECK(t.load(memory_source(doc)));
  CHECK(t.resident_bytes() < (256u << 10));  // ~64 pieces + one 64 KiB read cache
}

namespace {
// Serves bytes but fails exactly one read: the n-th call to read_at (gate-2 Minor-1).
class FlakySource final : public ByteSource {
 public:
  FlakySource(std::string bytes, int fail_call) : bytes_(std::move(bytes)), fail_call_(fail_call) {}
  uint64_t size() const override { return bytes_.size(); }
  bool read_at(uint64_t offset, std::span<char> out) const override {
    if (++calls_ == fail_call_) return false;
    if (offset > bytes_.size() || out.size() > bytes_.size() - offset) return false;
    std::memcpy(out.data(), bytes_.data() + offset, out.size());
    return true;
  }

 private:
  std::string bytes_;
  int fail_call_;
  mutable int calls_ = 0;
};
}  // namespace

TEST(piecetree_transient_read_failure_is_not_cached) {
  const std::string doc = "a\nb\nc\nd\n";
  PieceTree t(8);
  CHECK(t.load(std::make_shared<FlakySource>(doc, 2)));  // call 1 is the load scan; call 2 fails
  (void)t.read(0, 1);                                   // hits the failing read
  CHECK(t.read(0, t.size()) == doc);                    // the next read goes back to the source
  CHECK(t.replace(1, 1, "Z") == EditStatus::Ok);
  CHECK(t.read(0, t.size()) == "aZ\nb\nc\nd\n");
  CHECK_EQ(t.line_count(), 5u);
  CHECK(t.line_start(1) == std::optional<uint64_t>(3));
}

TEST(read_exact_bounds_and_edited_bytes) {
  FlatBuffer flat;
  PieceTree tree(4);
  const std::string original = std::string("a\0", 2) + "中\r\nxyz";
  for (TextBuffer* b : {static_cast<TextBuffer*>(&flat), static_cast<TextBuffer*>(&tree)}) {
    CHECK(b->load(memory_source(original)));
    CHECK(b->read_exact(original.size(), {}));
    CHECK(!b->read_exact(original.size() + 1, {}));
    std::string part(5, ' ');
    CHECK(!b->read_exact(UINT64_MAX, part));
    CHECK(!b->read_exact(original.size() - 1, part));
    CHECK(b->read_exact(1, part));
    CHECK_EQ(part, original.substr(1, 5));
    CHECK_EQ(b->replace(2, 5, "🙂"), EditStatus::Ok);
    const auto edited = original.substr(0, 2) + "🙂" + original.substr(5);
    const auto check = [&](const std::string& wanted) {
      std::string out(wanted.size(), '?');
      CHECK_EQ(b->size(), wanted.size());
      CHECK(b->read_exact(0, out));
      CHECK_EQ(out, wanted);
    };
    check(edited);
    CHECK_EQ(b->undo(), EditStatus::Ok);
    check(original);
    CHECK_EQ(b->redo(), EditStatus::Ok);
    check(edited);
  }
}

TEST(read_exact_fails_for_any_block_and_allows_retry) {
  const std::string original = "abcdefghijkl";
  for (int block = 0; block < 3; ++block) {
    PieceTree tree(4);
    CHECK(tree.load(std::make_shared<FlakySource>(original, 4 + block)));
    std::string out(original.size(), '?');
    CHECK(!tree.read_exact(0, out));
    CHECK(tree.read_exact(0, out));
    CHECK_EQ(out, original);
  }
}

TEST(piecetree_reload_releases_history_storage_and_source) {
  PieceTree tree;
  CHECK(tree.load(memory_source("")));
  const auto empty = tree.resident_bytes();
  auto source = memory_source(std::string(8192, 'a'));
  std::weak_ptr<const ByteSource> original = source;
  CHECK(tree.load(std::move(source)));
  CHECK_EQ(tree.read(0, 1), "a");
  for (int i = 0; i < 512; ++i) CHECK_EQ(tree.replace(0, 0, "x"), EditStatus::Ok);
  for (int i = 0; i < 512; ++i) CHECK_EQ(tree.undo(), EditStatus::Ok);
  CHECK_EQ(tree.redo(), EditStatus::Ok);
  CHECK(!original.expired());
  CHECK_EQ(tree.read(0, 2), "xa");
  CHECK(tree.resident_bytes() > empty);
  CHECK(tree.load(memory_source("")));
  CHECK(original.expired());
  CHECK_EQ(tree.resident_bytes(), empty);
  CHECK_EQ(tree.undo(), EditStatus::NothingToUndo);
  CHECK_EQ(tree.redo(), EditStatus::NothingToRedo);
}

TEST(piecetree_storage_breakdown_matches_total) {
  PieceTree tree;
  CHECK(tree.load(memory_source(std::string(65536, 'b'))));
  CHECK_EQ(tree.read(2, 3), "b");
  CHECK_EQ(tree.replace(1, 3, std::string(1000, 'x')), EditStatus::Ok);
  CHECK_EQ(tree.replace(4, 5, "y"), EditStatus::Ok);
  CHECK_EQ(tree.undo(), EditStatus::Ok);
  const auto bytes = tree.storage_bytes();
  CHECK_EQ(bytes.total(), tree.resident_bytes());
  CHECK(bytes.nodes > 0 && bytes.additions >= 1001 && bytes.cache >= 65536);
  CHECK(bytes.undo > 0 && bytes.redo > 0);
}

TEST(snapshot_boundaries_and_lifetime) {
  std::shared_ptr<const ByteSource> view;
  std::weak_ptr<const ByteSource> base;
  const std::string bom = "\xef\xbb\xbf";
  const std::string expected = bom + "中🙂\r\nend";
  {
    PieceTree t(2);
    CHECK(t.load(memory_source("")));
    auto empty = t.snapshot(0);
    CHECK(empty && empty->source && empty->source->read_at(0, {}));
    if (!empty || !empty->source) return;
    CHECK_EQ(empty->source->size(), 0u);
    CHECK(!empty->source->read_at(1, {}));
    CHECK(t.load(memory_source(bom)));
    auto signature = t.snapshot(128);
    std::string header(3, '?');
    CHECK(signature && signature->source && signature->source->read_at(0, header));
    CHECK_EQ(header, bom);
    auto initial = memory_source(bom + "中a\r\nend");
    base = initial;
    CHECK(t.load(std::move(initial)));
    CHECK_EQ(t.replace(6, 7, "🙂"), EditStatus::Ok);
    auto snap = t.snapshot(1024);
    CHECK(snap && snap->source);
    if (!snap || !snap->source) return;
    CHECK_EQ(snap->added_bytes, 4u);
    view = snap->source;
    CHECK_EQ(t.undo(), EditStatus::Ok);
    CHECK_EQ(t.redo(), EditStatus::Ok);
    CHECK_EQ(t.replace(0, t.size(), "other"), EditStatus::Ok);
    CHECK(t.load(memory_source("new")));
  }
  CHECK(!base.expired());
  CHECK_EQ(view->size(), expected.size());
  for (size_t i = 0; i <= expected.size(); ++i) {
    for (size_t n = 0; n <= expected.size() - i; ++n) {
      std::string out(n, '?');
      CHECK(view->read_at(i, out));
      CHECK_EQ(out, expected.substr(i, n));
    }
  }
  std::string out(1, '?');
  CHECK(!view->read_at(view->size(), out));
  CHECK(!view->read_at(UINT64_MAX, out));
  view.reset();
  CHECK(base.expired());
}

TEST(snapshot_budget_counts_only_active_pieces_and_bytes) {
  PieceTree t;
  auto initial = memory_source("abc");
  std::weak_ptr<const ByteSource> base = initial;
  CHECK(t.load(std::move(initial)));
  CHECK_EQ(t.replace(0, 3, std::string(65536, 'x')), EditStatus::Ok);
  CHECK_EQ(t.replace(1, t.size(), "y"), EditStatus::Ok);
  auto snap = t.snapshot(256);
  CHECK(snap && snap->source);
  if (!snap || !snap->source) return;
  CHECK_EQ(snap->added_bytes, 2u);
  CHECK(snap->index_bytes > 0);
  const auto budget = snap->index_bytes + snap->added_bytes;
  CHECK(t.snapshot(budget));
  auto fail = t.snapshot(budget - 1);
  CHECK(!fail && fail.error() == SnapshotError::BudgetExceeded);
  CHECK_EQ(t.read(0, 2), "xy");
  CHECK_EQ(t.undo(), EditStatus::Ok);
  CHECK_EQ(t.size(), 65536u);
  CHECK_EQ(t.redo(), EditStatus::Ok);
  CHECK(t.load(memory_source("")));
  CHECK(base.expired());
  std::string out(2, '?');
  CHECK(snap->source->read_at(0, out));
  CHECK_EQ(out, "xy");
}

TEST(snapshot_propagates_source_failure_without_prefetch) {
  PieceTree t;
  CHECK(t.load(std::make_shared<FlakySource>("original", 2)));
  auto snap = t.snapshot(128);
  CHECK(snap && snap->source);
  if (!snap || !snap->source) return;
  std::string out(8, '?');
  CHECK(!snap->source->read_at(0, out));
  CHECK(snap->source->read_at(0, out));
  CHECK_EQ(out, "original");
}

TEST(snapshot_random_retained_views_match_independent_bytes) {
  PieceTree t(7);
  std::string doc = "a\nb\n";
  CHECK(t.load(memory_source(doc)));
  bench::SplitMix64 rng(56);
  std::vector<std::pair<std::shared_ptr<const ByteSource>, std::string>> held;
  for (int i = 0; i < 600; ++i) {
    const auto start = rng.below(doc.size() + 1);
    const auto n = rng.below(std::min<uint64_t>(doc.size() - start, 4) + 1);
    const std::string add(rng.below(7), static_cast<char>('a' + rng.below(26)));
    CHECK_EQ(t.replace(start, start + n, add), EditStatus::Ok);
    doc.replace(start, n, add);
    if (i % 20 == 0) {
      auto snap = t.snapshot(65536);
      CHECK(snap && snap->source);
      if (!snap || !snap->source) return;
      held.emplace_back(snap->source, doc);
    }
  }
  for (const auto& [view, expected] : held) {
    std::string out(expected.size(), '?');
    CHECK_EQ(view->size(), out.size());
    CHECK(view->read_at(0, out));
    CHECK_EQ(out, expected);
  }
}
