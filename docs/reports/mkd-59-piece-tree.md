# MKD-59 切片报告：MD-006 Piece Tree 候选

- Jira：MKD-59（MD-006）· 规格 [docs/specs/mkd-59-piece-tree.md](../specs/mkd-59-piece-tree.md) · devlog [docs/devlog/mkd-59-piece-tree.md](../devlog/mkd-59-piece-tree.md)
- 提交：RED `d2b1922` → GREEN `a24fed2` → 全量基准 `7faf8e6` → 关卡② RED `50e1b53` → 修复 `94774bc` → 文档（本提交）

## 结果

`PieceTree`（`src/buffer/piece_tree.*`，L2 中立）注册为 `piecetree`，通过全部正确性门禁与两层内存门禁。全量基准（`IMPLS="flat piecetree" scripts/benchmark.sh`，代码 `a24fed2`，每组 5 次，Linux host i5-13400，中位数）：

| 实现 | 数据集 | 轨迹 | 缓存 | open_ms | P50 ns | P99 ns | P50 CV | 峰值 RSS KiB | 正确 |
|---|---|---|---|---:|---:|---:|---:|---:|---|
| flat | doc-1m | typing | warm | 0.7 | 6806 | 9365 | 0.2% | 9560 | 5/5 |
| piecetree | doc-1m | typing | warm | 0.4 | 405 | 16515 | 0.3% | 9092 | 5/5 |
| flat | doc-1m | random | warm | 0.7 | 5817 | 218593 | 0.3% | 9324 | 5/5 |
| piecetree | doc-1m | random | warm | 0.4 | 2943 | 5904 | 0.2% | 9096 | 5/5 |
| flat | doc-1m | seek | warm | 0.7 | 83 | 269 | 1.9% | 7924 | 5/5 |
| piecetree | doc-1m | seek | warm | 0.4 | 8592 | 34909 | 2.0% | 6948 | 5/5 |
| flat | doc-100m | typing | warm | 92.4 | 2963676 | 3482685 | 0.2% | 229876 | 5/5 |
| piecetree | doc-100m | typing | warm | 43.6 | 437 | 784 | 1.3% | 5904 | 5/5 |
| flat | doc-100m | seek | warm | 93.3 | 246 | 839 | 3.0% | 139276 | 5/5 |
| piecetree | doc-100m | seek | warm | 43.3 | 13944 | 42335 | 2.1% | 5308 | 5/5 |
| flat | doc-100m | seek | cold | 766.7 | 239 | 836 | 1.9% | 139352 | 5/5 |
| piecetree | doc-100m | seek | cold | 563.4 | 12283 | 40453 | 2.9% | 5312 | 5/5 |
| piecetree | doc-1g | typing | warm | 403.3 | 586 | 1264 | 0.7% | 6516 | 5/5 |
| piecetree | doc-1g | seek | warm | 411.5 | 13770 | 42517 | 0.5% | 6256 | 5/5 |

- **内存门禁**：`check-memory-gate.sh` 输出 `PASS: 10 doc-1g candidate rows within 65536 KiB`，峰值约 6.3 MiB（上限 64 MiB）；FlatBuffer 在 doc-1g 上约 1.31 GB。
- **编辑**：100 MiB typing P50 从 2.96 ms 降到 437 ns；1 GiB 上 586 ns。
- **定位**：seek 比 FlatBuffer 慢约 56 倍（P50 约 14 µs）。原因是行内定位要扫描一个最多 64 KiB 的片段。仍比 16 ms 帧预算小三个数量级；是否需要片内稀疏索引留给 MD-007 / MD-008 依据 GUI 实测判断。
- **打开**：1 GiB 热缓存约 0.4 s（同步扫描一遍统计换行）；ADR-0004 的“打开到首屏 ≤ 500 ms 与文件大小无关”需要 MD-008 的后台扫描。

## 门禁

`scripts/test.sh` 43/43（单测 77）、中立检查 PASS；`scripts/test-windows.sh` 单测 82/82，Wine 下 flat 与 piecetree 四类轨迹 PASS。

## 关卡②（独立测试专家）

P1–P7 全部通过。独立差分模糊测试：块大小 1、2、3、7、4096，含 CRLF、孤立 `\r`、4 字节 UTF-8、全删、空文档、越界查询；ASan/UBSan 下 30 万步、-O2 下 450 万步，**0 次分歧**；节点计数与实际存活节点一致。变异 A（加载时把块复制进 add 缓冲区）被元数据门禁抓到。treap 最大深度：20 万次单字符插入后 44，1M 块后 54，无退化。

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| 1 | Minor | 一次读取失败会把零字节写进块缓存并一直沿用，之后换行计数永久错误 | RED `50e1b53` 复现；修复：失败时不缓存该块，下次重新读取 |
| 2 | Minor | 元数据门禁依赖自报的 `resident_bytes`；隐藏复制（变异 B）只会被 doc-1g 峰值 RSS 门禁抓到 | 记录：**候选代码每次改动都必须跑全量基准的 RSS 门禁**（MD-007 选型与以后的调优照此执行） |
| 3 | Minor | `test-windows.sh` 的 CLI 检查只覆盖 flat | 改为覆盖全部实现 |
| 4 | Minor | `resident_bytes` 未计 malloc 开销（约少 10%）；块缓存在 const 方法中可变，非线程安全 | 记录：MD-008 引入后台扫描时须处理并发访问 |

复验（HEAD `94774bc`）：test.sh 43/43、test-windows.sh 单测 82/82 且 Wine 下 flat 与 piecetree 均 PASS；Minor-1 复现用例结果正确；-O2 重跑模糊测试 105 万步 0 分歧，最大深度 44。复验又发现：

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| 1b | Minor | `split` 内部某次读取失败时，仍按零字节统计换行，本次编辑的换行计数出错（内容正确），直到撤销该编辑 | 记录，归入 MD-021：读取失败需要向上报告，由编辑操作返回错误，而不是静默补零。首版前提是 ADR-0003 §5 的“打开期间源文件不变、可读” |

## 架构师评审

通过。`piece_tree.cpp` 不含 OS 头文件；ADR-0003 的“源文件不复制、元数据与文件大小无关”由 RSS 实测证明。修复提交只改读失败分支，不影响基准热路径，因此不重跑全量基准。

## 已知缺口

- 读取失败只返回零字节，不向上报告；外部修改检测与报错属于 MD-021。
- 选型裁定（留出种子 9001 复核、ADR）属于 MKD-58 MD-007，下一切片。
