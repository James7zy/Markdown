# ADR-0006：首版 Buffer 选用 Piece Tree

- 状态：已接受（2026-12-12，架构师依事先冻结的规则裁定；用户授权“中间默认使用推荐答案”）
- 相关：[ADR-0003](0003-byte-source-and-absolute-memory-budget.md)、[ADR-0004](0004-first-release-requirements-and-acceptance.md)、规格 [mkd-58-selection](../specs/mkd-58-selection.md)、报告 [mkd-58-selection](../reports/mkd-58-selection.md)
- Jira：MKD-58（MD-007）；候选来自 MKD-59（MD-006）

## 背景

ADR-0003 要求打开 1 GiB 文档并跑完轨迹后峰值 RSS ≤ 64 MiB，与文件大小无关。参考实现 FlatBuffer 把整份文件读进内存（doc-1g 约 1.3 GB），不具备首版资格。Piece Tree 在调参种子 1 上通过了全部门禁；裁定规则 R1–R5 在运行留出种子 9001 之前已提交（`1143afb`）。

## 决策

1. 首版编辑器使用 `PieceTree`（`src/buffer/piece_tree.*`）作为唯一的 `TextBuffer` 实现。`FlatBuffer` 保留为差分测试的参考实现，不进入产品。
2. Rope（MD-005，MKD-60）不启动。
3. 留出复核（种子 9001，`1143afb`，Linux host i5-13400，每组 5 次）：
   - R1 正确性：17 组 × 5 次全部 `correct=1`；
   - R2 内存：`PASS: 15 doc-1g candidate rows within 65536 KiB`，峰值 6.0–6.4 MiB；
   - R3 延迟上限：doc-100m / doc-1g 上 typing、seek、mixed 的 P99 中位数最大 41.8 µs（上限 1 ms）；doc-100m 打开 40–42 ms（上限 2000 ms）；
   - R4 收益复现：doc-100m typing P50 从 2 949 724 ns 降到 447 ns，远超 max(2 × 1.7%, 5%)；
   - R5 已知代价：seek P50 约 15 µs，比 FlatBuffer（237 ns）慢约 65 倍，仍在 R3 上限内。

## 复核条件

以下任一情况出现时重新评估（必要时启动 Rope 或片内稀疏行索引）：

- MD-016 的 Windows 实机 GUI 基线显示滚动或跳行掉帧，且剖析指向 `line_start` / `line_of`；
- MD-008 后台建索引或多线程访问要求块缓存线程安全，而当前结构难以支持；
- Windows 实机（MD-054）数字与 Linux host 结论不一致到违反 R3。

## 后果

- 首版打开 1 GiB 文件约 0.4 s（同步换行统计），“打开到首屏与文件大小无关”由 MD-008 后台扫描完成。
- 读失败目前只返回零字节，报告与恢复属于 MD-021（见 MKD-59 报告 Minor-1b）。
- 以后若针对种子 9001 再调优候选，9001 转入回归集，下一次终验换新种子（research/constraints.md）。
