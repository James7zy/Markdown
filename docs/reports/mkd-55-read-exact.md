# MKD-55 · 读取失败阻止替换目标

[MKD-55](https://hackers7corsair.atlassian.net/browse/MKD-55) · [规格](../specs/mkd-55-read-exact.md) · [计划](../plans/2026-12-14-mkd-55-read-exact.md) · [使用说明与原理](../devlog/mkd-55-read-exact.md)

## 关卡① 与复现

从 develop@c8f5b13 开始，规格与计划 14bf6c5。依据 ADR-0003 §5 与 ADR-0007，按数据完整性阻塞处理，Jira 评论 10674。

原始 Linux 探针用 131072 个 x 建文档后把原件截为 ext，再用旧回调另存。目标即使有独立的预期版本，仍会变成 131072 个 NUL。复现输出 `error=0 bytes=131072 zeros=131072 preserved=0`。将回调改成 read_exact 后为 `error=2 bytes=3 zeros=0 preserved=1`，3 字节为原有目标 old。

## 开发与验证

- RED a11c59a，`build/markdow-unit read_exact` 为 `3 tests, 2 failed`。注入读取失败，旧回调把未完整读取的分块交给保存逻辑。独立运行窗口片段 `FAIL: 15 steps, 7 failed`，另存错误地覆盖 11 字节目标，写出 131073 字节，标题与保存点转移。
- 修复让 Piece Tree 在一次区间读取中记录任一块失败。窗口只消费完整的读取结果，不再依赖返回长度。聚焦单测 `3 tests, 0 failed`。Wine 自检片段 `PASS: 15 steps, 0 failed`，保留外部 ext 及原目标 destination，撤销和重做的修改状态正确。
- 额外 Linux 探针 /tmp/mkd55-random.cpp 使用 GCC 的 ASan 与 UBSan，固定种子 55，块大小 1、3、16、1024、65536。对 10000 组编辑及随机读取与独立字符串模型逐次核对，6373 次读取故障均报告失败且重试恢复，未发现越界或未定义行为。

研发自测 cb94522 的同一份源码通过下列门禁，在提交后还重跑了两端测试与窗口 15 步用例。

| 命令 | 实测 |
| --- | --- |
| `scripts/test.sh` | 100% tests passed, 0 tests failed out of 43，neutrality check: PASS |
| `scripts/test-windows.sh` | unit: 143 tests, 0 failed，指纹 e6420e8688052183，双实现四轨迹与故障注入均通过 |
| `scripts/test-gui.sh` | PASS: 123 steps, 0 failed，包含 100 MiB 文件读写及源截短用例 |
| `scripts/check-memory-gate.sh docs/reports/mkd-55-memory.tsv cb94522` | PASS: 2 doc-1g candidate rows within 65536 KiB |

[内存原始行](mkd-55-memory.tsv) 来自 Linux doc-1g-s1 的 Piece Tree typing、seek 各 1 次，正确性列均为 1。峰值 RSS 分别为 6516 和 6104 KiB。只用于核对绝对内存上限，不作延迟比较。

## 关卡②

独立测试在 Ubuntu 24.04.3、Linux x86-64、GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9.0 和 Xvfb 上复跑。Linux 43/43、中立检查通过、单测 140/140，Wine 143/143，窗口 123/123。两端分别执行 43862 组范围与极限偏移检查。同一块被切分后局部失败、连续失败、非零起点重试、写完首块后真实截短原件均验证通过，分别检查已有目标、缺失目标和原路径。对 RED 版本加验能重现错误成功，写出 2097224 字节中有 1048648 个 NUL。本地日志、临时探针和截图记录在 /tmp/gate55read.qS5pIX，回归用例已纳入仓库。

关卡②独立评审 R1–R4 均通过，Linux ASan/UBSan 加验通过。架构师对 c8f5b13..cb94522 复核通过。沿用 TextBuffer 接口与原有保存回调，错误状态限于每次读取，无新外部依赖。

## 已知边界

本次只保护读取明确失败时的保存。不完整的源仍会影响显示和导航；如果源内容变化后仍可读，读取完整也不能证明内容属于打开时的版本。保存前尚未在窗口接入 MKD-44 的预期版本。下一步稳定底本、绑定版本并处理冲突。真实 Windows 11、NTFS 和 512 MiB 限制下 2 GiB 全链路仍需验收。MKD-55、MKD-50 保持进行中。
