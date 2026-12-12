#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace markdow::bench {

enum class TraceKind : uint8_t { Typing, Random, Seek, Mixed };
enum class OpType : uint8_t { Replace, Undo, LineStart, LineOf, Read, Checkpoint, UndoAll };

// Expected results, recorded from the reference implementation at generation time:
//   Replace/Undo      -> expect_status (EditStatus)
//   LineStart/LineOf  -> expect = value or kNone
//   Read              -> expect = fnv1a64(bytes read)
//   Checkpoint        -> expect = size, expect2 = line_count, expect3 = hash_buffer
//   UndoAll           -> expect = hash after undoing every recorded edit
struct Op {
  OpType type;
  uint64_t a = 0, b = 0;
  std::string text;
  uint8_t expect_status = 0;
  uint64_t expect = 0, expect2 = 0, expect3 = 0;
};

struct Trace {
  TraceKind kind;
  uint64_t seed;
  uint64_t doc_hash;
  std::vector<Op> ops;
};

struct TracePlan {
  uint64_t ops;
  uint64_t checkpoint_every;  // 0 = only the final checkpoint
};

TracePlan trace_plan(uint64_t doc_size);
Trace generate_trace(TraceKind kind, uint64_t seed, const std::string& doc, TracePlan plan);
std::string serialize_trace(const Trace& t);  // MDTR v1 bytes, as written by write_trace
bool write_trace(const std::string& path, const Trace& t);
std::optional<Trace> read_trace(const std::string& path);
const char* kind_name(TraceKind k);

// Semantic check that needs no document content (spec F7): simulates document size and undo depth
// and checks every expectation against them. Empty when valid, otherwise "op N: <reason>".
std::optional<std::string> validate_trace(const Trace& t, uint64_t doc_size);

}  // namespace markdow::bench
