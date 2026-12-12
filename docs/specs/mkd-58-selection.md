# MKD-58 规格：MD-007 Buffer 选型裁定（留出复核）

- Jira：MKD-58（MD-007）· 依据：[ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md) §2、[ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md)、[research/constraints.md](../../research/constraints.md)、[Quality 闭环](../loop/quality.md)
- 候选：`piecetree`（MKD-59，代码 `a24fed2`，修复 `94774bc`）；参考：`flat`

## 目标

以事先冻结的规则在留出种子 `9001` 上复核 Piece Tree，给出采纳 / 拒绝 / 证据不足的结论，并以 ADR-0006 记录首版 Buffer 选择。

## 范围

- `scripts/benchmark.sh --holdout`：只用种子 9001，跑 `mixed` 轨迹（调参期从未运行）。组合：
  - `doc-1m`：typing / random / seek / mixed，热缓存，flat 与候选；
  - `doc-100m`：typing / seek / mixed，热缓存，flat 与候选；
  - `doc-1g`：typing / seek / mixed，热缓存，仅候选，随后跑 64 MiB 内存门禁。
- 每组 5 次独立进程；结果追加到 `research/results.tsv`，`experiment` 列为 `exp001-holdout`。
- ADR-0006：首版 Buffer 选择及复核条件。

不在范围：候选调优（本切片不改 `src/`）；Rope（MD-005）只在拒绝时启动；Windows 实机数字（MD-054）。

## 冻结的裁定规则（在看到任何 9001 数据之前写定）

| # | 规则 | 判据 |
|---|---|---|
| R1 正确性 | 每个留出组合的每次重复 `correct=1` | 任一失败即拒绝 |
| R2 内存 | `check-memory-gate.sh` 对本次提交的 doc-1g 候选行 PASS（峰值 RSS ≤ 64 MiB） | 失败即拒绝。flat 在 doc-1g 约 1.3 GB，按 ADR-0003 不具备资格 |
| R3 延迟上限 | 候选在 doc-100m 与 doc-1g 的 typing / seek / mixed：P99 中位数 ≤ 1 ms；doc-100m `open_ms` 中位数 ≤ 2000 ms | 超出即拒绝（1 ms 约为 16 ms 帧预算的 1/16） |
| R4 收益复现 | doc-100m typing P50：候选比 flat 改善 > 2 × 两者 P50 CV 的较大者，且 ≥ 5% | 未复现记为证据不足 |
| R5 已知退化 | seek 慢于 flat 视为已知代价，只受 R3 约束 | — |

结论：R1–R4 全过为**采纳**；R1、R2 或 R3 失败为**拒绝**，启动 MKD-60 Rope；只有 R4 不过为**证据不足**，重跑一次留出集，仍不过则按 ADR-0003 暂用 Piece Tree（flat 不满足内存约束），并在 MD-016 前复核。

按 research/constraints.md：看过留出结果后若再调优候选，本次留出集转入回归，下一次终验换新种子。

## 验收

- H1 `scripts/benchmark.sh --holdout` 生成上述全部组合，每组 5 行，种子 9001，`experiment=exp001-holdout`。
- H2 内存门禁输出 `PASS: 15 doc-1g candidate rows within 65536 KiB`。
- H3 报告列出每组中位数，逐条给出 R1–R5 的判定。
- H4 ADR-0006 已接受，CONTEXT.md 指向下一切片。
- 门禁：`scripts/test.sh`、`scripts/test-windows.sh` 通过。

## 误判防护

- 留出数据集由同一生成器指纹生成（`ensure-dataset.sh`），文件哈希随结果记录。
- `--holdout` 不跑种子 1，防止把调参数据当作留出证据。
