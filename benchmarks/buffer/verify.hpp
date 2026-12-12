#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "buffer/text_buffer.hpp"
#include "buffer/trace.hpp"

namespace markdow::bench {

struct VerifyResult {
  bool ok;
  uint64_t first_bad_op;  // index into Trace::ops; meaningful only when !ok
  std::string message;
};

// Replays every op on an already loaded buffer and compares each result with the trace's
// expectations, stopping at the first mismatch. When op_ns is given, the duration of each buffer
// call (not of the comparison) is appended for every op except Checkpoint and UndoAll.
VerifyResult replay(TextBuffer& buf, const Trace& t, std::vector<uint64_t>* op_ns = nullptr);

// Loads doc into buf, then replay().
VerifyResult replay_and_verify(TextBuffer& buf, std::shared_ptr<const ByteSource> doc, const Trace& t);

enum class FaultKind : uint8_t { None, DropEdit, LineStartOffByOne };

// Fault-injection decorator proving the verifier can fail (spec A4). Counts its own calls from 1:
//   DropEdit          - the nth replace that would return Ok returns Ok without forwarding
//   LineStartOffByOne - the nth successful line_start result is returned plus one
class FaultyBuffer final : public TextBuffer {
 public:
  FaultyBuffer(TextBuffer& inner, FaultKind kind, uint64_t nth) : inner_(inner), kind_(kind), nth_(nth) {}
  bool load(std::shared_ptr<const ByteSource> src) override;
  EditStatus replace(uint64_t start, uint64_t end, std::string_view bytes) override;
  EditStatus undo() override;
  EditStatus redo() override;
  uint64_t size() const override;
  uint64_t line_count() const override;
  std::optional<uint64_t> line_start(uint64_t line) const override;
  std::optional<uint64_t> line_of(uint64_t offset) const override;
  std::string read(uint64_t start, uint64_t end) const override;
  uint64_t resident_bytes() const override;
  // True once the fault has actually been injected (spec F6: a fault that never fires proves nothing).
  bool fired() const;

 private:
  TextBuffer& inner_;
  FaultKind kind_;
  uint64_t nth_;
  uint64_t replace_ok_calls_ = 0;
  mutable uint64_t line_start_calls_ = 0;
};

}  // namespace markdow::bench
