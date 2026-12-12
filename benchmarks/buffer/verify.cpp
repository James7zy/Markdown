#include "buffer/verify.hpp"

#include <chrono>

#include "buffer/hash.hpp"

namespace markdow::bench {
namespace {

using Clock = std::chrono::steady_clock;

uint64_t elapsed_ns(Clock::time_point a, Clock::time_point b) {
  return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(b - a).count());
}

const char* op_name(OpType t) {
  switch (t) {
    case OpType::Replace: return "replace";
    case OpType::Undo: return "undo";
    case OpType::LineStart: return "line_start";
    case OpType::LineOf: return "line_of";
    case OpType::Read: return "read";
    case OpType::Checkpoint: return "checkpoint";
    case OpType::UndoAll: return "undo_all";
  }
  return "?";
}

VerifyResult mismatch(uint64_t i, const Op& op, const char* what, uint64_t expected, uint64_t actual) {
  return {false, i,
          "op " + std::to_string(i) + " (" + op_name(op.type) + " a=" + std::to_string(op.a) +
              " b=" + std::to_string(op.b) + "): " + what + " expected " + std::to_string(expected) +
              ", got " + std::to_string(actual)};
}

}  // namespace

VerifyResult replay(TextBuffer& buf, const Trace& t, std::vector<uint64_t>* op_ns) {
  uint64_t max_undos = 0;
  for (const Op& op : t.ops) max_undos += op.type == OpType::Replace;
  for (uint64_t i = 0; i < t.ops.size(); ++i) {
    const Op& op = t.ops[i];
    uint64_t actual = 0;
    const auto t0 = Clock::now();
    switch (op.type) {
      case OpType::Replace: actual = static_cast<uint64_t>(buf.replace(op.a, op.b, op.text)); break;
      case OpType::Undo: actual = static_cast<uint64_t>(buf.undo()); break;
      case OpType::LineStart: actual = buf.line_start(op.a).value_or(kNone); break;
      case OpType::LineOf: actual = buf.line_of(op.a).value_or(kNone); break;
      case OpType::Read: {
        const std::string bytes = buf.read(op.a, op.b);
        const auto t1 = Clock::now();
        if (op_ns) op_ns->push_back(elapsed_ns(t0, t1));
        const uint64_t h = fnv1a64(bytes);
        if (h != op.expect) return mismatch(i, op, "read hash", op.expect, h);
        continue;
      }
      case OpType::Checkpoint: {
        if (buf.size() != op.expect) return mismatch(i, op, "size", op.expect, buf.size());
        if (buf.line_count() != op.expect2) return mismatch(i, op, "line_count", op.expect2, buf.line_count());
        const uint64_t h = hash_buffer(buf);
        if (h != op.expect3) return mismatch(i, op, "content hash", op.expect3, h);
        continue;
      }
      case OpType::UndoAll: {
        // Bounded: there can be no more undo records than edits in the trace. A buffer that keeps
        // answering Ok would otherwise hang the gate.
        uint64_t undos = 0;
        while (buf.undo() == EditStatus::Ok) {
          if (++undos > max_undos)
            return mismatch(i, op, "undo still returns Ok after more undos than edits;", max_undos, undos);
        }
        const uint64_t h = hash_buffer(buf);
        if (h != op.expect) return mismatch(i, op, "hash after undoing all edits", op.expect, h);
        continue;
      }
    }
    const auto t1 = Clock::now();
    if (op_ns) op_ns->push_back(elapsed_ns(t0, t1));
    const bool status_op = op.type == OpType::Replace || op.type == OpType::Undo;
    const uint64_t expected = status_op ? op.expect_status : op.expect;
    if (actual != expected) return mismatch(i, op, status_op ? "status" : "value", expected, actual);
  }
  return {true, 0, "all " + std::to_string(t.ops.size()) + " ops match"};
}

VerifyResult replay_and_verify(TextBuffer& buf, std::shared_ptr<const ByteSource> doc, const Trace& t) {
  if (!buf.load(std::move(doc))) return {false, 0, "load failed"};
  return replay(buf, t);
}

bool FaultyBuffer::load(std::shared_ptr<const ByteSource> src) { return inner_.load(std::move(src)); }
uint64_t FaultyBuffer::resident_bytes() const { return inner_.resident_bytes(); }
bool FaultyBuffer::fired() const {
  switch (kind_) {
    case FaultKind::DropEdit: return replace_ok_calls_ >= nth_;
    case FaultKind::LineStartOffByOne: return line_start_calls_ >= nth_;
    case FaultKind::None: break;
  }
  return false;
}

EditStatus FaultyBuffer::replace(uint64_t s, uint64_t e, std::string_view b) {
  const EditStatus st = inner_.replace(s, e, b);
  const bool recorded = st == EditStatus::Ok && !(s == e && b.empty());
  if (kind_ == FaultKind::DropEdit && recorded && ++replace_ok_calls_ == nth_) {
    inner_.undo();  // silently lose the edit, still report success
  }
  return st;
}

EditStatus FaultyBuffer::undo() { return inner_.undo(); }
EditStatus FaultyBuffer::redo() { return inner_.redo(); }
uint64_t FaultyBuffer::size() const { return inner_.size(); }
uint64_t FaultyBuffer::line_count() const { return inner_.line_count(); }

std::optional<uint64_t> FaultyBuffer::line_start(uint64_t l) const {
  auto r = inner_.line_start(l);
  if (kind_ == FaultKind::LineStartOffByOne && r && ++line_start_calls_ == nth_) return *r + 1;
  return r;
}

std::optional<uint64_t> FaultyBuffer::line_of(uint64_t o) const { return inner_.line_of(o); }
std::string FaultyBuffer::read(uint64_t s, uint64_t e) const { return inner_.read(s, e); }

}  // namespace markdow::bench
