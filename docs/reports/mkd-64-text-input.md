# MKD-64 · 文本输入校验与只读范围副本

[工单](https://hackers7corsair.atlassian.net/browse/MKD-64) · [规格](../specs/mkd-64-text-input.md) · [计划](../plans/2026-12-14-mkd-64-text-input.md) · [使用和实现](../devlog/mkd-64-text-input.md)

## 关卡① 与开发过程

从 develop@4268012 继续已有规格，fe45abf → 16c568b。ADR-0007 要求旧文档不因新文件打开失败而丢失，因此即使校验后第二遍读取失败，也只丢弃未成功加载的候选缓冲区。低层 TextBuffer 仍可在失败时清空接收者。

| 阶段 | 提交 | 证据 |
| --- | --- | --- |
| L2 RED | a093084 | 6 项中 5 项失败，已有 read 副本合同通过 |
| L2 GREEN | 4aced5b | 6 项全过，host 43/43，中立检查通过 |
| 编辑器与 GUI RED | 1c8ba8b | 3 项 Editor 用例失败。GUI 109 步有 10 步失败，能重现尾部 NUL 被放行、旧选区和保存路径丢失 |
| 编辑器与 GUI GREEN | 7ae9c66 | 3 项全过。实测界面拒绝损坏的文件，旧路径保存 BOM 和混合换行后重开字节一致 |

## 验证证据

- `scripts/test.sh` 输出 `100% tests passed, 0 tests failed out of 43` 及 `neutrality check: PASS`。Linux 独立运行 `build/markdow-unit` 为 126 tests, 0 failed。
- `scripts/test-windows.sh` 使用 MinGW-w64 GCC 13-posix 与 Wine 9.0，`unit: 131 tests, 0 failed`。生成器指纹 e6420e8688052183，双实现四轨迹及故障注入通过。
- `scripts/test-gui.sh` 输出 `PASS: 109 steps, 0 failed`。Xvfb 上验证窗口消息和实际文件，不能替代 Windows 实机的 IME、DPI 及性能测试。
- 补充检查以 Python 严格 UTF-8 解码作对照。枚举 65,536 个双字节串，再用 random.Random(64) 生成 100,000 个长度 1–10 的字节串，合法性一致。其中 162,879 个不含 NUL 的样本，非法序列偏移与 Python 解码错误起点一致。
- 在 Linux 对 7ae9c66 复跑 Piece Tree 的 doc-1g-s1 typing 与 seek，正确性均为 1，峰值 RSS 6,504 / 6,104 KiB。两行通过 `scripts/check-memory-gate.sh` 的 65,536 KiB 限制。[原始记录](mkd-64-memory.tsv) 只用于内存核对，未测速度收益。另用 Editor 打开同一文件、末尾插入中文、撤销后恢复原大小及干净状态，峰值 RSS 4,352 KiB。

## 关卡②


独立测试专家对 4268012..7ae9c66 复跑三套门禁，host 43/43、中立检查通过、Wine 单测 131/131、GUI 自检 109/109。另在 Linux 6.8.0-111、i5-13400、GCC 13.3 环境执行 303 组边界探针、425,125 组无 NUL 字节差分与 ASan/UBSan 验证。32 MiB 虚拟内存限制下合成源读取 65,537 次，正确报告 NUL 的字节偏移 4,294,967,313。额外 Wine 界面脚本 35 步验证拒绝后重做、保存原路径、混合换行和被拒文件原样保留。两种后端在校验和加载阶段逐次注入失败均保持旧编辑状态。独立探针与日志临时目录为 /tmp/gate64.qiI0asTY，仓库内可持续复跑的证据以三套脚本和夹具为准。

架构师复核通过。复用现有 ByteSource 和严格校验器，额外工厂仅用于保护加载失败的旧状态，无新第三方依赖。借用缓冲区引用的生命周期已写入使用说明。次要建议是在常驻测试中补 65535 个 ASCII 字节加 F0 9F 98 的跨块截断例，独立探针已验证该输入。没有阻塞合入的问题。

## Jira 边界

- MKD-64 的接口、BOM 与 NUL 拒绝、拥有型读取合同、[字节源与故障注入](mkd-64-byte-source.md)及 [Piece Tree 内存门禁](mkd-58-selection.md) 均有证据。该票按接口语义与样例验收。
- MKD-16、MKD-50 保持进行中。打开期同步扫描，稳定字节源仍为前提。Windows 真实桌面、512 MiB 限制下的 2 GiB 实机工作流、外部改写保护、异步取消和快照仍须分别验收。下一步 MKD-44/55 文件版本与条件保存。
