# MKD-17 · 已确认草稿恢复为未保存副本

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-17) · [ADR-0009](../adr/0009-local-recovery-journal.md) · [规格](../specs/mkd-17-recovered-copy.md) · [计划](../plans/2026-12-15-mkd-17-recovered-copy.md) · [接入说明](../devlog/mkd-17-recovered-copy.md)

## 关卡①

在编辑器核心实现恢复入口。9b9f554 确定 R1 至 R4，1895fdf 增加三项会失败的回归测试，63b8097 实现后全部通过。普通打开和恢复复用候选缓冲区，恢复成功才切换正文，采用记录中的签名与换行策略，分配新的未保存版本。原始路径和磁盘版本不参与此操作。没有修改 Windows 窗口或打包脚本。

## 研发自测

Ubuntu 24.04.3 x86-64、GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9。最终版本在环境重启后重新验证，日志位于 ~/.cache/mkd17-copy-gate.REvsVC/ 的 self-host.log、self-win.log 和 asan.log。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
scripts/test-windows.sh
unit: 180 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

首轮 63b8097 的临时随机探针使用种子 17，主机和 Wine 各运行 40,000 步，含 200 次模拟提交失败。每端 37,451 次有效重放分别交给 FlatBuffer 和 PieceTree。逐次核对正文、签名、换行、代次、历史清空以及编辑后撤销、保存、重做、再撤销的状态。

同一首轮的大文件探针沿用[日志切片](mkd-17-recovery-journal.md)的 1 GiB 合成输入，主机限制虚拟内存为 64 MiB。释放原件，重放后交给编辑器，释放恢复结果，在副本插入一个汉字并撤销。逐字节核对 1,073,741,821 字节通过。峰值 RSS 为 5,376 KiB。这一测量使用测试专属的静态日志文件，不包括 Windows 稳定副本复制或界面开销。

最终版本 ASan、UBSan 与泄漏检查 170 项全部通过。普通打开失败仍提供原有错误原因。恢复失败保留编辑状态。旧快照继续按原规则占用读者名额，但不能再向新文档发布结果。

## 关卡②

环境同上，CPU 为 i5-13400。首轮 63b8097 临时证据目录 /tmp/mkd17-copy-gate.rdY6dn 在环境重启后已清空。下面保留当时的独立测试结果，最终版本另行复验。

主机与 Wine 各验证 936 份副本，覆盖跨 64 KiB 的 UTF-8、签名与开头的 U+FEFF、两种换行策略、末条增量各处截断及逐字节翻转一位、再写底本和增量以及编辑分支。另各有 26 个失败情形，覆盖原会话已保存和未保存两种状态，包括校验与建树阶段各三个分块读失败。

首轮额外发现恢复时分配异常可越过窗口边界。b86c1db 补充 R3，67f6359 四项中一项失败，140b964 捕获恢复时的 std::bad_alloc，四项均通过。普通打开行为不变。

最终独立复验在 ~/.cache/mkd17-copy-gate.REvsVC，文件名以 independent- 开头。主机 44/44、中立检查通过、单测 170/170、Wine 180/180。使用 independent-fault.sh 对照 67f6359 与 140b964，分别在已保存和未保存会话中对候选工厂、读块和树节点共六个分配点注入失败。旧版 12 次异常均越过恢复接口，新版 12 次均返回失败，旧状态保留，重试成功。

独立探针 independent-prefix.sh 的 444 项检查通过，涵盖四种签名与换行组合，每组含两条完整记录、54 个截断点和 55 个单字节翻转。架构师复核 R1 至 R4 和分配失败补充项。成功装载前不替换缓冲区，无新增平台依赖或写入入口。关卡②通过，允许合入 140b964。

## 剩余范围

MKD-17 保持进行中。恢复入口要求调用方事先核对日志来源与有效尾部，并征得用户同意。尚未接入应用窗口、原件冲突决策或自动清理。稳定读取大日志的时空成本、终止进程后的五秒目标、实际磁盘满与 Windows 实机验收仍待处理。当前 0.1.1 包没有恢复入口。
