# MKD-56 切片报告：MD-009 TextBuffer 重做

- Jira：MKD-56（MD-009 redo 部分）· 规格 [docs/specs/mkd-56-redo.md](../specs/mkd-56-redo.md) · devlog [docs/devlog/mkd-56-redo.md](../devlog/mkd-56-redo.md)
- 提交：RED `10a2750` → GREEN `72e0d0d` → 基准 `bench(mkd-56)` → 文档（本提交）

## 结果

`TextBuffer::redo()` 与 `EditStatus::NothingToRedo` 落地，FlatBuffer 与 PieceTree 共用“换入记录”的撤销 / 重做模型。D1–D5 由 `tests/unit/test_redo.cpp`（对每个注册实现）与 `test_piece_tree.cpp`（差分 + 无复制）覆盖。

按 MKD-59 报告的约定，候选代码改动后跑了全量基准（`IMPLS=piecetree scripts/benchmark.sh`，种子 1，每组 5 次）：

| 数据集 | 轨迹 | a24fed2 P50 ns | 72e0d0d P50 ns | 变化 | P99 ns（72e0d0d） | 峰值 RSS KiB |
|---|---|---:|---:|---:|---:|---:|
| doc-1m | typing | 405 | 412 | +1.7% | 16419 | 10172 |
| doc-1m | random | 2943 | 3299 | +12.1% | 6334 | 9760 |
| doc-1m | seek | 8592 | 8642 | +0.6% | 35176 | 6956 |
| doc-100m | typing | 437 | 464 | +6.2% | 803 | 6240 |
| doc-100m | seek | 13944 | 13466 | −3.4% | 41538 | 5312 |
| doc-1g | typing | 586 | 625 | +6.7% | 1112 | 6292 |
| doc-1g | seek | 13770 | 13990 | +1.6% | 42958 | 6180 |

- 内存门禁：`PASS: 10 doc-1g candidate rows within 65536 KiB`。
- random +12%、typing +6% 超出噪声，原因是撤销后片段留在重做记录里，下一次编辑丢弃重做栈时要遍历这些子树计数。仍远低于 ADR-0006 R3 的 1 ms 上限；轨迹格式不含 redo，属于已知、可接受的代价。若以后成为热点，可在记录里缓存节点数。

## 门禁

`scripts/test.sh` 43/43（单测 82）、中立检查 PASS；`scripts/test-windows.sh` PASS（Wine 下 flat 与 piecetree 四类轨迹 PASS）。

## 已知缺口

- 编辑器层把连续输入合并为一步撤销：不在本切片（规格“不在范围”）。
