# MKD-17 · 本地草稿记录与重放

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-17) · [决策](../adr/0009-local-recovery-journal.md) · [规格](../specs/mkd-17-recovery-journal.md) · [计划](../plans/2026-12-14-mkd-17-recovery-journal.md) · [接入说明](../devlog/mkd-17-recovery-journal.md)

## 关卡① 与修复

通过 J1 至 J5 的设计审查。沿用 Editor 的修改代次与替换范围，重放复用 PieceTree 和只读快照。首次请求分块生成完整底本，再写增量。保留 UTF-8、BOM、行尾策略、原件身份和之前可验证的正文。文件提交由后续平台层实现。

| 版本 | 核对结果 |
| --- | --- |
| b07f2ee、d3ea854、0c09c6d | 规格与决策、首次五项失败、实现后五项通过。独立评审发现同线程回调编辑会让 YXA 变成 YYA，两者代次相同且重放报告完整，阻塞合入 |
| 7e50505、850fb9d、94aa213 | 增加 J6，原反例进入单测。六项中一项失败，固定身份并在每块写完和提交后核对代次，修复后六项通过 |

## 研发自测

Ubuntu 24.04.3 x86-64，i5-13400，GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9。最终代码日志以 /tmp/mkd17-2- 为前缀，后缀为 host.log、wine.log、asan.log、random.log、random-win.log 和 large.log。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
scripts/test-windows.sh
unit: 169 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

ASan、UBSan 和泄漏检查 166 项通过。种子 17 的主机与 Wine 探针各执行 80 份正文共 40,000 步，21,162 次增量，200 次模拟提交失败，37,451 次成功重放均与编辑器逐字节一致。

主机临时探针 /tmp/mkd17-large.cpp 用 64 MiB 虚拟内存上限生成 1 GiB 循环字母源，跨 64 KiB 边界把七个字节替换成 XYZ，再追加一个叹号。释放原件后按位置独立生成预期字节并全部核对。时间为单次观察，使用普通文件流，未测 Windows 写入或崩溃时间窗。

```text
checkpoint bytes=1073741907 maxwrite=65536 elapsed=2.20337
append bytes=49 extra_base_reads=0 elapsed=4.3412e-05
restore elapsed=2.16011
PASS full cmp 1073741821 bytes
rss=5504 KiB
```

## 关卡②

隔离树 /tmp/mkd17-gate.rHhh8K，初次反例见 callbacks.log，复验证据见 rev2- 开头的日志。独立复跑主机与 Wine 门禁。独立 1 GiB 样本在释放编辑器后核对 1,073,741,829 字节、文件头、换行、身份和引用释放。追加 57 字节，未读原件。覆盖 303 个截断位置、2,424 次单比特变化、路径与增量预算边界、53 种追加中断与提交失败、16 个重放读故障及 3,000 步双缓冲差分。原反例返回 reentrant edit rejected。另有 54 个回调期间编辑、撤销与切换场景，检查失败、可读前缀、重建与后续增量。

架构师核对完整变更。撤销使用逆向范围，身份变化或漏掉代次重建底本，正文与路径均分块。校验只用于发现意外损坏。回调及底本必须遵守同步与不可变约定。没有新增平台依赖。独立复验 J1 至 J6 通过，允许合入 94aa213。

## 未完成

MKD-17 保持进行中。下一步接入 Windows 用户目录、互斥、文件替换和追加，再接入窗口、恢复为未保存副本与清理流程。首次生成大底本可能阻塞输入。真实 Windows、五秒损失窗口、磁盘满、物理终止、快照耗尽和端到端恢复尚待实测。断电持久性未承诺。
