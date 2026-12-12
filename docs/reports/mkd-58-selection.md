# MKD-58 切片报告：MD-007 Buffer 选型裁定

- Jira：MKD-58（MD-007）· 规格 [docs/specs/mkd-58-selection.md](../specs/mkd-58-selection.md) · 决策 [ADR-0006](../adr/0006-first-release-buffer-piece-tree.md)
- 提交：规则冻结与 `--holdout` 模式 `1143afb` → 留出结果、ADR、报告（本提交）

## 结论：采纳 Piece Tree

规则 R1–R5 在运行种子 9001 之前提交。留出运行命令：`IMPLS="flat piecetree" scripts/benchmark.sh --holdout`，结果行 `experiment=exp001-holdout`、`commit=1143afb`，共 85 行。

| 实现 | 数据集 | 轨迹 | open_ms | P50 ns | P99 ns | P50 CV | 峰值 RSS KiB | 正确 |
|---|---|---|---:|---:|---:|---:|---:|---|
| flat | doc-1m | typing | 0.7 | 6758 | 9010 | 0.2% | 9484 | 5/5 |
| piecetree | doc-1m | typing | 0.7 | 399 | 15683 | 0.4% | 9004 | 5/5 |
| flat | doc-1m | random | 0.7 | 5845 | 238628 | 0.3% | 9356 | 5/5 |
| piecetree | doc-1m | random | 0.4 | 3169 | 6658 | 0.6% | 9152 | 5/5 |
| flat | doc-1m | seek | 0.7 | 84 | 255 | 2.4% | 7844 | 5/5 |
| piecetree | doc-1m | seek | 0.4 | 10173 | 35175 | 1.3% | 6928 | 5/5 |
| flat | doc-1m | mixed | 0.7 | 5502 | 240381 | 0.1% | 9488 | 5/5 |
| piecetree | doc-1m | mixed | 0.4 | 2537 | 7914 | 0.3% | 8416 | 5/5 |
| flat | doc-100m | typing | 93.4 | 2949724 | 3380366 | 0.2% | 229792 | 5/5 |
| piecetree | doc-100m | typing | 40.2 | 447 | 9986 | 1.7% | 5908 | 5/5 |
| flat | doc-100m | seek | 90.6 | 237 | 838 | 1.4% | 139324 | 5/5 |
| piecetree | doc-100m | seek | 41.6 | 15393 | 41834 | 0.2% | 5432 | 5/5 |
| flat | doc-100m | mixed | 91.0 | 2866499 | 27108052 | 1.4% | 139352 | 5/5 |
| piecetree | doc-100m | mixed | 42.2 | 8471 | 40887 | 0.9% | 5808 | 5/5 |
| piecetree | doc-1g | typing | 388.5 | 593 | 10145 | 1.0% | 6384 | 5/5 |
| piecetree | doc-1g | seek | 407.3 | 14605 | 40728 | 0.4% | 6180 | 5/5 |
| piecetree | doc-1g | mixed | 398.9 | 8749 | 41163 | 0.5% | 6340 | 5/5 |

（中位数；P50 CV 为 5 次 P50 的总体标准差 / 均值。）

| 规则 | 判定 |
|---|---|
| R1 正确性 | 通过：17 组 × 5 次全部 `correct=1` |
| R2 内存 | 通过：`PASS: 15 doc-1g candidate rows within 65536 KiB` |
| R3 延迟上限 | 通过：候选在 100m / 1g 上的 P99 中位数最大 41.8 µs ≤ 1 ms；doc-100m open 中位数 40–42 ms ≤ 2000 ms |
| R4 收益复现 | 通过：doc-100m typing P50 2 949 724 → 447 ns，改善 > 99.9%，阈值 max(2 × 1.7%, 5%) = 5% |
| R5 已知代价 | seek P50 约 15 µs（flat 237 ns），在 R3 上限内 |

与调参种子 1 的结果（MKD-59 报告）一致：typing P50 437 → 447 ns，seek P50 13.9 → 15.4 µs，doc-1g 峰值 6.3 → 6.0–6.4 MiB。新出现的 mixed 轨迹在调参期从未运行，P99 41 µs，同样远低于上限。

## 门禁

`scripts/test.sh`、`scripts/test-windows.sh` 通过（本切片不改 `src/`）。

## 关卡②（独立测试专家）

通过，无 Blocker / Major。核对项：规则提交 `1143afb`（06:04:08）早于任何 s9001 文件（最早 06:04:09.97）与结果行；85 行覆盖规格要求的 17 组 × 5 次，种子全为 9001；独立重算的中位数与本报告逐格一致，自行套用 R1–R5 的结论同为采纳；`test.sh` 43/43、`test-windows.sh` PASS。

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| M1 | Minor | CONTEXT.md 写“已合入”时尚未合并 | 本切片随即合入 `develop` |
| M2 | Minor | 默认 `IMPLS=flat` 时 `--holdout` 静默跳过 doc-1g 与内存门禁 | 修复：`--holdout` 没有候选时报错退出 2（实测 `rc=2`，结果文件未改动） |
| M3 | Minor | 内存门禁按 commit 过滤、不按 experiment / seed，同一提交上跑常规与留出两次会合并计数 | 记录：不影响本次结论；以后在同一提交上两种模式都跑时，以行数核对为准 |

## 后续

- Rope（MKD-60）不启动；复核条件见 ADR-0006。
- 下一切片：MKD-56 MD-009 `TextBuffer::redo`。
