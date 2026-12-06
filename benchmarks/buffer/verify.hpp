#pragma once
#include <cstdint>
#include <string>

#include "buffer/text_buffer.hpp"
#include "buffer/trace.hpp"

namespace markdow::bench {

struct VerifyResult {
  bool ok;
  uint64_t first_bad_op;  // index into Trace::ops; meaningful only when !ok
  std::string message;
};

// Loads doc into buf, replays every op and compares each result with the trace's expectations.
// Stops at the first mismatch.
VerifyResult replay_and_verify(TextBuffer& buf, const std::string& doc, const Trace& t);

enum class FaultKind : uint8_t { None, DropEdit, LineStartOffByOne };

// Fault-injection decorator proving the verifier can fail (spec A4). Counts its own calls from 1:
//   DropEdit          - the nth replace that would return Ok returns Ok without forwarding
//   LineStartOffByOne - the nth successful line_start result is returned plus one
class FaultyBuffer final : public TextBuffer {
 public:
  FaultyBuffer(TextBuffer& inner, FaultKind kind, uint64_t nth) : inner_(inner), kind_(kind), nth_(nth) {}
  void load(std::string bytes) override;
  EditStatus replace(uint64_t start, uint64_t end, std::string_view bytes) override;
  EditStatus undo() override;
  uint64_t size() const override;
  uint64_t line_count() const override;
  std::optional<uint64_t> line_start(uint64_t line) const override;
  std::optional<uint64_t> line_of(uint64_t offset) const override;
  std::string read(uint64_t start, uint64_t end) const override;

 private:
  TextBuffer& inner_;
  FaultKind kind_;
  uint64_t nth_;
  uint64_t replace_ok_calls_ = 0;
  mutable uint64_t line_start_calls_ = 0;
};

}  // namespace markdow::bench
