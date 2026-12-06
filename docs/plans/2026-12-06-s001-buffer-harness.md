# S-001 Buffer Harness Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (Delivery protocol: main session implements; a fresh subagent performs gate ② acceptance). Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build the Experiment 001 test bench — `TextBuffer` contract, `FlatBuffer` reference, deterministic documents and traces, a trace verifier proven by fault injection, and a benchmark runner that writes `research/results.tsv`.

**Architecture:** OS/ISA-neutral library `markdow_core` (`src/buffer/`) and `markdow_harness` (`benchmarks/buffer/`, minus `main.cpp`); OS access only through `src/platform/platform.hpp` with a `posix` backend now and `win32` in S-002. One CLI `markdow-bench` (`gen` / `check` / `run`); one zero-dependency unit-test binary `markdow-unit`; both wired into `ctest`.

**Tech Stack:** C++23, GCC 13, CMake ≥ 3.28 + Ninja, no third-party libraries.

**Spec:** [docs/specs/s001-buffer-harness.md](../specs/s001-buffer-harness.md)

## Global Constraints

- `-std=c++23`, Release `-O2`, no `-march=native`; warnings `-Wall -Wextra`.
- No third-party dependencies; no `<random>` distributions; RNG is splitmix64.
- Files under `src/buffer/` and `benchmarks/buffer/` (except `main.cpp`) must not include `windows.h`, `unistd.h`, `sys/`, `fcntl.h`, `immintrin.h`, `arm_neon.h`.
- Hash is FNV-1a 64 (offset `0xcbf29ce484222325`, prime `0x100000001b3`).
- Commit order on the branch: spec/plan doc → one RED test commit → GREEN commits → report/devlog doc.

## Review Focus

- Empty document (`load("")`): `line_count()==1`, `line_start(0)==0`, `line_of(0)==0`, any non-empty delete is `OutOfRange`. → `flat_empty_document` (Task 2).
- Edit that splits a CRLF pair then undo: bytes restored exactly, line count unchanged by the split. → `flat_crlf_split_and_undo` (Task 2).
- Equal-length replacement silently dropped: must still be caught (checkpoint hash). → `verify_catches_dropped_equal_length_replace` (Task 5).
- Trace file truncated or wrong magic: `read_trace` returns `std::nullopt`, CLI exits 2 (not a false PASS). → `trace_rejects_truncated_file` (Task 4).
- Document ends exactly at a multi-byte character after truncation to target size: generator never cuts a code point. → `docgen_exact_size_and_valid_utf8` (Task 3).

---

## File Structure

| File | Responsibility |
|---|---|
| `CMakeLists.txt` | targets `markdow_core`, `markdow_platform`, `markdow_harness`, `markdow-unit`, `markdow-bench`; ctest registration |
| `src/buffer/text_buffer.hpp` | `EditStatus`, `TextBuffer` interface |
| `src/buffer/utf8.hpp` | `is_char_boundary`, `is_valid_utf8` |
| `src/buffer/hash.hpp` | `Fnv64`, `fnv1a64`, `hash_buffer` |
| `src/buffer/flat_buffer.{hpp,cpp}` | reference implementation |
| `src/platform/platform.hpp` | `read_file`, `write_file`, `drop_file_cache`, `peak_rss_kib`, `os_name`, `cpu_name` |
| `src/platform/posix/platform_posix.cpp` | posix backend |
| `benchmarks/buffer/rng.hpp` | `SplitMix64` |
| `benchmarks/buffer/docgen.{hpp,cpp}` | `generate_document` |
| `benchmarks/buffer/trace.{hpp,cpp}` | `Op`, `Trace`, `generate_trace`, `write_trace`, `read_trace`, `trace_plan` |
| `benchmarks/buffer/verify.{hpp,cpp}` | `VerifyResult`, `replay_and_verify`, `FaultyBuffer` |
| `benchmarks/buffer/registry.{hpp,cpp}` | `make_buffer(name)` |
| `benchmarks/buffer/main.cpp` | CLI |
| `tests/unit/test.hpp`, `test_main.cpp` | runner: `TEST`, `CHECK`, `CHECK_EQ` |
| `tests/unit/test_{utf8,flat_buffer,docgen,trace,verify}.cpp` | unit tests |
| `scripts/{build,test,benchmark}.sh` | entry points |

## Interfaces (all tasks)

```cpp
namespace markdow {
enum class EditStatus : uint8_t { Ok, OutOfRange, NotCharBoundary, InvalidUtf8, NothingToUndo };
inline constexpr uint64_t kNone = UINT64_MAX;               // serialized form of "no value"
class TextBuffer {
 public:
  virtual ~TextBuffer() = default;
  virtual void load(std::string bytes) = 0;
  virtual EditStatus replace(uint64_t start, uint64_t end, std::string_view bytes) = 0;
  virtual EditStatus undo() = 0;
  virtual uint64_t size() const = 0;
  virtual uint64_t line_count() const = 0;
  virtual std::optional<uint64_t> line_start(uint64_t line) const = 0;
  virtual std::optional<uint64_t> line_of(uint64_t offset) const = 0;
  virtual std::string read(uint64_t start, uint64_t end) const = 0;
};
bool is_char_boundary(std::string_view bytes, uint64_t offset);   // utf8.hpp
bool is_valid_utf8(std::string_view bytes);                         // utf8.hpp
uint64_t fnv1a64(std::string_view bytes, uint64_t seed = 0xcbf29ce484222325ull);  // hash.hpp
uint64_t hash_buffer(const TextBuffer& b);                          // hash.hpp, reads 1 MiB chunks
class FlatBuffer final : public TextBuffer { public: const std::string& bytes() const; /* + overrides */ };
std::unique_ptr<TextBuffer> make_buffer(std::string_view name);     // registry: "flat"; nullptr otherwise
}
namespace markdow::bench {
struct SplitMix64 { explicit SplitMix64(uint64_t seed); uint64_t next(); uint64_t below(uint64_t n); };
std::string generate_document(uint64_t size, uint64_t seed);
enum class TraceKind : uint8_t { Typing, Random, Seek, Mixed };
enum class OpType : uint8_t { Replace, Undo, LineStart, LineOf, Read, Checkpoint, UndoAll };
struct Op { OpType type; uint64_t a = 0, b = 0; std::string text; uint8_t expect_status = 0;
            uint64_t expect = 0, expect2 = 0, expect3 = 0; };
// expect for: LineStart/LineOf -> value or kNone; Read -> fnv1a64(bytes);
// Checkpoint -> size, expect2 = line_count, expect3 = hash_buffer; UndoAll -> hash after undoing everything
struct Trace { TraceKind kind; uint64_t seed; uint64_t doc_hash; std::vector<Op> ops; };
struct TracePlan { uint64_t ops; uint64_t checkpoint_every; };     // 0 = only final checkpoint
TracePlan trace_plan(uint64_t doc_size);
Trace generate_trace(TraceKind kind, uint64_t seed, const std::string& doc, TracePlan plan);
bool write_trace(const std::string& path, const Trace& t);
std::optional<Trace> read_trace(const std::string& path);
struct VerifyResult { bool ok; uint64_t first_bad_op; std::string message; };
VerifyResult replay_and_verify(TextBuffer& buf, const std::string& doc, const Trace& t);
enum class FaultKind : uint8_t { None, DropEdit, LineStartOffByOne };
class FaultyBuffer final : public TextBuffer { public: FaultyBuffer(TextBuffer& inner, FaultKind k, uint64_t nth); };
}
```

`trace_plan`: size ≤ 64 KiB → `{2000, 16}`; ≤ 1 MiB → `{20000, 64}`; ≤ 100 MiB → `{5000, 0}`; else `{2000, 0}`.
`FaultyBuffer` counts its own calls from 1: `DropEdit` makes the nth `replace` that would return `Ok` return `Ok` without forwarding; `LineStartOffByOne` adds 1 to the nth successful `line_start` result.

---

### Task 1: Skeleton, runner, UTF-8, hash, neutrality check — and the RED commit

**Files:** Create `CMakeLists.txt`, `scripts/build.sh`, `scripts/test.sh`, `tests/unit/test.hpp`, `tests/unit/test_main.cpp`, all five `tests/unit/test_*.cpp`, every header listed above, and stub `.cpp` files that compile and return wrong-but-typed values (`FlatBuffer` stays empty and returns `Ok`; generators return empty; `replay_and_verify` returns `{true, 0, ""}`).

- [ ] **Step 1:** Write `test.hpp` (`TEST(name)`, `CHECK(c)`, `CHECK_EQ(a,b)`; failures counted, `markdow-unit [filter]` exits 1 on any failure).
- [ ] **Step 2:** Write all unit tests listed in Tasks 2–5 (names and assertions below).
- [ ] **Step 3:** `scripts/test.sh` = configure Ninja Release into `build/`, build, `ctest --output-on-failure`, then the neutrality grep over `src/buffer benchmarks/buffer` excluding `main.cpp`; non-zero exit on any failure.
- [ ] **Step 4:** Run `scripts/test.sh`. Expected: builds; `markdow-unit` reports failures in flat/docgen/trace/verify tests; `utf8_*` and `hash_*` pass (implemented inline in headers in this task).
- [ ] **Step 5:** Commit `test: S-001 RED — buffer contract, generators, verifier`.

Tests owned here: `utf8_boundary` — `is_char_boundary("a中", 0/1/4)==true`, `(…,2)==false`, `(…,3)==false`; `utf8_validity` — `is_valid_utf8("中😀")`, `!is_valid_utf8("\xC3")`, `!is_valid_utf8("\xED\xA0\x80")` (surrogate), `!is_valid_utf8("\xC0\x80")` (overlong); `hash_known_vector` — `fnv1a64("")==0xcbf29ce484222325`, `fnv1a64("a")==0xaf63dc4c8601ec8c`.

### Task 2: FlatBuffer reference

**Files:** `src/buffer/flat_buffer.cpp` · Test: `tests/unit/test_flat_buffer.cpp`

Approach: `std::string` content; lazily rebuilt `std::vector<uint64_t>` line starts (dirty flag, `mutable`); undo stack of `{start, removed, inserted_len}`.

Tests: `flat_empty_document`; `flat_line_semantics` — `"a\r\nb\n"` → `line_count()==3`, `line_start(1)==3`, `line_start(2)==5`, `line_start(3)` empty, `line_of(2)==0`, `line_of(5)==2`, `line_of(6)` empty; `flat_replace_validation` — on `"a中b"`: `replace(2,2,"x")==NotCharBoundary`, `replace(0,9,"")==OutOfRange`, `replace(3,1,"")==OutOfRange`, `replace(0,0,"\xC3")==InvalidUtf8`, content unchanged after each; `flat_noop_not_recorded` — `replace(1,1,"")==Ok` then `undo()==NothingToUndo`; `flat_multi_undo_restores_bytes` — three edits then three undos give original bytes, fourth `undo()==NothingToUndo`; `flat_crlf_split_and_undo` — insert `"x"` at 2 in `"a\r\nb"` → `"a\rx\nb"`, `line_count()==2`, undo restores; `flat_read_out_of_range_empty` — `read(2,99)==""`.

- [ ] Implement; run `build/markdow-unit flat_` → all PASS; commit `feat(buffer): FlatBuffer reference implementation`.

### Task 3: RNG and document generator

**Files:** `benchmarks/buffer/rng.hpp`, `docgen.cpp` · Test: `tests/unit/test_docgen.cpp`

Approach: blocks chosen by RNG — heading, paragraph (ASCII words, CJK words, emoji), CRLF paragraph, fenced code block, nested list, table, blank line; one long single line of `min(size/8, 8 MiB)` bytes inserted once near one third; truncate to exactly `size` at a char boundary, padding with ASCII if short; strip trailing `\n` bytes and pad with `x` so EOF has no newline.

Tests: `rng_known_sequence` — `SplitMix64(0).next()==0xe220a8397b1dcdaf`; `docgen_deterministic` — two calls `(65536, 7)` are equal, `(65536, 8)` differs; `docgen_exact_size_and_valid_utf8` — for sizes `{1000, 65536, 65537}`: `size()` exact, `is_valid_utf8`, last byte `!= '\n'`; `docgen_has_required_features` — 64 KiB doc contains `"\r\n"`, `"```"`, a CJK byte sequence, a 4-byte emoji lead (`0xF0`), and a line ≥ 8192 bytes.

- [ ] Implement; `build/markdow-unit docgen_` and `rng_` PASS; commit `feat(harness): deterministic document generator`.

### Task 4: Traces

**Files:** `benchmarks/buffer/trace.cpp` · Test: `tests/unit/test_trace.cpp`

Approach: generation drives a `FlatBuffer` and records each op's expected result from it. Per kind (see constraints.md): `typing` keeps a cursor, ~85 % one-piece insert, ~10 % backspace of the previous character, undo every 50 ops; `random` mixes insert / delete ≤ 256 B / replace, 5 % at offset 0, 5 % at EOF, 5 % CRLF splits, 5 % deliberately invalid (mid-code-point or past end), 5 % undo, 10 % queries; `seek` issues `LineStart`, `LineOf` and 40-line `Read`; `mixed` picks one of the three per op. Insert `Checkpoint` every `checkpoint_every` ops and always one at the end, then one `UndoAll`. File format: magic `MDTR`, version `1`, little-endian fixed-width fields.

Tests: `trace_deterministic` — two `generate_trace(Random, 3, doc64k, trace_plan(65536))` have equal serialized bytes; `trace_plan_values` — `trace_plan(65536).ops==2000`, `trace_plan(1<<20).checkpoint_every==64`, `trace_plan(100<<20).checkpoint_every==0`; `trace_random_has_rejections` — some `Replace` has `expect_status` `NotCharBoundary` and some `OutOfRange`; `trace_ends_with_checkpoint_and_undo_all` — last op `UndoAll` with `expect==fnv1a64(doc)`, previous op `Checkpoint`; `trace_roundtrip` — `write_trace` then `read_trace` gives identical ops; `trace_rejects_truncated_file` — file cut to half → `read_trace` returns `std::nullopt`.

- [ ] Implement; `build/markdow-unit trace_` PASS; commit `feat(harness): deterministic edit traces with expected results`.

### Task 5: Verifier and fault injection

**Files:** `benchmarks/buffer/verify.cpp`, `registry.cpp`, `main.cpp` (`gen`, `check`) · Test: `tests/unit/test_verify.cpp`; ctest CLI tests in `CMakeLists.txt`

Approach: `replay_and_verify` loads `doc`, replays every op, compares to expectations, stops at the first mismatch with its op index and a message naming expected vs actual. `markdow-bench gen --out DIR --size SIZE --seed N` writes `doc-SIZE-sN.md` and `SIZE-sN-{typing,random,seek,mixed}.trace`; `check --impl NAME --doc F --trace T [--fault drop-edit:N|line-off:N]` exits 0 on PASS, 1 on FAIL, 2 on usage or unreadable input. Sizes accept `64k`, `1m`, `100m`, `1g`.

Tests: `verify_flat_passes_all_kinds` — each kind on a 64 KiB doc returns `ok`; `verify_catches_dropped_edit` — `FaultyBuffer(flat, DropEdit, 10)` on `Random` returns `!ok` and `first_bad_op < ops.size()`; `verify_catches_dropped_equal_length_replace` — hand-built trace `Replace(0,1,"b")` on `"a…"` dropped → `!ok`; `verify_catches_line_start_off_by_one` — `FaultyBuffer(flat, LineStartOffByOne, 1)` on `Seek` → `!ok`; `verify_clean_faulty_wrapper_passes` — `FaultKind::None` → `ok`.

ctest: fixture `gen_64k` runs `gen --size 64k --seed 1`; `cli_check_flat_*` (4 kinds) pass; `cli_check_drop_edit` and `cli_check_line_off` have `WILL_FAIL TRUE`.

- [ ] Implement; `scripts/test.sh` fully green; commit `feat(harness): trace verifier with fault-injection self-test`.

### Task 6: Platform backend, benchmark runner, baseline

**Files:** `src/platform/platform.hpp`, `src/platform/posix/platform_posix.cpp`, `main.cpp` (`run`), `scripts/benchmark.sh`, `benchmarks/datasets/README.md`

Approach: `run --impl NAME --doc F --trace T --rep N --experiment E --commit C [--cold]` — optional `drop_file_cache`; time `read_file + load + read(0, line_start(64) or size)` as `open_ms`; replay ops timing each with `steady_clock` (Checkpoint/UndoAll executed but not sampled); verify after timing; print one TSV row matching the `research/results.tsv` header (compiler from `__VERSION__`, flags from a CMake definition). `benchmark.sh [--quick]` generates missing datasets under `benchmarks/datasets/`, runs 5 reps per `(impl, dataset, trace)` in separate processes, appends rows. `--quick` = `1m` only.

- [ ] Run `scripts/benchmark.sh --quick`; expected 20 new rows, all `correct=1`.
- [ ] Run full baseline (`1m` all kinds; `100m` typing + seek); compute P50/P99 CV per combination into the report.
- [ ] Commit `feat(bench): posix platform backend and benchmark runner`.

### Task 7: Report and devlog

- [ ] `docs/reports/s001-buffer-harness.md` (commits, gate output excerpts, architect review, noise table, gaps, next step) and `docs/devlog/s001-buffer-harness.md` (usage, how the verifier works, evidence); update `CONTEXT.md`. Commit `docs: S-001 report and devlog`.
