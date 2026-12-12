#include <algorithm>
#include <cstdio>

#include "buffer/docgen.hpp"
#include "buffer/flat_buffer.hpp"
#include "buffer/hash.hpp"
#include "buffer/registry.hpp"
#include "buffer/trace.hpp"
#include "buffer/utf8.hpp"
#include "buffer/verify.hpp"
#include "test.hpp"

using namespace markdow;
using namespace markdow::bench;

static const std::string& doc64k() {
  static const std::string d = generate_document(65536, 1);
  return d;
}

TEST(registry_knows_flat) {
  CHECK(make_buffer("flat") != nullptr);
  CHECK(make_buffer("nope") == nullptr);
}

TEST(verify_flat_passes_all_kinds) {
  for (auto k : {TraceKind::Typing, TraceKind::Random, TraceKind::Seek, TraceKind::Mixed}) {
    const auto t = generate_trace(k, 1, doc64k(), trace_plan(65536));
    CHECK(!t.ops.empty());
    FlatBuffer b;
    const auto r = replay_and_verify(b, memory_source(doc64k()), t);
    CHECK(r.ok);
    if (!r.ok) std::fprintf(stderr, "  kind %s: %s\n", kind_name(k), r.message.c_str());
  }
}

TEST(verify_catches_dropped_edit) {
  const auto t = generate_trace(TraceKind::Random, 1, doc64k(), trace_plan(65536));
  FlatBuffer inner;
  FaultyBuffer b(inner, FaultKind::DropEdit, 10);
  const auto r = replay_and_verify(b, memory_source(doc64k()), t);
  CHECK(!r.ok);
  CHECK(r.first_bad_op < t.ops.size());
  CHECK(!r.message.empty());
}

TEST(faulty_buffer_fired_flag) {
  const auto t = generate_trace(TraceKind::Random, 1, doc64k(), trace_plan(65536));
  FlatBuffer a, b, c;
  FaultyBuffer early(a, FaultKind::DropEdit, 10);
  replay_and_verify(early, memory_source(doc64k()), t);
  CHECK(early.fired());
  FaultyBuffer never(b, FaultKind::DropEdit, 1000000);
  CHECK(replay_and_verify(never, memory_source(doc64k()), t).ok);
  CHECK(!never.fired());
  FaultyBuffer none(c, FaultKind::None, 1);
  replay_and_verify(none, memory_source(doc64k()), t);
  CHECK(!none.fired());
}

TEST(verify_catches_dropped_equal_length_replace) {
  // Hand-built trace: an equal-length replace that a faulty buffer silently drops.
  const std::string doc = "abc\ndef";
  Trace t{TraceKind::Random, 0, 0, {}};
  Op rep{};
  rep.type = OpType::Replace;
  rep.a = 0; rep.b = 1; rep.text = "b";
  rep.expect_status = static_cast<uint8_t>(EditStatus::Ok);
  t.ops.push_back(rep);
  FlatBuffer ref;
  ref.load(memory_source(doc));
  ref.replace(0, 1, "b");
  Op cp{};
  cp.type = OpType::Checkpoint;
  cp.expect = ref.size(); cp.expect2 = ref.line_count();
  cp.expect3 = fnv1a64("bbc\ndef");
  t.ops.push_back(cp);
  FlatBuffer clean;
  CHECK(replay_and_verify(clean, memory_source(doc), t).ok);
  FlatBuffer inner;
  FaultyBuffer b(inner, FaultKind::DropEdit, 1);
  const auto r = replay_and_verify(b, memory_source(doc), t);
  CHECK(!r.ok);
  CHECK_EQ(r.first_bad_op, 1u);
}

TEST(verify_catches_line_start_off_by_one) {
  const auto t = generate_trace(TraceKind::Seek, 1, doc64k(), trace_plan(65536));
  FlatBuffer inner;
  FaultyBuffer b(inner, FaultKind::LineStartOffByOne, 1);
  CHECK(!replay_and_verify(b, memory_source(doc64k()), t).ok);
}

TEST(verify_clean_faulty_wrapper_passes) {
  const auto t = generate_trace(TraceKind::Random, 1, doc64k(), trace_plan(65536));
  FlatBuffer inner;
  FaultyBuffer b(inner, FaultKind::None, 1);
  CHECK(replay_and_verify(b, memory_source(doc64k()), t).ok);
}

// ---- Review F1: each mutant breaks exactly one spec bullet of the TextBuffer contract.
// The benchmark traces (random, seek) must catch every one; otherwise a candidate with
// that bug would get correct=1.
namespace {
enum class Mut { LineOfEofNone, LineOfEofAfterNewline, LineOfPastEndLast, LineStartPastEndSize,
                 ReadClampsEnd, ReadSwapsReversed, SkipUtf8Check, Utf8BeforeBoundary, UndoEmptyOk };

class MutantBuffer final : public TextBuffer {
 public:
  explicit MutantBuffer(Mut m) : m_(m) {}
  bool load(std::shared_ptr<const ByteSource> src) override { return f_.load(std::move(src)); }
  uint64_t resident_bytes() const override { return f_.resident_bytes(); }
  EditStatus replace(uint64_t s, uint64_t e, std::string_view b) override {
    if (m_ == Mut::Utf8BeforeBoundary && s <= e && e <= f_.size() && !is_valid_utf8(b))
      return EditStatus::InvalidUtf8;
    if (m_ == Mut::SkipUtf8Check && !is_valid_utf8(b)) {
      if (s > e || e > f_.size()) return EditStatus::OutOfRange;
      if (!is_char_boundary(f_.bytes(), s) || !is_char_boundary(f_.bytes(), e)) return EditStatus::NotCharBoundary;
      return f_.replace(s, e, "?") == EditStatus::Ok ? EditStatus::Ok : EditStatus::Ok;
    }
    return f_.replace(s, e, b);
  }
  EditStatus undo() override {
    const EditStatus st = f_.undo();
    return m_ == Mut::UndoEmptyOk ? EditStatus::Ok : st;
  }
  EditStatus redo() override { return f_.redo(); }
  uint64_t size() const override { return f_.size(); }
  uint64_t line_count() const override { return f_.line_count(); }
  std::optional<uint64_t> line_start(uint64_t l) const override {
    if (m_ == Mut::LineStartPastEndSize && l == f_.line_count()) return f_.size();
    return f_.line_start(l);
  }
  std::optional<uint64_t> line_of(uint64_t o) const override {
    const uint64_t n = f_.size();
    if (m_ == Mut::LineOfEofNone && o == n) return std::nullopt;
    if (m_ == Mut::LineOfEofAfterNewline && o == n && n > 0 && f_.bytes().back() == '\n')
      return f_.line_count() - 2;
    if (m_ == Mut::LineOfPastEndLast && o > n) return f_.line_count() - 1;
    return f_.line_of(o);
  }
  std::string read(uint64_t s, uint64_t e) const override {
    if (m_ == Mut::ReadClampsEnd && s <= e && e > f_.size()) return f_.read(std::min(s, f_.size()), f_.size());
    if (m_ == Mut::ReadSwapsReversed && s > e) return f_.read(e, s);
    return f_.read(s, e);
  }

 private:
  Mut m_;
  FlatBuffer f_;
};

bool caught(Mut m, TraceKind k) {
  const auto t = generate_trace(k, 1, doc64k(), trace_plan(65536));
  MutantBuffer b(m);
  return !replay_and_verify(b, memory_source(doc64k()), t).ok;
}
}  // namespace

TEST(verify_random_catches_contract_mutants) {
  for (Mut m : {Mut::LineOfEofNone, Mut::LineOfEofAfterNewline, Mut::LineOfPastEndLast,
                Mut::LineStartPastEndSize, Mut::ReadClampsEnd, Mut::ReadSwapsReversed,
                Mut::SkipUtf8Check, Mut::Utf8BeforeBoundary, Mut::UndoEmptyOk}) {
    const bool c = caught(m, TraceKind::Random);
    if (!c) std::fprintf(stderr, "  random trace missed mutant %d\n", static_cast<int>(m));
    CHECK(c);
  }
}

TEST(verify_seek_catches_query_mutants) {
  for (Mut m : {Mut::LineOfEofNone, Mut::LineOfPastEndLast, Mut::LineStartPastEndSize,
                Mut::ReadClampsEnd, Mut::ReadSwapsReversed}) {
    const bool c = caught(m, TraceKind::Seek);
    if (!c) std::fprintf(stderr, "  seek trace missed mutant %d\n", static_cast<int>(m));
    CHECK(c);
  }
}

TEST(verify_typing_catches_undo_on_empty) { CHECK(caught(Mut::UndoEmptyOk, TraceKind::Typing)); }
