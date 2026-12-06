# S-001 规格：Experiment 001 文本缓冲区 Harness

- 里程碑：M0 · 标签：Feature · Linear：待同步（连接后回填）
- 关卡①：架构师批准（2026-12-06）
- 依据：[research/program.md](../../research/program.md)、[research/constraints.md](../../research/constraints.md)、[ADR-0001](../adr/0001-core-cpp23-zero-deps.md)、[ADR-0002](../adr/0002-platform-arch-layering.md)

## 目标

在写任何候选数据结构之前，先建好能**抓住错误**、能**重复测量**的实验台：

1. `TextBuffer` 接口及其语义（本文件定义，候选实现共同遵守）。
2. 平坦字节数组参考实现 `FlatBuffer`：正确性参考，不是 GB 级产品实现。
3. 确定性文档生成器与四类编辑轨迹（`typing`、`random`、`seek`、`mixed`），期望结果由参考实现在生成时写入轨迹。
4. 轨迹回放校验器：逐操作比对状态与查询结果，在检查点比对大小、行数、内容哈希，结尾全部撤销后比对原始哈希。
5. 故障注入：`FaultyBuffer` 可“悄悄丢一次编辑但返回成功”或“错算一次行起点”；门禁必须判失败，去掉故障后同一轨迹必须通过。
6. 基准 runner：打开到首个源码窗口耗时、每操作延迟 P50 / P95 / P99 / max、峰值内存，按行写入 `research/results.tsv`。
7. 在 Linux host 上测出 `FlatBuffer` 的噪声基线（1 MiB 全轨迹、100 MiB `typing` 与 `seek`）。

## 非目标

Piece Tree、Rope（S-003 / S-004）；Windows 构建与 `platform/win32`（S-002）；1 GiB 压测与留出复核（S-005）；GUI；Markdown 解析；mmap。

## `TextBuffer` 语义

- 内容是任意字节序列；所有偏移都是**字节偏移**，从 0 起。
- **字符边界**：偏移 `o` 是边界，当且仅当 `o == size()` 或第 `o` 个字节不是 UTF-8 续字节（`(b & 0xC0) != 0x80`）。不校验已载入内容本身是否为合法 UTF-8。
- **行**：只有 `\n` 是行终止符。CRLF 中的 `\r` 属于前一行内容；单独的 `\r` 是普通字节。`line_count() == '\n' 的个数 + 1`，因此空文档有 1 行，以 `\n` 结尾的文档最后一行为空行。
- `line_start(i)`：第 `i` 行（从 0 起）首字节的偏移；`i >= line_count()` 返回空值。
- `line_of(o)`：包含偏移 `o` 的行号；`o == size()` 属于最后一行；`o > size()` 返回空值。
- `replace(start, end, bytes)`：用 `bytes` 替换 `[start, end)`。按顺序检查：
  1. `start > end` 或 `end > size()` → `OutOfRange`
  2. `start` 或 `end` 不是字符边界 → `NotCharBoundary`
  3. `bytes` 不是合法 UTF-8 → `InvalidUtf8`
  4. `start == end` 且 `bytes` 为空 → `Ok`，不改变内容，**不记录撤销**
  5. 否则 → `Ok`，应用编辑并压入一条撤销记录
  
  被拒绝的编辑不改变内容、不记录撤销。允许在 CRLF 中间插入。
- `undo()`：撤销最近一次被记录的编辑，恢复到其之前的确切字节；没有可撤销记录 → `NothingToUndo`。撤销本身不可再撤销（首版不做 redo）。
- `read(start, end)`：复制 `[start, end)` 的字节，不要求字符边界；越界返回空串。
- `load(bytes)`：以给定字节替换全部内容并清空撤销栈。

## 验收行为

| # | 观察 | 证据 |
|---|---|---|
| A1 | 单元测试覆盖上述语义的每一条（空文档、CRLF、EOF 换行、边界拒绝、非法 UTF-8 拒绝、no-op 不入撤销栈、多次撤销恢复原字节） | `ctest` 输出 |
| A2 | 同一种子、同一大小生成的文档与轨迹逐字节一致，且文档包含中文、emoji、CRLF、围栏代码块、超长单行、无结尾换行的 EOF | 单元测试 |
| A3 | `FlatBuffer` 回放全部四类轨迹通过校验 | `markdow-bench check` 退出码 0 |
| A4 | **注入“丢一次编辑、照常返回成功”时校验失败**，并指出第一个不一致的操作序号；注入“错算一次行起点”同样失败；去掉故障后通过 | 单元测试 + ctest 中的 CLI 自检（期望失败） |
| A5 | `scripts/benchmark.sh` 每次运行为每个组合产出 5 行独立进程结果，字段齐全，`correct=1` | `research/results.tsv` |
| A6 | 报告 `FlatBuffer` 在 1 MiB 各轨迹的 P50 / P99 变异系数，作为后续候选的噪声门槛 | 切片报告 |
| A7 | L2 代码（`src/buffer/`、`benchmarks/buffer/` 的库部分）不包含任何 OS 或 ISA 头文件 | `scripts/test.sh` 中的 grep 检查 |

## 可能的假阳性

- **校验器本身不比对**：候选“全部返回 Ok”也能通过。A4 用故障注入排除。
- **检查点太稀**：丢掉的编辑恰好被后续操作掩盖（例如等长替换）。1 MiB 及以下的校验轨迹每 64 个操作设检查点并比对内容哈希。
- **参考与候选共用同一个错误**：参考实现必须简单到可以逐条对照本语义审读；它的单元测试不依赖生成器。
- **计时包含校验**：查询结果在计时外比对；检查点不计入延迟样本。

## 必需门禁

`scripts/test.sh`（构建 + `ctest` 全绿 + A7 检查），`scripts/benchmark.sh --quick`（1 MiB，确认 A5 字段与 `correct=1`）。完整噪声基线（A6）由测试专家在关卡②复跑。
