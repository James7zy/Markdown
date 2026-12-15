#include <cstdio>
#include <fstream>

#include "buffer/docgen.hpp"
#include "buffer/hash.hpp"
#include "buffer/text_buffer.hpp"
#include "buffer/trace.hpp"
#include "test.hpp"
#include "test_temp.hpp"

using namespace markdow;
using namespace markdow::bench;

static const std::string& doc64k() {
  static const std::string d = generate_document(65536, 1);
  return d;
}

static std::string slurp(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), {}};
}

TEST(trace_plan_values) {
  CHECK_EQ(trace_plan(65536).ops, 2000u);
  CHECK_EQ(trace_plan(65536).checkpoint_every, 16u);
  CHECK_EQ(trace_plan(1u << 20).ops, 20000u);
  CHECK_EQ(trace_plan(1u << 20).checkpoint_every, 64u);
  CHECK_EQ(trace_plan(100ull << 20).ops, 5000u);
  CHECK_EQ(trace_plan(100ull << 20).checkpoint_every, 0u);
  CHECK_EQ(trace_plan(1ull << 30).ops, 2000u);
}

TEST(trace_deterministic) {
  const auto a = generate_trace(TraceKind::Random, 3, doc64k(), trace_plan(65536));
  const auto b = generate_trace(TraceKind::Random, 3, doc64k(), trace_plan(65536));
  CHECK(write_trace("trace_det_a.trace", a));
  CHECK(write_trace("trace_det_b.trace", b));
  CHECK(!slurp("trace_det_a.trace").empty());
  CHECK(slurp("trace_det_a.trace") == slurp("trace_det_b.trace"));
  std::remove("trace_det_a.trace");
  std::remove("trace_det_b.trace");
}

TEST(trace_random_has_rejections) {
  const auto t = generate_trace(TraceKind::Random, 1, doc64k(), trace_plan(65536));
  bool boundary = false, range = false;
  for (const auto& op : t.ops) {
    if (op.type != OpType::Replace) continue;
    boundary |= op.expect_status == static_cast<uint8_t>(EditStatus::NotCharBoundary);
    range |= op.expect_status == static_cast<uint8_t>(EditStatus::OutOfRange);
  }
  CHECK(boundary);
  CHECK(range);
}

TEST(trace_ends_with_checkpoint_and_undo_all) {
  for (auto k : {TraceKind::Typing, TraceKind::Random, TraceKind::Seek, TraceKind::Mixed}) {
    const auto t = generate_trace(k, 1, doc64k(), trace_plan(65536));
    CHECK(t.ops.size() >= 2000u);
    CHECK(t.ops.size() >= 2 && t.ops.back().type == OpType::UndoAll);
    CHECK(t.ops.size() >= 2 && t.ops[t.ops.size() - 2].type == OpType::Checkpoint);
    CHECK(!t.ops.empty() && t.ops.back().expect == fnv1a64(doc64k()));
    CHECK_EQ(t.doc_hash, fnv1a64(doc64k()));
  }
}

TEST(trace_roundtrip) {
  const auto t = generate_trace(TraceKind::Mixed, 2, doc64k(), trace_plan(65536));
  CHECK(write_trace("trace_rt.trace", t));
  const auto r = read_trace("trace_rt.trace");
  CHECK(r.has_value());
  if (r) {
    CHECK(r->kind == t.kind);
    CHECK_EQ(r->seed, t.seed);
    CHECK_EQ(r->doc_hash, t.doc_hash);
    CHECK_EQ(r->ops.size(), t.ops.size());
    bool same = r->ops.size() == t.ops.size();
    for (size_t i = 0; same && i < t.ops.size(); ++i) {
      const auto &x = r->ops[i], &y = t.ops[i];
      same = x.type == y.type && x.a == y.a && x.b == y.b && x.text == y.text &&
             x.expect_status == y.expect_status && x.expect == y.expect &&
             x.expect2 == y.expect2 && x.expect3 == y.expect3;
    }
    CHECK(same);
  }
  std::remove("trace_rt.trace");
}

TEST(trace_rejects_truncated_file) {
  const auto t = generate_trace(TraceKind::Seek, 1, doc64k(), trace_plan(65536));
  CHECK(write_trace("trace_trunc.trace", t));
  const auto full = slurp("trace_trunc.trace");
  std::ofstream("trace_trunc.trace", std::ios::binary | std::ios::trunc)
      .write(full.data(), static_cast<std::streamsize>(full.size() / 2));
  CHECK(!read_trace("trace_trunc.trace").has_value());
  std::ofstream("trace_trunc.trace", std::ios::binary | std::ios::trunc) << "NOPE";
  CHECK(!read_trace("trace_trunc.trace").has_value());
  CHECK(!read_trace("does-not-exist.trace").has_value());
  std::remove("trace_trunc.trace");
}

// Review F3: datasets must be byte-identical on every compiler and platform (ADR-0002 rule 2).
// Golden FNV-1a 64 hashes of the serialized 64k seed-1 fixture. If the generator changes on
// purpose, update these values in the same commit and say why.
TEST(trace_golden_hashes_64k_seed1) {
  CHECK_EQ(fnv1a64(doc64k()), 0x46fbbed57a934ca3ull);
  const struct { TraceKind kind; uint64_t hash; } golden[] = {
      {TraceKind::Typing, 0x209062401e9b5024ull},
      {TraceKind::Random, 0x5f1049fd78a478a7ull},
      {TraceKind::Seek, 0x35075e79b72153dfull},
      {TraceKind::Mixed, 0xe58dd73e58c79c16ull},
  };
  for (const auto& g : golden) {
    CHECK(write_trace("trace_golden.trace", generate_trace(g.kind, 1, doc64k(), trace_plan(65536))));
    const uint64_t h = fnv1a64(slurp("trace_golden.trace"));
    if (h != g.hash) std::fprintf(stderr, "  %s: 0x%016llx\n", kind_name(g.kind), static_cast<unsigned long long>(h));
    CHECK_EQ(h, g.hash);
  }
  std::remove("trace_golden.trace");
}

// ---- Spec F7 (MKD-67): semantic validation without document content.
namespace {
constexpr uint64_t kDocSize = 7;  // e.g. "abc\ndef"

Op replace_op(uint64_t a, uint64_t b, std::string text, EditStatus st) {
  Op o{};
  o.type = OpType::Replace;
  o.a = a;
  o.b = b;
  o.text = std::move(text);
  o.expect_status = static_cast<uint8_t>(st);
  return o;
}
Op undo_op(EditStatus st) {
  Op o{};
  o.type = OpType::Undo;
  o.expect_status = static_cast<uint8_t>(st);
  return o;
}
Op checkpoint_op(uint64_t size) {
  Op o{};
  o.type = OpType::Checkpoint;
  o.expect = size;
  return o;
}
Op undo_all_op() {
  Op o{};
  o.type = OpType::UndoAll;
  return o;
}
// Appends a valid ending so each test isolates one violation.
Trace with_tail(std::vector<Op> ops, uint64_t final_size) {
  ops.push_back(checkpoint_op(final_size));
  ops.push_back(undo_all_op());
  return {TraceKind::Random, 0, 0, std::move(ops)};
}
bool rejected(const Trace& t) {
  const auto r = validate_trace(t, kDocSize);
  if (r) std::fprintf(stderr, "    (rejected: %s)\n", r->c_str());
  return r.has_value();
}
}  // namespace

TEST(validate_accepts_generated_traces) {
  for (auto k : {TraceKind::Typing, TraceKind::Random, TraceKind::Seek, TraceKind::Mixed}) {
    const auto r = validate_trace(generate_trace(k, 1, doc64k(), trace_plan(65536)), doc64k().size());
    if (r) std::fprintf(stderr, "  %s: %s\n", kind_name(k), r->c_str());
    CHECK(!r.has_value());
  }
}

TEST(validate_accepts_minimal_valid_trace) {
  CHECK(!rejected(with_tail({replace_op(0, 1, "xy", EditStatus::Ok), undo_op(EditStatus::Ok),
                             undo_op(EditStatus::NothingToUndo)},
                            kDocSize)));
}

TEST(validate_rejects_ok_replace_out_of_bounds) {
  CHECK(rejected(with_tail({replace_op(0, 8, "", EditStatus::Ok)}, kDocSize)));
}

TEST(validate_rejects_out_of_range_that_fits) {
  CHECK(rejected(with_tail({replace_op(0, 1, "", EditStatus::OutOfRange)}, kDocSize)));
}

TEST(validate_rejects_bad_status_value) {
  Op o = replace_op(0, 1, "", EditStatus::Ok);
  o.expect_status = 9;
  CHECK(rejected(with_tail({o}, kDocSize)));
}

TEST(validate_rejects_undo_beyond_history) {
  CHECK(rejected(with_tail({undo_op(EditStatus::Ok)}, kDocSize)));
}

TEST(validate_rejects_nothing_to_undo_with_history) {
  CHECK(rejected(with_tail({replace_op(0, 1, "x", EditStatus::Ok), undo_op(EditStatus::NothingToUndo)}, kDocSize)));
}

TEST(validate_rejects_checkpoint_size_mismatch) {
  CHECK(rejected(with_tail({checkpoint_op(6)}, kDocSize)));
}

TEST(validate_rejects_missing_final_undo_all) {
  CHECK(rejected(Trace{TraceKind::Random, 0, 0, {checkpoint_op(kDocSize)}}));
}

TEST(trace_working_directory_is_private) {
  CHECK(std::filesystem::equivalent(std::filesystem::current_path(), mt::fixtures.root()));
}
