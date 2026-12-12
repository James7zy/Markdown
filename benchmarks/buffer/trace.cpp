#include "buffer/trace.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <string_view>

#include "buffer/flat_buffer.hpp"
#include "buffer/hash.hpp"
#include "buffer/rng.hpp"
#include "buffer/utf8.hpp"

namespace markdow::bench {
namespace {

constexpr std::array<std::string_view, 14> kPieces = {
    "a", "e", "t", " ", ",", "#", "`", "中", "文", "输", "😀", "🚀", "md", "的"};

// Drives the reference buffer and records every op with its expected result.
class Recorder {
 public:
  Recorder(const std::string& doc, uint64_t seed) : rng_(seed ^ 0x7472616365ull) { ref_.load(memory_source(doc)); }

  SplitMix64& rng() { return rng_; }
  const FlatBuffer& ref() const { return ref_; }
  std::vector<Op>& ops() { return ops_; }

  uint64_t boundary_at(uint64_t off) const {
    off = std::min<uint64_t>(off, ref_.size());
    while (off > 0 && !is_char_boundary(ref_.bytes(), off)) --off;
    return off;
  }
  uint64_t random_offset() { return boundary_at(rng_.below(ref_.size() + 1)); }

  std::string random_text(uint64_t max_pieces) {
    std::string s;
    for (uint64_t i = 0, n = 1 + rng_.below(max_pieces); i < n; ++i) {
      const uint64_t p = rng_.below(20);
      if (p == 0) s += '\n';
      else if (p == 1) s += "\r\n";
      else s += kPieces[rng_.below(kPieces.size())];
    }
    return s;
  }

  void replace(uint64_t a, uint64_t b, std::string text) {
    Op op{};
    op.type = OpType::Replace;
    op.a = a;
    op.b = b;
    op.expect_status = static_cast<uint8_t>(ref_.replace(a, b, text));
    op.text = std::move(text);
    ops_.push_back(std::move(op));
  }
  void undo() {
    Op op{};
    op.type = OpType::Undo;
    op.expect_status = static_cast<uint8_t>(ref_.undo());
    ops_.push_back(std::move(op));
  }
  void line_start(uint64_t line) {
    Op op{};
    op.type = OpType::LineStart;
    op.a = line;
    op.expect = ref_.line_start(line).value_or(kNone);
    ops_.push_back(std::move(op));
  }
  void line_of(uint64_t off) {
    Op op{};
    op.type = OpType::LineOf;
    op.a = off;
    op.expect = ref_.line_of(off).value_or(kNone);
    ops_.push_back(std::move(op));
  }
  void read(uint64_t a, uint64_t b) {
    Op op{};
    op.type = OpType::Read;
    op.a = a;
    op.b = b;
    op.expect = fnv1a64(ref_.read(a, b));
    ops_.push_back(std::move(op));
  }
  void checkpoint() {
    Op op{};
    op.type = OpType::Checkpoint;
    op.expect = ref_.size();
    op.expect2 = ref_.line_count();
    op.expect3 = fnv1a64(ref_.bytes());
    ops_.push_back(std::move(op));
  }
  void undo_all() {
    while (ref_.undo() == EditStatus::Ok) {
    }
    Op op{};
    op.type = OpType::UndoAll;
    op.expect = fnv1a64(ref_.bytes());
    ops_.push_back(std::move(op));
  }

 private:
  SplitMix64 rng_;
  FlatBuffer ref_;
  std::vector<Op> ops_;
};

struct Typist {
  uint64_t cursor = 0;
  uint64_t steps = 0;
};

// Edge probes for the spec's boundary semantics (review F1): EOF and past-the-end queries,
// reversed and over-long reads, invalid UTF-8, validation order, and a trailing-newline EOF.
void probe_step(Recorder& r, bool edits) {
  auto& g = r.rng();
  const auto& bytes = r.ref().bytes();
  const uint64_t size = bytes.size();
  const uint64_t lines = r.ref().line_count();
  switch (g.below(edits ? 9 : 6)) {
    case 0: r.line_of(size); break;
    case 1: r.line_of(size + 1 + g.below(3)); break;
    case 2: r.line_start(lines); break;
    case 3: r.line_start(lines - 1); break;
    case 4: {
      const uint64_t a = g.below(size + 1);
      r.read(a, size + 1 + g.below(8));
      break;
    }
    case 5: {
      if (size == 0) { r.read(1, 0); break; }
      const uint64_t a = g.below(size);
      const uint64_t b = a + 1 + g.below(std::min<uint64_t>(64, size - a));
      r.read(b, a);
      break;
    }
    case 6: {  // invalid UTF-8 at a valid boundary
      const uint64_t at = r.random_offset();
      r.replace(at, at, g.below(2) ? std::string("\xC3") : std::string("\xC0\x80", 2));
      break;
    }
    case 7: {  // invalid UTF-8 *and* a bad position: range and boundary errors win over UTF-8
      const uint64_t from = g.below(size + 1);
      uint64_t pos = from;
      while (pos < size && pos < from + 4096 && static_cast<unsigned char>(bytes[pos]) < 0xC0) ++pos;
      if (pos < size && static_cast<unsigned char>(bytes[pos]) >= 0xC0) r.replace(pos + 1, pos + 1, "\xC3");
      else r.replace(size + 1, size + 1, "\xC3");
      break;
    }
    default: {  // document ending in '\n': the empty last line owns offset size
      r.replace(size, size, "\n");
      r.line_of(r.ref().size());
      r.line_start(r.ref().line_count() - 1);
      r.undo();
      break;
    }
  }
}

void typing_step(Recorder& r, Typist& t) {
  auto& g = r.rng();
  t.cursor = r.boundary_at(t.cursor);
  const uint64_t p = g.below(100);
  if (p < 85) {
    const std::string piece(kPieces[g.below(kPieces.size())]);
    r.replace(t.cursor, t.cursor, piece);
    t.cursor += piece.size();
  } else if (p < 95) {
    if (t.cursor > 0) {
      const uint64_t prev = r.boundary_at(t.cursor - 1);
      r.replace(prev, t.cursor, "");
      t.cursor = prev;
    }
  } else {
    const std::string nl = g.below(10) < 3 ? "\r\n" : "\n";
    r.replace(t.cursor, t.cursor, nl);
    t.cursor += nl.size();
  }
  if (++t.steps % 50 == 0) r.undo();
}

void random_step(Recorder& r) {
  auto& g = r.rng();
  if (g.below(100) < 2) return probe_step(r, true);
  const auto& bytes = r.ref().bytes();
  const uint64_t size = bytes.size();
  const uint64_t p = g.below(100);
  auto edit_pos = [&]() -> uint64_t {
    const uint64_t s = g.below(20);
    if (s == 0) return 0;
    if (s == 1) return size;
    if (s == 2) {  // split a CRLF pair
      const uint64_t from = g.below(size + 1);
      const auto pos = bytes.find("\r\n", from);
      if (pos != std::string::npos) return pos + 1;
    }
    return r.random_offset();
  };
  if (p < 30) {
    const uint64_t at = edit_pos();
    r.replace(at, at, r.random_text(8));
  } else if (p < 50) {
    const uint64_t a = edit_pos();
    r.replace(a, r.boundary_at(a + 1 + g.below(256)), "");
  } else if (p < 65) {
    const uint64_t a = edit_pos();
    // Separate statements: argument evaluation order is unspecified, and both draw from the RNG.
    const uint64_t b = r.boundary_at(a + 1 + g.below(64));
    std::string text = r.random_text(6);
    r.replace(a, b, std::move(text));
  } else if (p < 70) {  // deliberately invalid edits
    if (g.below(2) == 0) {
      const uint64_t from = g.below(size + 1);
      uint64_t pos = from;
      while (pos < size && pos < from + 4096 && static_cast<unsigned char>(bytes[pos]) < 0xC0) ++pos;
      if (pos < size && static_cast<unsigned char>(bytes[pos]) >= 0xC0) {
        r.replace(pos + 1, pos + 1, "x");  // inside a multi-byte character
        return;
      }
    }
    if (g.below(2) == 0) r.replace(size, size + 1 + g.below(10), "");  // past the end
    else if (size > 0) r.replace(size, size - 1, "");                  // start > end
    else r.replace(1, 1, "");
  } else if (p < 75) {
    r.undo();
  } else if (p < 85) {
    r.line_start(g.below(r.ref().line_count() + 2));
  } else if (p < 95) {
    r.line_of(g.below(size + 2));
  } else {
    const uint64_t a = g.below(size + 1);
    r.read(a, std::min<uint64_t>(size, a + g.below(4096)));
  }
}

void seek_step(Recorder& r) {
  auto& g = r.rng();
  if (g.below(100) < 2) return probe_step(r, false);
  const uint64_t p = g.below(100);
  const uint64_t lines = r.ref().line_count();
  if (p < 35) {
    r.line_start(g.below(lines + 1));
  } else if (p < 70) {
    r.line_of(g.below(r.ref().size() + 1));
  } else {
    const uint64_t i = g.below(lines);
    const uint64_t a = *r.ref().line_start(i);
    const uint64_t b = r.ref().line_start(i + 40).value_or(r.ref().size());
    r.read(a, b);
  }
}

// Little-endian fixed-width encoding, independent of host byte order.
void put(std::string& out, uint64_t v, int bytes) {
  for (int i = 0; i < bytes; ++i) out += static_cast<char>((v >> (8 * i)) & 0xFF);
}

struct Reader {
  const std::string& s;
  size_t pos = 0;
  bool ok = true;
  uint64_t get(int bytes) {
    if (s.size() - pos < static_cast<size_t>(bytes)) {
      ok = false;
      return 0;
    }
    uint64_t v = 0;
    for (int i = 0; i < bytes; ++i) v |= static_cast<uint64_t>(static_cast<unsigned char>(s[pos++])) << (8 * i);
    return v;
  }
};

constexpr uint32_t kVersion = 1;

}  // namespace

TracePlan trace_plan(uint64_t doc_size) {
  if (doc_size <= (64u << 10)) return {2000, 16};
  if (doc_size <= (1u << 20)) return {20000, 64};
  if (doc_size <= (100ull << 20)) return {5000, 0};
  return {2000, 0};
}

Trace generate_trace(TraceKind kind, uint64_t seed, const std::string& doc, TracePlan plan) {
  Recorder r(doc, seed * 4 + static_cast<uint64_t>(kind));
  Typist typist;
  typist.cursor = *r.ref().line_start(r.ref().line_count() / 2);
  if (kind != TraceKind::Seek) r.undo();  // undo on an empty stack must be NothingToUndo
  for (uint64_t i = 0; i < plan.ops; ++i) {
    TraceKind k = kind;
    if (k == TraceKind::Mixed) k = static_cast<TraceKind>(r.rng().below(3));
    switch (k) {
      case TraceKind::Typing: typing_step(r, typist); break;
      case TraceKind::Random: random_step(r); break;
      default: seek_step(r); break;
    }
    if (plan.checkpoint_every && (i + 1) % plan.checkpoint_every == 0) r.checkpoint();
  }
  r.checkpoint();
  r.undo_all();
  return {kind, seed, fnv1a64(doc), std::move(r.ops())};
}

std::string serialize_trace(const Trace& t) {
  std::string out = "MDTR";
  put(out, kVersion, 4);
  put(out, static_cast<uint8_t>(t.kind), 1);
  put(out, t.seed, 8);
  put(out, t.doc_hash, 8);
  put(out, t.ops.size(), 8);
  for (const Op& op : t.ops) {
    put(out, static_cast<uint8_t>(op.type), 1);
    put(out, op.a, 8);
    put(out, op.b, 8);
    put(out, op.text.size(), 4);
    out += op.text;
    put(out, op.expect_status, 1);
    put(out, op.expect, 8);
    put(out, op.expect2, 8);
    put(out, op.expect3, 8);
  }
  return out;
}

bool write_trace(const std::string& path, const Trace& t) {
  const std::string out = serialize_trace(t);
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f.write(out.data(), static_cast<std::streamsize>(out.size()));
  return static_cast<bool>(f);
}

std::optional<Trace> read_trace(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return std::nullopt;
  const std::string s{std::istreambuf_iterator<char>(f), {}};
  if (s.size() < 4 || s.compare(0, 4, "MDTR") != 0) return std::nullopt;
  Reader rd{s, 4};
  if (rd.get(4) != kVersion) return std::nullopt;
  Trace t{};
  const uint64_t kind = rd.get(1);
  if (kind > static_cast<uint64_t>(TraceKind::Mixed)) return std::nullopt;
  t.kind = static_cast<TraceKind>(kind);
  t.seed = rd.get(8);
  t.doc_hash = rd.get(8);
  const uint64_t n = rd.get(8);
  if (!rd.ok || n > s.size()) return std::nullopt;  // each op is > 1 byte
  t.ops.reserve(n);
  for (uint64_t i = 0; i < n && rd.ok; ++i) {
    Op op{};
    const uint64_t type = rd.get(1);
    if (type > static_cast<uint64_t>(OpType::UndoAll)) return std::nullopt;
    op.type = static_cast<OpType>(type);
    op.a = rd.get(8);
    op.b = rd.get(8);
    const uint64_t len = rd.get(4);
    if (!rd.ok || s.size() - rd.pos < len) return std::nullopt;
    op.text = s.substr(rd.pos, len);
    rd.pos += len;
    op.expect_status = static_cast<uint8_t>(rd.get(1));
    op.expect = rd.get(8);
    op.expect2 = rd.get(8);
    op.expect3 = rd.get(8);
    t.ops.push_back(std::move(op));
  }
  if (!rd.ok || rd.pos != s.size()) return std::nullopt;
  return t;
}

const char* kind_name(TraceKind k) {
  switch (k) {
    case TraceKind::Typing: return "typing";
    case TraceKind::Random: return "random";
    case TraceKind::Seek: return "seek";
    case TraceKind::Mixed: return "mixed";
  }
  return "?";
}

std::optional<std::string> validate_trace(const Trace& t, uint64_t doc_size) {
  struct Edit {
    uint64_t removed, inserted;
  };
  std::vector<Edit> undo;
  uint64_t size = doc_size;
  const auto bad = [](uint64_t i, const std::string& why) {
    return std::optional<std::string>("op " + std::to_string(i) + ": " + why);
  };
  for (uint64_t i = 0; i < t.ops.size(); ++i) {
    const Op& op = t.ops[i];
    const auto st = static_cast<EditStatus>(op.expect_status);
    const bool status_op = op.type == OpType::Replace || op.type == OpType::Undo;
    if (status_op && op.expect_status > static_cast<uint8_t>(EditStatus::NothingToUndo))
      return bad(i, "expected status " + std::to_string(op.expect_status) + " is not an EditStatus");
    switch (op.type) {
      case OpType::Replace: {
        const bool fits = op.a <= op.b && op.b <= size;
        if (st == EditStatus::OutOfRange) {
          if (fits) return bad(i, "expects OutOfRange for an in-range edit");
          break;
        }
        if (!fits) return bad(i, "range [" + std::to_string(op.a) + ", " + std::to_string(op.b) + ") exceeds size " + std::to_string(size));
        if (st == EditStatus::NothingToUndo) return bad(i, "replace cannot expect NothingToUndo");
        if (st != EditStatus::Ok || (op.a == op.b && op.text.empty())) break;  // rejected or no-op
        undo.push_back({op.b - op.a, op.text.size()});
        size = size - (op.b - op.a) + op.text.size();
        break;
      }
      case OpType::Undo:
        if (st == EditStatus::Ok) {
          if (undo.empty()) return bad(i, "expects Ok with an empty undo history");
          size = size - undo.back().inserted + undo.back().removed;
          undo.pop_back();
        } else if (st == EditStatus::NothingToUndo) {
          if (!undo.empty()) return bad(i, "expects NothingToUndo with " + std::to_string(undo.size()) + " edits to undo");
        } else {
          return bad(i, "undo can only expect Ok or NothingToUndo");
        }
        break;
      case OpType::Checkpoint:
        if (op.expect != size) return bad(i, "checkpoint size " + std::to_string(op.expect) + " != simulated " + std::to_string(size));
        break;
      case OpType::UndoAll:
        undo.clear();
        size = doc_size;
        break;
      default: break;
    }
  }
  const uint64_t n = t.ops.size();
  if (n < 2 || t.ops[n - 2].type != OpType::Checkpoint || t.ops[n - 1].type != OpType::UndoAll)
    return bad(n, "trace must end with a checkpoint followed by undo-all");
  return std::nullopt;
}

}  // namespace markdow::bench
