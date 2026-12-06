#include "buffer/docgen.hpp"
#include "buffer/flat_buffer.hpp"
#include "buffer/hash.hpp"
#include "buffer/registry.hpp"
#include "buffer/trace.hpp"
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
    const auto r = replay_and_verify(b, doc64k(), t);
    CHECK(r.ok);
    if (!r.ok) std::fprintf(stderr, "  kind %s: %s\n", kind_name(k), r.message.c_str());
  }
}

TEST(verify_catches_dropped_edit) {
  const auto t = generate_trace(TraceKind::Random, 1, doc64k(), trace_plan(65536));
  FlatBuffer inner;
  FaultyBuffer b(inner, FaultKind::DropEdit, 10);
  const auto r = replay_and_verify(b, doc64k(), t);
  CHECK(!r.ok);
  CHECK(r.first_bad_op < t.ops.size());
  CHECK(!r.message.empty());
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
  ref.load(doc);
  ref.replace(0, 1, "b");
  Op cp{};
  cp.type = OpType::Checkpoint;
  cp.expect = ref.size(); cp.expect2 = ref.line_count();
  cp.expect3 = fnv1a64("bbc\ndef");
  t.ops.push_back(cp);
  FlatBuffer clean;
  CHECK(replay_and_verify(clean, doc, t).ok);
  FlatBuffer inner;
  FaultyBuffer b(inner, FaultKind::DropEdit, 1);
  const auto r = replay_and_verify(b, doc, t);
  CHECK(!r.ok);
  CHECK_EQ(r.first_bad_op, 1u);
}

TEST(verify_catches_line_start_off_by_one) {
  const auto t = generate_trace(TraceKind::Seek, 1, doc64k(), trace_plan(65536));
  FlatBuffer inner;
  FaultyBuffer b(inner, FaultKind::LineStartOffByOne, 1);
  CHECK(!replay_and_verify(b, doc64k(), t).ok);
}

TEST(verify_clean_faulty_wrapper_passes) {
  const auto t = generate_trace(TraceKind::Random, 1, doc64k(), trace_plan(65536));
  FlatBuffer inner;
  FaultyBuffer b(inner, FaultKind::None, 1);
  CHECK(replay_and_verify(b, doc64k(), t).ok);
}
