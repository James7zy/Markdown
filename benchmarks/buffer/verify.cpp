#include "buffer/verify.hpp"

namespace markdow::bench {

// RED stubs: a verifier that always passes is exactly the false positive spec A4 must rule out.
VerifyResult replay_and_verify(TextBuffer&, const std::string&, const Trace&) { return {true, 0, ""}; }
void FaultyBuffer::load(std::string bytes) { inner_.load(std::move(bytes)); }
EditStatus FaultyBuffer::replace(uint64_t s, uint64_t e, std::string_view b) { return inner_.replace(s, e, b); }
EditStatus FaultyBuffer::undo() { return inner_.undo(); }
uint64_t FaultyBuffer::size() const { return inner_.size(); }
uint64_t FaultyBuffer::line_count() const { return inner_.line_count(); }
std::optional<uint64_t> FaultyBuffer::line_start(uint64_t l) const { return inner_.line_start(l); }
std::optional<uint64_t> FaultyBuffer::line_of(uint64_t o) const { return inner_.line_of(o); }
std::string FaultyBuffer::read(uint64_t s, uint64_t e) const { return inner_.read(s, e); }

}  // namespace markdow::bench
