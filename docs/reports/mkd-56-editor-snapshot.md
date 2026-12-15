# MKD-56 · 编辑器版本与过期结果拒收

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-56) · [规格](../specs/mkd-56-editor-snapshot.md) · [计划](../plans/2026-12-14-mkd-56-editor-snapshot.md) · [调用说明](../devlog/mkd-56-editor-snapshot.md)

## 关卡①

以 ae37d39 为基础。00369cf 确定 V1 至 V5。RED 2839c54 有 4 个用例失败。GREEN afdace5 将快照接口提升到 TextBuffer，保留不支持的默认结果，产品使用 PieceTree。Editor 通过弱引用限制每个编辑器的一份活跃快照。成功编辑、撤销、重做、打开、新建或确认保存后推进代次。移动光标和失败操作不推进。

发布时检查读者身份、代次和调用者传入的磁盘文件版本，必须明确传入无路径或已核对的文件状态。原始文件仍可能在检查之后变化，元数据完全一致的改写仍可能漏检。调用方须使用打开和保存时记录的真实版本，路径文档不能传空。这里提供发布检查接口，尚无 GUI 后台任务调度或持久化。

## 研发自验

Ubuntu 24.04 x86-64、GCC 13、MinGW-w64 GCC 13-posix、Wine 9。脚本日志在 /tmp/mkd56-editor-red.log 和 /tmp/mkd56-final-{host,wine}.log，内存检查见 /tmp/mkd56-final-asan.log。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 43
neutrality check: PASS
scripts/test-windows.sh
unit: 162 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
ASan + UBSan
159 tests, 0 failed
```

在 Linux 和 Wine 上运行 /tmp/mkd56-editor-probe.cpp。无路径草稿循环 10,000 次，确认相同文字不能跨窗口复用，撤销回干净状态后拒收旧结果。另用 8 MiB 以上的真实文件，外部改写后拒绝发布。工作线程保留视图，主线程撤销和新建。工作线程读回全部原文和修改才释放，随后可重新捕获。日志见 /tmp/mkd56-final-probe.log。

## 测试隔离问题

首次并行运行两棵工作树的宿主测试时，研发 ASan 和独立 CTest 共用了固定文件与保存目录，导致目录被移动或清理。原始日志 /tmp/mkd56e-asan.log 及 /tmp/mkd56-editor-review.tHCWrF/host.log。独立复现表明两个保存测试进程共用根目录会互相干扰，两个独立 TMPDIR 下各 26 项通过。隔离后 ASan、完整宿主和独立复验通过。[MKD-81](https://hackers7corsair.atlassian.net/browse/MKD-81) 记录测试夹具缺陷。后续直接修复并行隔离，保留本次失败样本。

## 关卡②

独立审查首次阻塞 afdace5。V4 可通过公开的 const TextBuffer 调用低层 snapshot，绕过 Editor 的活跃快照限制。原程序插入十万字节后第一份成功、第二份返回 Busy，但只读入口仍能直接捕获两份，合计 300,000 字节。b649e0e 明确所有者边界，RED 23f3076 的接口检查失败。GREEN e6c1be6 要求持有可变缓冲区才可创建底层快照。只读入口仍可正常读字节。原反例现在因缺少可变访问权无法编译，日志 /tmp/mkd56-direct-negative.log。独立拥有的 PieceTree 仍允许多份显式预算快照。每个编辑器的单份限制只约束它发出的快照，不代表全局内存上限。

修订后 V1 至 V5 独立通过，架构师复核所有权与发布边界后同意合入 e6c1be6。Linux 43/43，单测 159/159，Wine 162/162。GCC 13 和 MinGW 13 均拒绝原旁路的两次调用。独立拥有的缓冲区在单份预算 100,024 字节下可保留两份各含 100,000 个新增字节的快照，少一字节拒绝。两窗口编辑同一份文件也不能互换快照。改写、截短、追加、同名替换、删除均拒收旧结果。另用 2,097,170 字节跨线程读取并观察底本最终释放。日志与程序见 /tmp/mkd56-editor-review.tHCWrF/rev2/ 的 host.log、windows.log、unit.log、direct-*.log、probe-*.log、owner-*.log。

未修改 GUI 与安装器，未重跑 GUI、安装与实机预算。MKD-56 保留与 MKD-57 联合重放的条件。共享底本和单读者限制均未触发 ADR-0006 的选型复核。后续 MKD-17 不能依赖每次编辑都捕获新快照，须保留增量日志。
