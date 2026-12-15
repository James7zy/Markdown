# MKD-17 · Windows 本地草稿存储

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-17) · [ADR-0009](../adr/0009-local-recovery-journal.md) · [规格](../specs/mkd-17-recovery-store.md) · [计划](../plans/2026-12-14-mkd-17-recovery-store.md) · [使用说明](../devlog/mkd-17-recovery-store.md)

## 关卡① 与交付范围

按 ADR-0009 接入 Windows 本地文件。仅 L1 与测试使用系统接口，L3 继续通过同步回调提交。每个会话持有独占句柄。不创建后台服务，不改用户原件。Windows 使用已知文件夹，测试注入独立根目录。应用窗口尚未开始写草稿。

| 版本 | 结果 |
| --- | --- |
| 251b453、d9ead8b、5ff7f9a、305f56f | 首次四项失败，接入后四项通过。解包版 Wine 缺少 zlib1.dll 搜索路径，默认前缀退出 53，独立前缀通过。补齐 WINEPATH，命令行基准程序仍只导入 ADVAPI32、KERNEL32、msvcrt |
| 0f5d273、126bdb6、5d6882d | 首轮独立评审发现大小写异名文件误删、临时文件清理受阻后无法重试。六项中两项失败。改用目录项实际名称，重试只移除本会话版本未变的临时记录 |
| c198296、aa57e3c、b925cdf | 首轮另有提交后冲突。系统成功改名、外部立即换入别的文件，确认失败后代码采纳了外部身份，下一次重试和清理都会损坏外部数据。七项中一项失败。仅记住己方写出的版本，复跑七项通过 |

## 研发自验

Ubuntu 24.04.3 x86-64、i5-13400、GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9。以下为最终代码日志摘录，见 /tmp/mkdstore-3-{host,wine,crash,large}.log。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
scripts/test-windows.sh
unit: 176 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

临时探针 /tmp/mkdstore-crash.cpp 由父进程等待子进程在目标阶段写出就绪标识。父进程先验证认领返回 Busy，再调用 TerminateProcess，等待子进程退出并重新认领。六次均能认领和清理，恢复结果按实际正文逐字节核对。

| 强制终止时刻 | 读取的字节数 | 恢复结果 |
| --- | ---: | --- |
| 首个底本只有头部 | 72 | 拒绝损坏记录 |
| 追加乙时只写完头部 | 123 | 甲，报告尾部截断 |
| 写入甲乙丙的新底本头部 | 134 | 保留已提交的甲乙 |
| 追加乙完成 | 134 | 甲乙 |
| 首个底本完整，尚未改名 | 83 | 从暂存文件读回甲 |
| 完整替换结束 | 89 | 甲乙丙 |

1 GiB 样本沿用[上一片](mkd-17-recovery-journal.md)的生成方法。/tmp/mkdstore-large.cpp 使用真实 Windows 文件接口写入、释放锁、认领、固定字节、删除草稿，再从独立底本重放。落盘 1,073,741,956 字节，单字节追加 49 字节，未重读原件。下面的耗时只用于说明 Wine 上的阻塞风险，不能推断真实 Windows 性能。复制稳定底本还需额外接近一份日志的临时空间。

```text
checkpoint bytes=1073741907 maxwrite=65536 elapsed=2.45887
append bytes=49 extra_base_reads=0 elapsed=0.0005867
on-disk=1073741956 stable_copy_seconds=15.6218
restore elapsed=2.45513
PASS full cmp 1073741821 bytes
```

## 关卡②

首轮证据在 /tmp/mkd17-store-gate.VuWdES，复验在 /tmp/mkd17-store-gate2.0QSK57。两个隔离树分别运行主机与 Wine 门禁。在对应临时目录运行 bash run.sh 后接 negative、fault、external、crash 或复验新增的 matrix。用临时对象替换写入、关闭和改名调用，模拟短写、磁盘已满错误码、关闭失败以及成功改名后立刻发生的真实外部替换。另起子进程实测正常退出和四次强制终止，核对实际文件和完整前缀。

复验确认异名文件仍为 other，释放读者后两次完整替换都成功。外部替换后清理和重试都返回失败，文件仍为 EXTERNAL。32 个不同活跃标识、仅修改时间变化、相同长度和时间的身份替换、清理受阻后临时文件被换掉、长中文路径以及含零字节的原始数据都通过。零字节测试仅验证平台写入，编辑器仍拒绝此类正文。

独立测试与架构师整片评审均通过 S1 至 S7，允许合入 b925cdf。确认 L1 未依赖编辑器，回调适配与独占句柄足够，未引入新框架。复验的 reparse 程序只注入了重解析属性，真实 NTFS 重解析点仍待实机检查。

## 后续

MKD-17 继续进行。尚缺恢复副本的编辑与窗口接入、手动保存和放弃后的用户交互、保存过程中终止、整机磁盘满、Windows 11 实机与正常写入时的五秒目标。文件身份、大小与时间检查无法覆盖元数据完全相同的原位改写，也无法提供跨进程原子比较交换。断电持久性不在承诺内。
