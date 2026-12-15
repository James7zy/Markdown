# MKD-56 · 有界的只读字节快照

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-56) · [规格](../specs/mkd-56-snapshot-bytes.md) · [计划](../plans/2026-12-14-mkd-56-snapshot-bytes.md) · [调用和边界](../devlog/mkd-56-snapshot-bytes.md)

## 关卡①

从 dddde62 开始，f0faeec 固定快照的载荷上限、读取语义和释放条件。RED c891251 的五个用例失败，GREEN 2c4049f 实现只读字节源。首次中序遍历逐项扣除预算，超限前不分配载荷。第二次填充定长数组。二分定位后依次读过相交片段。原件只读引用与新增片段的副本均和当前树解耦，后台无需共享树的可变读取缓存。

## 研发自验

Ubuntu 24.04 x86-64、GCC 13、MinGW-w64 GCC 13-posix、Wine 9。日志见 /tmp/mkd56-bytes-{red,host,wine}.log 与 /tmp/mkd56-asan.log。窗口、安装器和真实 Windows 未运行。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 43
neutrality check: PASS
scripts/test-windows.sh
unit: 157 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
ASan + UBSan, leak detection
154 tests, 0 failed
```

- 覆盖空文档、只有 BOM、中文字节、emoji、CRLF 和所有起止组合。源读取失败向调用方返回 false。2 MiB 以上的真实临时底本在原件被截短并删除后逐字节通过。
- 种子 56，600 次随机替换，每 20 次保留视图，与独立字符串比较 30 份历史。另验大增量被删后仅复制两个有效字节、刚好等于预算和少一字节的结果不同。
- 以 /tmp/mkd56-fail.cpp 分别注入对象、索引、增量区三处分配失败，均返回 AllocationFailed，底本引用数、原文、容量与历史保留，重试成功。
- 以 /tmp/mkd56-big.cpp 在 64 MiB 虚拟内存限制内生成 1 GiB 只读逻辑源，按偏移重复 23 个小写字母。将原始区间 [65535,65542) 替换成 XYZ，末尾增加感叹号。捕获前已完成原始加载扫描，捕获期间底本调用增量为 0。撤销并清空原树，按 65,537 字节分块核对全部正文，最后释放快照并检查底本弱引用。结果见 /tmp/mkd56-big.log。

```text
index=393264 added=4 reads=0
PASS 1073741821 bytes and release
RSS 5008 KiB
```

上述预算只覆盖每份快照的索引和新增正文。对象、底本和分配器另计。合成源实验只验证此场景的可行性，正式 Windows 2 GiB / 512 MiB 与界面延迟待验。

## 关卡②

隔离工作树复跑四个轨迹及故障注入，Linux 43/43，单测 154/154，Wine 157/157。另用真实 16 MiB 与 1 GiB 稳定底本，在 Linux 和 Wine 上分别核对 16,777,216 和 1,073,741,824 字节。使用四个并发读取者，与 500 次编辑及重载交错，外部截短移除、重新加载、销毁和最后引用释放均通过。1 GiB 只读样本装载时读取 16,384 次，捕获新增读取 0 次，索引占 393,216 字节，记录到两次分配共 393,288 字节。预算少一字节拒绝。另验三处 bad_alloc、跨片段读取失败及重试。独立程序和日志位于 /tmp/mkd56-review.apdYQd，包括 probe.cpp、probe.log、probe-win-full.log、host.log 与 windows.log。

共享底本满足不可变且可并发定位读的前提时，快照绕开树的活动缓存。现有证据没有触发 [ADR-0006](../adr/0006-first-release-buffer-piece-tree.md) 的结构选型复核。快照捕获耗时与活跃片段数和新增字节数有关，大量碎片或大段粘贴会增加开销。尚未证明界面延迟、增量恢复时限或进程总预算。MKD-56 和 MKD-38 保持进行中，下一步接入版本与过期结果过滤。

S1 至 S4 独立验收与架构师审查通过，允许合入 2c4049f。复核读取边界、扣减式预算、两次只读遍历与共享底本最终释放。没有引入操作系统依赖。后台线程仍须持有自己的快照引用，捕获与活动树编辑不得并发。
