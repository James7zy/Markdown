// markdow-bench — Experiment 001 harness CLI.
//   gen   --out DIR --size SIZE --seed N
//   check --impl NAME --doc FILE --trace FILE [--fault drop-edit:N|line-off:N]
// Exit codes: 0 pass, 1 verification failure, 2 usage or unreadable input.
#include <cstdio>
#include <map>
#include <string>

#include "buffer/docgen.hpp"
#include "buffer/hash.hpp"
#include "buffer/registry.hpp"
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
  std::string doc;
  Trace trace;
};

// Loads impl, document and trace; returns an exit code (0 = ok).
int load_inputs(const Args& a, Inputs& in) {
  if (!a.count("impl") || !a.count("doc") || !a.count("trace")) return usage("needs --impl --doc --trace");
  in.buf = make_buffer(a.at("impl"));
  if (!in.buf) return usage("unknown --impl");
  auto doc = platform::read_file(a.at("doc"));
  if (!doc) return usage("cannot read --doc");
  auto trace = read_trace(a.at("trace"));
  if (!trace) return usage("cannot read --trace (missing, truncated or wrong format)");
  if (fnv1a64(*doc) != trace->doc_hash) return usage("--doc does not match the trace's document hash");
  in.doc = std::move(*doc);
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
  std::printf("%s %s %s: %s\n", r.ok ? "PASS" : "FAIL", a.at("impl").c_str(), kind_name(in.trace.kind),
              r.message.c_str());
  return r.ok ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) return usage("usage: markdow-bench gen|check|run [options]");
  const std::string cmd = argv[1];
  const Args a = parse(argc, argv);
  if (cmd == "gen") return cmd_gen(a);
  if (cmd == "check") return cmd_check(a);
  return usage("unknown command");
}
