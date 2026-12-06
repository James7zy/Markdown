#include "buffer/trace.hpp"

namespace markdow::bench {

// RED stubs.
TracePlan trace_plan(uint64_t) { return {0, 0}; }
Trace generate_trace(TraceKind kind, uint64_t seed, const std::string&, TracePlan) {
  return {kind, seed, 0, {}};
}
bool write_trace(const std::string&, const Trace&) { return false; }
std::optional<Trace> read_trace(const std::string&) { return Trace{}; }
const char* kind_name(TraceKind) { return ""; }

}  // namespace markdow::bench
