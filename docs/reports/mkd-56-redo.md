# MKD-56 切片报告：MD-009 TextBuffer 重做

- Jira：MKD-56（MD-009 redo 部分）· 规格 [docs/specs/mkd-56-redo.md](../specs/mkd-56-redo.md) · devlog [docs/devlog/mkd-56-redo.md](../devlog/mkd-56-redo.md)
- 提交：RED `b817706` → GREEN `c33f6f0` → 基准 `54054fc` → 文档
- 说明：合入前为跟上 `develop`（ADR-0005 文档提交）做了 rebase。基准行与测试专家复核引用的是 rebase 前的哈希：GREEN `72e0d0d`、RED `10a2750`；`git diff 72e0d0d c33f6f0 -- src tests benchmarks` 为空，代码完全相同。

## 结果

`TextBuffer::redo()` 与 `EditStatus::NothingToRedo` 落地，FlatBuffer 与 PieceTree 共用“换入记录”的撤销 / 重做模型。D1–D5 由 `tests/unit/test_redo.cpp`（对每个注册实现）与 `test_piece_tree.cpp`（差分 + 无复制）覆盖。

按 MKD-59 报告的约定，候选代码改动后跑了全量基准（`IMPLS=piecetree scripts/benchmark.sh`，种子 1，每组 5 次；下表为热缓存中位数，冷缓存行单列在表后）：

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
- 冷缓存：doc-100m seek P50 12283 → 13828 ns（+12.6%），doc-1m typing 404 → 413 ns。
- random +12%、typing +6%、冷 seek +12.6% 超出噪声，原因未定位。可能的因素：撤销后片段留在重做记录里，丢弃时才释放（旧实现撤销时同样要遍历计数，工作量是挪了位置而不是新增）；`replace` 先建插入节点再切分，改变了节点创建顺序，从而改变 treap 形状。所有数字仍远低于 ADR-0006 R3 的 1 ms 上限，记为已知、可接受的代价；若以后成为热点再剖析。
- 峰值 RSS 在 typing 上上升（doc-1m 9092 → 10172 KiB，doc-100m 5904 → 6240 KiB）：全部撤销后，被撤下的节点按规格留在重做记录里，直到下一次编辑或加载才释放。测试专家的复现：2 万次插入后全部撤销，常驻 3.31 MB（旧实现 1.09 MB）。doc-1g 峰值仍约 6.2 MiB，门禁通过。

## 关卡②（独立测试专家）

通过，无 Blocker / Major。独立差分模糊测试（块大小 1、2、3、7、4096，对 FlatBuffer 与按快照实现的模型）：-O2 下 750 万步、ASan/UBSan 下 60 万步，0 次分歧；去掉 `drop_redo()` 的变异在第 24 步被抓到。4 MiB 删除 → 撤销 → 重做 → 撤销循环 1000 次，常驻增长 ≤ 48 B，节点计数始终等于实际存活节点。三条 Minor（报告未注明热缓存、未报 RSS 上升、random 变慢的原因属推测）已在本报告修正。

## 门禁

`scripts/test.sh` 43/43（单测 82）、中立检查 PASS；`scripts/test-windows.sh` PASS（Wine 下 flat 与 piecetree 四类轨迹 PASS）。

## 已知缺口

- 编辑器层把连续输入合并为一步撤销：不在本切片（规格“不在范围”）。
