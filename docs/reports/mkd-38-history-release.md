# MKD-38 · 文档历史回收与容量核对

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-38) · [规格](../specs/mkd-38-history-release.md) · [计划](../plans/2026-12-14-mkd-38-history-release.md) · [使用与原理](../devlog/mkd-38-history-release.md)

## 关卡① 和对照条件

从 5c175c0 开始，b5c0262 固定 R1 至 R4。RED 6d3dc7c 有三个测试失败，原有 resident_bytes() 已能观察到重置后残留的历史容量。GREEN 5aeda9e 为编辑记录和底层缓冲区各自提供只读分项统计，并在文档重置时释放容量。候选文档的原子切换边界不变。

在 Release 模式以默认块大小的 PieceTree 从空文档开始，逐次插入单字节 x 共十万次，再撤销十万次，确认重做、撤销各一步可用，然后新建文档。两次采样的旧树与新树均使用相同口径。旧版重置前后分别为 13,614,351 与 6,291,486 字节。新版本 Linux 与 Wine 的四组容器容量均相同，以下单位为字节。

| 阶段 | 节点 | 增量 | 缓存 | 树撤销 | 树重做 | 树总计 | 编辑器撤销 | 编辑器重做 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 初始 | 0 | 15 | 15 | 0 | 0 | 30 | 0 | 0 |
| 插入 | 7200000 | 122880 | 15 | 3145728 | 0 | 10468623 | 4194304 | 0 |
| 撤销 | 7200000 | 122880 | 15 | 3145728 | 3145728 | 13614351 | 4194304 | 4194304 |
| 新建 | 0 | 15 | 15 | 0 | 0 | 30 | 0 | 0 |

空字符串的两个 15 包含内联容量。树总计含历史记录持有的节点。原件未映射到内存。两组栈只统计容器容量。工程单测同时核对失败后内容、撤销链、容量与旧底本弱引用。分配器是否归还页面由操作系统和分配器决定。

## 归属与边界

| 所有者 | 共享与释放 |
| --- | --- |
| 平台和 ByteSource | 稳定底本小于等于 1 MiB 可在内存，大文件用临时文件，随最后一个共享引用释放。当前无映射，树的统计不重复计入 |
| PieceTree | 节点含行索引。追加区和单块读取缓存由树持有，默认块 64 KiB。撤销与重做转移子树所有权，放弃重做释放其节点。增量字节在会话结束前可保留 |
| Editor | 两组变更记录与缓冲区历史对应。失败打开保留旧状态，新建或成功切换时释放容量 |
| 后续任务 | MKD-56 快照须另计自身开销和被延长生命周期的底本。解析树、布局和字形缓存归各模块，后续另验 |

## 进程采样及回归

Ubuntu 24.04 x86-64，GCC 13，MinGW-w64 GCC 13-posix，Wine 9。仅测单一无窗口进程。Linux 读取 /proc/self/status，父进程 getrusage 子进程峰值为 26,460 KiB。Windows 程序用 GetProcessMemoryInfo，每阶段采一次。下表单位为 KiB。

| 阶段 | Linux RSS | Linux VmHWM | Wine WorkingSetSize | Wine PeakWorkingSetSize |
| --- | ---: | ---: | ---: | ---: |
| 初始 | 3500 | 3500 | 8708 | 8708 |
| 插入 | 16956 | 16956 | 22232 | 22232 |
| 撤销 | 22560 | 26460 | 27792 | 27792 |
| 新建 | 11616 | 26460 | 9892 | 27576 |

Wine 的 PrivateUsage 全部为 0，峰值工作集还出现下降。仅保留原始观察，无法用作真实 Windows 预算证据。辅助采样见 /tmp/mkd38-baseline.cpp、/tmp/mkd38-metrics.cpp、/tmp/mkd38-linux.csv、/tmp/mkd38-windows.csv。本地复核脚本 /tmp/mkd38-metrics-check.py 比较四个阶段的八项容量和分项加总。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 43
neutrality check: PASS
scripts/test-windows.sh
unit: 152 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

研发日志见 /tmp/mkd38-red.log、/tmp/mkd38-host.log、/tmp/mkd38-wine.log。本片未改窗口和打包路径，未重跑 GUI 与安装器。

## 关卡②

独立环境为 Linux 6.8.0-111 x86-64、i5-13400、GCC 13.3 和 MinGW-w64 GCC 13、Wine 9。复跑上述脚本结果相同，另以原版和修改版分别进行 10 万次样本对照。实际底本从 70,011 字节开始，插入十万次、全部撤销、重做三万次，注入非法文本和读取错误。两次打开失败均保留本地 100,011 字节和两层历史。成功打开 12 字节新文档后树容量为 102 字节，四个历史栈均为 0，与直接打开相同。独立程序使用既有平台采样接口，Wine 下该接口在 PrivateUsage 为零时回退读取 PagefileUsage，与上表直接读取的原始字段分开。证据在 /tmp/mkd38-review.DyKl3c 的 host.log、windows.log、probe.cpp、probe.log 和 run.sh。

架构师复核两处重置的调用路径，原有统计公式保持不变，分项从容器及节点实际状态取得。新建或成功切换才释放旧文档的记录。没有引入平台头、额外依赖或全局管理器。当前未限制单一活跃文档内持续累积的增量和编辑记录，保留完整撤销语义。MKD-38 保持进行中，下一步会同 MKD-56 验证可读快照的有界开销、显式失败和最终释放。真实 Windows 与 2 GiB / 512 MiB 待验。

独立检查还覆写测试进程的 C++ new/delete 计数。全撤销后活动分配 100,007 个共 22,003,177 字节，新建后降到 2 个共 232 字节，与新实例一致。日志见同目录 allocation.log。独立进程外峰值 RSS 26,196 KiB。峰值按各自单次运行记录。

R1 至 R4 通过，允许合入 5aeda9e。独立回放 6d3dc7c 有三项失败。额外在宿主与 Wine 上对 FlatBuffer 和 PieceTree 分别注入 drop-edit:10 和 line-off:1，8 次均返回预期偏差，见 faults.log。未改变 MD-007 选型或门禁阈值。
