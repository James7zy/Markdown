# MKD-64 MD-001 收口 实施计划

> **执行方式**：按 [Delivery 协议](../loop/delivery.md)，主会话担任架构师与高级研发工程师，逐任务实现；关卡② 由一个全新 subagent 担任测试专家。步骤用复选框跟踪。

**目标**：`TextBuffer::load` 改为从 `ByteSource` 加载，加入 posix 文件字节源、元数据门禁、`doc-1g` 内存门禁，修复 F5–F7。

**架构**：`ByteSource` 在 L2（`src/buffer/`），posix 实现在 L1（`src/platform/posix/`），通过 `platform.hpp` 的工厂函数暴露。门禁分两层：单元测试里的自报内存（`resident_bytes`），基准里的进程峰值 RSS。

**技术栈**：C++23、CMake + Ninja、GCC 13、零依赖测试 runner（`tests/unit/test.hpp`）、bash。

**规格**：[docs/specs/mkd-64-byte-source.md](../specs/mkd-64-byte-source.md)

## 全局约束

- L2/L3 不得包含 OS 或 ISA 头文件（ADR-0002），`scripts/check-neutrality.sh src/buffer benchmarks/buffer` 必须通过。
- 零第三方依赖（ADR-0001）。
- 生成器指纹必须保持 `e6420e8688052183`。
- 64 MiB = 65536 KiB；元数据门禁余量 64 KiB；元数据门禁的两个尺寸是 64 KiB 与 4 MiB。
- 退出码：0 通过，1 校验失败，2 用法错误或输入不可用（含 F6、F7 的拒绝）。
- 提交顺序：spec/plan 文档 → RED（全部失败测试 + 可编译空桩）→ GREEN（实现，可多个）→ 报告与 devlog。提交信息用英文。

## Review Focus

1. **短读**：`pread` 可能少读，文件字节源必须循环读满。由 `file_source_reads_large_span` 读 3 MiB 覆盖。
2. **`offset + n` 溢出**：`read_at(UINT64_MAX, span(1))` 必须返回 false 而不是回绕。由 `memory_source_rejects_overflow` 覆盖。
3. **空文件**：0 字节文件能打开，`size() == 0`，`FlatBuffer` 加载后是 1 行的空文档。由 `file_source_empty_file` 覆盖。
4. **字节源比缓冲区先失效**：`load` 接收 `shared_ptr`，缓冲区持有它，因此调用方提前释放不会悬空。由 `flat_load_keeps_working_after_caller_drops_source` 覆盖。
5. **故障在校验失败之后才轮到触发**：回放在第一处不一致就停止，`fired()` 只在真正生效时为 true，所以“FAIL 但未触发”不会发生。由 `faulty_buffer_fired_flag` 覆盖。

---

### 任务 1：`ByteSource` 与 `TextBuffer::load` 迁移

**文件**
- 新建：`src/buffer/byte_source.hpp`、`src/buffer/byte_source.cpp`
- 修改：`src/buffer/text_buffer.hpp`、`src/buffer/flat_buffer.{hpp,cpp}`、`benchmarks/buffer/trace.cpp`（`Recorder`）、`benchmarks/buffer/verify.{hpp,cpp}`、`CMakeLists.txt`（`markdow_core` 加 `byte_source.cpp`）
- 测试：新建 `tests/unit/test_byte_source.cpp`；修改 `tests/unit/test_flat_buffer.cpp`、`tests/unit/test_verify.cpp` 里的 `load` 调用

**接口**
- 产出：`class ByteSource { uint64_t size() const; bool read_at(uint64_t offset, std::span<char> out) const; }`；`std::shared_ptr<const ByteSource> memory_source(std::string bytes)`；`bool TextBuffer::load(std::shared_ptr<const ByteSource>)`；`uint64_t TextBuffer::resident_bytes() const`；`replay_and_verify(TextBuffer&, std::shared_ptr<const ByteSource>, const Trace&)`。

- [ ] 测试 `memory_source_reads`：`memory_source("abc中")` 的 `size()==6`；`read_at(1, 3 字节)` 得 `"bc\xE4"`；`read_at(6, 空)` 为 true；`read_at(5, 2 字节)` 为 false。
- [ ] 测试 `memory_source_rejects_overflow`：`read_at(UINT64_MAX, 1 字节)` 为 false。
- [ ] 测试 `flat_load_from_failing_source`：一个 `read_at` 恒返回 false、`size()==10` 的测试字节源，`load` 返回 false，之后 `size()==0`、`line_count()==1`。
- [ ] 测试 `flat_load_keeps_working_after_caller_drops_source`：`auto s = memory_source("a\nb"); b.load(s); s.reset();` 之后 `read(0,3)=="a\nb"`。
- [ ] 测试 `flat_resident_bytes_tracks_content`：加载 1000 字节后 `resident_bytes() >= 1000`。
- [ ] 现有测试把 `load("...")` 改为 `load(memory_source("..."))`；`replay_and_verify` 调用改传 `memory_source(doc)`。
- [ ] 实现：`FlatBuffer::load` 按 `src->size()` 分配并一次 `read_at(0, …)`，失败时清空并返回 false；`resident_bytes()` = `data_.capacity()` + 撤销记录字节 + `line_starts_.capacity()*8`。`FaultyBuffer` 转发两者。`Recorder` 改用 `memory_source(doc)`。
- [ ] 验证：`scripts/test.sh` 全绿；`build/markdow-bench fingerprint` 输出 `e6420e8688052183`。

### 任务 2：posix 文件字节源

**文件**
- 修改：`src/platform/platform.hpp`（删除 `read_file`，加入 `open_file_source`）、`src/platform/posix/platform_posix.cpp`、`benchmarks/buffer/main.cpp`（`check` 与 `run` 改用文件字节源；文档哈希改为加载后 `hash_buffer(*buf)` 与 `trace->doc_hash` 比较）、`CMakeLists.txt`（`markdow-unit` 链接 `markdow_platform`）
- 测试：新建 `tests/unit/test_file_source.cpp`

**接口**
- 消费：任务 1 的 `ByteSource`。
- 产出：`std::shared_ptr<const ByteSource> platform::open_file_source(const std::string& path)`。

- [ ] 测试 `file_source_matches_bytes`：把 `generate_document(65536, 3)` 写入临时文件，`size()` 相等，`read_at(1000, 5000 字节)` 与对应子串相等。
- [ ] 测试 `file_source_reads_large_span`：3 MiB 文档整段 `read_at(0, 3 MiB)` 与原串相等。
- [ ] 测试 `file_source_missing_path`：不存在的路径返回 nullptr。
- [ ] 测试 `file_source_out_of_range`：`read_at(size, 1 字节)` 为 false。
- [ ] 测试 `file_source_empty_file`：0 字节文件 `size()==0`，`FlatBuffer` 加载后 `line_count()==1`。
- [ ] 实现：`open` + `fstat` 取大小，`pread` 循环读满并处理 `EINTR`，析构时 `close`。临时文件放在 `std::filesystem::temp_directory_path()`。
- [ ] `main.cpp`：`run` 的计时段为“打开文件字节源 + `load` + 读首个 64 行窗口”；`check` 同样从文件加载；文档与轨迹不匹配仍是退出码 2。
- [ ] 验证：`scripts/test.sh` 全绿（CLI 自检照常通过）。

### 任务 3：元数据门禁

**文件**
- 修改：`benchmarks/buffer/registry.{hpp,cpp}`
- 测试：新建 `tests/unit/test_memory_gate.cpp`

**接口**
- 产出：`std::span<const std::string_view> buffer_names()`（当前为 `{"flat"}`）；`inline constexpr std::string_view kReferenceImpl = "flat"`；`bool metadata_grows(TextBuffer& small, TextBuffer& large)`，在 `benchmarks/buffer/registry.hpp` 声明。分别加载 `generate_document(64 KiB, 1)` 与 `generate_document(4 MiB, 1)`，各调用 `line_count()` 与 `read(0, 4096)`，返回 `large.resident_bytes() > small.resident_bytes() + 64 KiB`。

- [ ] 测试 `metadata_gate_candidates_do_not_grow`：对 `buffer_names()` 中除 `kReferenceImpl` 外的每个名字，`metadata_grows` 为 false。
- [ ] 测试 `metadata_gate_detects_flat_growth`：对两个 `FlatBuffer`，`metadata_grows` 为 true。
- [ ] 验证：`scripts/test.sh` 全绿。

### 任务 4：`doc-1g` 内存门禁脚本与基准接入

**文件**
- 新建：`scripts/check-memory-gate.sh`、`tests/scripts/fixtures/memory-gate-{pass,fail}.tsv`
- 修改：`scripts/benchmark.sh`、`CMakeLists.txt`（两个 ctest）

- [ ] 夹具：表头取 `research/results.tsv` 首行。`pass` 含一行 `flat` 在 `doc-1g-s1` 上 `peak_rss_kib=2200000`（豁免）和一行 `piece-tree` 在 `doc-1g-s1` 上 `65536`；`fail` 含一行 `piece-tree` 在 `doc-1g-s1` 上 `65537`。
- [ ] ctest `memory_gate_pass`（`PASS_REGULAR_EXPRESSION "^PASS"`）与 `memory_gate_fail`（`"^FAIL: "`）。
- [ ] 实现：按表头名定位 `impl`、`dataset`、`peak_rss_kib` 列，用 awk 检查。缺列时输出 `FAIL: missing column` 并退出 2。
- [ ] `benchmark.sh` 完整模式：`IMPLS` 中去掉 `flat` 后非空，就 `ensure_dataset 1g 1`，对这些候选跑 `1g typing` 与 `1g seek`（warm），然后 `scripts/check-memory-gate.sh research/results.tsv`。
- [ ] 验证：`scripts/test.sh` 全绿；`scripts/benchmark.sh --quick` 照常运行。

### 任务 5：F5 退出码断言（MKD-65）

**文件**
- 新建：`tests/scripts/expect_exit.sh`
- 修改：`CMakeLists.txt`

- [ ] ctest `expect_exit_rejects_zero_exit`：`expect_exit.sh 1 '^FAIL flat ' sh -c 'echo "FAIL flat x"; exit 0'`，要求输出匹配 `^FAIL: `。
- [ ] ctest `expect_exit_rejects_wrong_output`：`expect_exit.sh 1 '^FAIL flat ' sh -c 'echo nope; exit 1'`，要求输出匹配 `^FAIL: `。
- [ ] `cli_check_drop_edit` 与 `cli_check_line_off` 改为通过 `expect_exit.sh 1 '^FAIL flat ' markdow-bench check ...` 运行，`PASS_REGULAR_EXPRESSION "^PASS"`。
- [ ] 验证：`scripts/test.sh` 全绿。

### 任务 6：F6 故障必须生效（MKD-66）

**文件**
- 修改：`benchmarks/buffer/verify.{hpp,cpp}`（`bool FaultyBuffer::fired() const`）、`benchmarks/buffer/main.cpp`、`CMakeLists.txt`
- 测试：`tests/unit/test_verify.cpp`

- [ ] 测试 `faulty_buffer_fired_flag`：`DropEdit` 第 10 次在 64 KiB random 轨迹上 `fired()` 为 true；`DropEdit` 第 1000000 次回放后为 false（且该回放通过）；`None` 时为 false。
- [ ] ctest `cli_check_unknown_fault`：`expect_exit.sh 2 '' markdow-bench check ... --fault bogus:1`。
- [ ] ctest `cli_check_fault_never_fired`：`--fault drop-edit:1000000`，`expect_exit.sh 2 ...`，并且 stderr 中有 `never fired`（`expect_exit.sh` 把 stderr 合并进输出后再匹配：首行正则为 `never fired`）。
- [ ] 实现：`check` 在回放后，如果请求了故障而 `!buf.fired()`，向 stderr 输出 `markdow-bench: --fault <值> never fired` 并返回 2，不打印 PASS/FAIL 行。
- [ ] 验证：`scripts/test.sh` 全绿。

`expect_exit.sh` 的匹配对象定义为“stdout 与 stderr 合并后的首行”，任务 5 的用法不受影响（那时 stderr 为空）。

### 任务 7：F7 轨迹语义校验（MKD-67）

**文件**
- 修改：`benchmarks/buffer/trace.{hpp,cpp}`、`benchmarks/buffer/main.cpp`
- 测试：`tests/unit/test_trace.cpp`

**接口**
- 产出：`std::optional<std::string> validate_trace(const Trace& t, uint64_t doc_size)`，通过时返回空值，否则返回 `"op N: <原因>"`。

- [ ] 测试 `validate_accepts_generated_traces`：64 KiB 文档四类轨迹全部返回空值。
- [ ] 测试 `validate_rejects_*`，每条手工构造一个坏轨迹（文档大小 7），并在末尾补合法的 `Checkpoint` + `UndoAll` 以隔离违规：
  - `ok_replace_out_of_bounds`：`Replace a=0 b=8` 期望 `Ok`；
  - `out_of_range_that_fits`：`Replace a=0 b=1` 期望 `OutOfRange`；
  - `bad_status_value`：`Replace` 期望状态 `9`；
  - `undo_beyond_history`：开头 `Undo` 期望 `Ok`；
  - `nothing_to_undo_with_history`：一次期望 `Ok` 的 `Replace a=0 b=1 text="x"` 之后 `Undo` 期望 `NothingToUndo`；
  - `checkpoint_size_mismatch`：`Checkpoint expect=6`；
  - `missing_final_undo_all`：轨迹只以 `Checkpoint` 结尾。
- [ ] 实现：模拟大小 `size` 与撤销栈（每项存 `inserted_len`、`removed_len`）。期望 `Ok` 的 `Replace`：若 `a==b && text.empty()` 则不入栈，否则入栈并 `size += text.size() - (b - a)`。期望 `Ok` 的 `Undo` 出栈并反向修正大小。`UndoAll` 清空撤销栈并把大小恢复到初始值。期望为 `NotCharBoundary` / `InvalidUtf8` 的 `Replace` 只检查 `a <= b <= size`。
- [ ] `main.cpp`：`check` 与 `run` 在加载后调用 `validate_trace(trace, source->size())`，失败时 `usage("trace fails semantic validation: " + reason)`。
- [ ] 验证：`scripts/test.sh` 全绿；指纹不变。

### 任务 8：1 GiB 证据、报告与 Jira

- [ ] `scripts/ensure-dataset.sh build/markdow-bench benchmarks/datasets 1g 1`，然后 `build/markdow-bench check --impl flat --doc benchmarks/datasets/doc-1g-s1.md --trace benchmarks/datasets/1g-s1-seek.trace`，期望 `PASS`。
- [ ] 关卡②：全新 subagent 测试专家，只拿规格、待验 commit 与复跑命令。
- [ ] 报告 `docs/reports/mkd-64-byte-source.md`、devlog `docs/devlog/mkd-64-byte-source.md`；更新 CONTEXT.md。
- [ ] Jira：MKD-65、66、67 转为 Done 并评论 commit；MKD-64 评论进度（剩余 BOM / 二进制拒绝与只读视图合同，保持 In Progress）。
