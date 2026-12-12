// markdow-bench — Experiment 001 harness CLI.
//   gen   --out DIR --size SIZE --seed N
//   check --impl NAME --doc FILE --trace FILE [--fault drop-edit:N|line-off:N]
//   fingerprint   prints a hash of what this build generates (64k seed-1 doc + traces + trace plans);
//                 scripts/ensure-dataset.sh regenerates datasets whose stored fingerprint differs
//   run   --impl NAME --doc FILE --trace FILE --rep N --experiment ID --commit SHA [--cold]
//         prints one row matching the research/results.tsv header; an incomplete row is an error (exit 2)
//   header        prints the research/results.tsv header (spec MKD-68)
// Exit codes: 0 pass, 1 verification failure, 2 usage or unreadable input.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "buffer/docgen.hpp"
#include "buffer/hash.hpp"
#include "buffer/registry.hpp"
#include "buffer/result_row.hpp"
#include "buffer/trace.hpp"
#include "buffer/verify.hpp"
#include "platform/platform.hpp"

using namespace markdow;
using namespace markdow::bench;

namespace {

using Args = std::map<std::string, std::string>;

Args parse(int argc, char** argv) {
  Args a;
  for (int i = 2; i < argc; ++i) {
    std::string k = argv[i];
    if (k.rfind("--", 0) != 0) continue;
    k = k.substr(2);
    if (i + 1 < argc && std::string(argv[i + 1]).rfind("--", 0) != 0) a[k] = argv[++i];
    else a[k] = "1";
  }
  return a;
}

int usage(const char* msg) {
  std::fprintf(stderr, "markdow-bench: %s\n", msg);
  return 2;
}

// "64k", "1m", "100m", "1g" or plain bytes; 0 on error.
uint64_t parse_size(const std::string& s) {
  if (s.empty()) return 0;
  uint64_t mul = 1;
  std::string num = s;
  switch (s.back()) {
    case 'k': mul = 1ull << 10; num.pop_back(); break;
    case 'm': mul = 1ull << 20; num.pop_back(); break;
    case 'g': mul = 1ull << 30; num.pop_back(); break;
    default: break;
  }
  if (num.empty() || num.find_first_not_of("0123456789") != std::string::npos) return 0;
  return std::stoull(num) * mul;
}

int cmd_gen(const Args& a) {
  if (!a.count("out") || !a.count("size") || !a.count("seed")) return usage("gen needs --out --size --seed");
  const uint64_t size = parse_size(a.at("size"));
  if (!size) return usage("bad --size");
  const uint64_t seed = std::stoull(a.at("seed"));
  const std::string& out = a.at("out");
  const std::string tag = a.at("size") + "-s" + a.at("seed");
  if (!platform::make_dirs(out)) return usage("cannot create --out directory");
  const std::string doc = generate_document(size, seed);
  const std::string doc_path = out + "/doc-" + tag + ".md";
  if (!platform::write_file(doc_path, doc)) return usage("cannot write document");
  std::printf("%s\t%016llx\n", doc_path.c_str(), static_cast<unsigned long long>(fnv1a64(doc)));
  for (auto k : {TraceKind::Typing, TraceKind::Random, TraceKind::Seek, TraceKind::Mixed}) {
    const Trace t = generate_trace(k, seed, doc, trace_plan(size));
    const std::string path = out + "/" + tag + "-" + kind_name(k) + ".trace";
    if (!write_trace(path, t)) return usage("cannot write trace");
    std::printf("%s\t%zu ops\n", path.c_str(), t.ops.size());
  }
  return 0;
}

bool parse_fault(const std::string& s, FaultKind& kind, uint64_t& nth) {
  const auto colon = s.find(':');
  if (colon == std::string::npos) return false;
  const std::string name = s.substr(0, colon), n = s.substr(colon + 1);
  if (n.empty() || n.find_first_not_of("0123456789") != std::string::npos) return false;
  nth = std::stoull(n);
  if (name == "drop-edit") kind = FaultKind::DropEdit;
  else if (name == "line-off") kind = FaultKind::LineStartOffByOne;
  else return false;
  return nth > 0;
}

struct Inputs {
  std::unique_ptr<TextBuffer> buf;
  std::shared_ptr<const ByteSource> doc;
  Trace trace;
};

// FNV-1a of the source's bytes, read in 1 MiB chunks; nullopt on a read error.
std::optional<uint64_t> hash_source(const ByteSource& src) {
  std::string chunk(1u << 20, '\0');
  uint64_t h = kFnvOffset;
  for (uint64_t off = 0; off < src.size(); off += chunk.size()) {
    const auto n = static_cast<size_t>(std::min<uint64_t>(chunk.size(), src.size() - off));
    if (!src.read_at(off, std::span<char>(chunk.data(), n))) return std::nullopt;
    h = fnv1a64(std::string_view(chunk.data(), n), h);
  }
  return h;
}

// Loads impl, document and trace; returns an exit code (0 = ok).
int load_inputs(const Args& a, Inputs& in) {
  if (!a.count("impl") || !a.count("doc") || !a.count("trace")) return usage("needs --impl --doc --trace");
  in.buf = make_buffer(a.at("impl"));
  if (!in.buf) return usage("unknown --impl");
  auto doc = platform::open_file_source(a.at("doc"));
  if (!doc) return usage("cannot open --doc");
  auto trace = read_trace(a.at("trace"));
  if (!trace) return usage("cannot read --trace (missing, truncated or wrong format)");
  const auto doc_hash = hash_source(*doc);
  if (!doc_hash) return usage("cannot read --doc");
  if (*doc_hash != trace->doc_hash) return usage("--doc does not match the trace's document hash");
  if (auto why = validate_trace(*trace, doc->size())) return usage(("trace fails semantic validation: " + *why).c_str());
  in.doc = std::move(doc);
  in.trace = std::move(*trace);
  return 0;
}

int cmd_check(const Args& a) {
  Inputs in;
  if (int rc = load_inputs(a, in)) return rc;
  FaultKind kind = FaultKind::None;
  uint64_t nth = 1;
  if (a.count("fault") && !parse_fault(a.at("fault"), kind, nth)) return usage("bad --fault");
  FaultyBuffer buf(*in.buf, kind, nth);
  const VerifyResult r = replay_and_verify(buf, in.doc, in.trace);
  if (kind != FaultKind::None && !buf.fired()) {  // spec F6: an uninjected fault proves nothing
    std::fprintf(stderr, "markdow-bench: --fault %s never fired\n", a.at("fault").c_str());
    return 2;
  }
  std::printf("%s %s %s: %s\n", r.ok ? "PASS" : "FAIL", a.at("impl").c_str(), kind_name(in.trace.kind),
              r.message.c_str());
  return r.ok ? 0 : 1;
}

uint64_t percentile(const std::vector<uint64_t>& sorted, double p) {
  if (sorted.empty()) return 0;
  const auto rank = static_cast<size_t>(std::ceil(p * static_cast<double>(sorted.size())));
  return sorted[std::clamp<size_t>(rank, 1, sorted.size()) - 1];  // nearest-rank
}

std::string basename_no_ext(const std::string& path) {
  const auto slash = path.find_last_of("/\\");
  std::string b = slash == std::string::npos ? path : path.substr(slash + 1);
  const auto dot = b.rfind('.');
  return dot == std::string::npos ? b : b.substr(0, dot);
}

std::string tsv_safe(std::string s) {
  std::replace(s.begin(), s.end(), '\t', ' ');
  std::replace(s.begin(), s.end(), '\n', ' ');
  std::replace(s.begin(), s.end(), '\r', ' ');
  return s;
}

const char* isa_name() {
#if defined(__x86_64__) || defined(_M_X64)
  return "x86_64";
#elif defined(__aarch64__) || defined(_M_ARM64)
  return "arm64";
#else
  return "unknown";
#endif
}

int cmd_fingerprint() {
  const std::string doc = generate_document(65536, 1);
  uint64_t h = fnv1a64(doc);
  for (auto k : {TraceKind::Typing, TraceKind::Random, TraceKind::Seek, TraceKind::Mixed})
    h = fnv1a64(serialize_trace(generate_trace(k, 1, doc, trace_plan(65536))), h);
  for (uint64_t size : {64ull << 10, 1ull << 20, 100ull << 20, 1ull << 30}) {
    const TracePlan p = trace_plan(size);
    h = fnv1a64(std::to_string(size) + ":" + std::to_string(p.ops) + ":" + std::to_string(p.checkpoint_every), h);
  }
  std::printf("%016llx\n", static_cast<unsigned long long>(h));
  return 0;
}

int cmd_run(const Args& a) {
  using Clock = std::chrono::steady_clock;
  for (const char* k : {"impl", "doc", "trace", "rep", "experiment", "commit"})
    if (!a.count(k)) return usage("run needs --impl --doc --trace --rep --experiment --commit");
  auto buf = make_buffer(a.at("impl"));
  if (!buf) return usage("unknown --impl");
  auto trace = read_trace(a.at("trace"));
  if (!trace) return usage("cannot read --trace");
  const uint64_t trace_hash = fnv1a64(serialize_trace(*trace));
  const bool cold = a.count("cold") > 0;
  if (cold && !platform::drop_file_cache(a.at("doc"))) return usage("cannot drop the file cache");

  // Timed: open the file, load it, read the first 64-line source window.
  const auto t0 = Clock::now();
  auto doc = platform::open_file_source(a.at("doc"));
  if (!doc) return usage("cannot open --doc");
  if (!buf->load(doc)) return usage("cannot read --doc");
  const std::string window = buf->read(0, buf->line_start(64).value_or(buf->size()));
  const auto t1 = Clock::now();
  const double open_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
  if (auto why = validate_trace(*trace, doc->size())) return usage(("trace fails semantic validation: " + *why).c_str());

  bool correct = hash_buffer(*buf) == trace->doc_hash;  // untimed
  std::string note = correct ? "" : "document does not match trace";
  std::vector<uint64_t> ns;
  ns.reserve(trace->ops.size());
  if (correct) {
    const VerifyResult r = replay(*buf, *trace, &ns);
    correct = r.ok;
    if (!r.ok) note = r.message;
  }
  std::sort(ns.begin(), ns.end());

  char date[32];
  const std::time_t now = std::time(nullptr);
  std::strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%SZ", std::gmtime(&now));
  const auto u64 = [](uint64_t v) { return std::to_string(v); };
  const auto hex = [](uint64_t v) {
    char b[17];
    std::snprintf(b, sizeof b, "%016llx", static_cast<unsigned long long>(v));
    return std::string(b);
  };
  const auto kib = [&](std::optional<uint64_t> v) { return v ? u64(*v) : std::string("na"); };
  char open_ms_s[32];
  std::snprintf(open_ms_s, sizeof open_ms_s, "%.3f", open_ms);
  const platform::MemoryStats mem = platform::memory_stats();
  const auto row = format_result_row({
      {"date", date}, {"experiment", a.at("experiment")}, {"commit", a.at("commit")}, {"impl", a.at("impl")},
      {"dataset", basename_no_ext(a.at("doc"))}, {"dataset_hash", hex(trace->doc_hash)},
      {"trace", kind_name(trace->kind)}, {"trace_hash", hex(trace_hash)}, {"seed", u64(trace->seed)},
      {"rep", a.at("rep")}, {"os", tsv_safe(platform::os_name())}, {"isa", isa_name()},
      {"cpu", tsv_safe(platform::cpu_name())}, {"compiler", tsv_safe("gcc " __VERSION__)},
      {"flags", MARKDOW_BUILD_FLAGS}, {"cache", cold ? "cold" : "warm"}, {"open_ms", open_ms_s},
      {"ops", u64(ns.size())}, {"p50_ns", u64(percentile(ns, 0.50))}, {"p95_ns", u64(percentile(ns, 0.95))},
      {"p99_ns", u64(percentile(ns, 0.99))}, {"max_ns", u64(ns.empty() ? 0 : ns.back())},
      {"peak_rss_kib", kib(mem.peak_rss_kib)}, {"peak_working_set_kib", kib(mem.peak_working_set_kib)},
      {"private_usage_kib", kib(mem.private_usage_kib)}, {"correct", correct ? "1" : "0"},
      {"note", tsv_safe(note)}});
  if (!row) return usage(("result row incomplete: " + row.error()).c_str());
  // The only write to stdout: no half rows. A failed write (e.g. disk full) is an error, not a result.
  if (std::fputs((*row + "\n").c_str(), stdout) < 0 || std::fflush(stdout) != 0)
    return usage("cannot write the result row to stdout");
  (void)window;
  return correct ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return usage("usage: markdow-bench gen|check|run [options]");
  const std::string cmd = argv[1];
  const Args a = parse(argc, argv);
  if (cmd == "gen") return cmd_gen(a);
  if (cmd == "check") return cmd_check(a);
  if (cmd == "run") return cmd_run(a);
  if (cmd == "fingerprint") return cmd_fingerprint();
  if (cmd == "header") {
    std::puts(result_header().c_str());
    return 0;
  }
  return usage("unknown command");
}
