# MKD-81 · 并行文件测试隔离

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-81) · [规格](../specs/mkd-81-unit-isolation.md) · [计划](../plans/2026-12-14-mkd-81-unit-isolation.md) · [操作说明](../devlog/mkd-81-unit-isolation.md)

## 关卡① 与反例

[MKD-56](mkd-56-editor-snapshot.md) 在两个工作树并行跑测试时出现目录消失。旧版 7709fbe 的保存用例共享同一临时父目录时，两个进程各执行 26 项，独立观察到 9 和 30 个失败断言。分开目录后均通过。固定路径会导致测试互相删除文件，还可能污染预先存在的同名样本。产品代码未改动。

| 阶段 | 核查结果 |
| --- | --- |
| 72b87e9、RED 2dd85ce | 在合成临时目录预置同名文件和目录，旧测试覆盖 markdow-unit-match，留下多余的保存目录 |
| 5e287b9 | 进程通过原子创建取得独有目录，正常返回显式检查清理。MinGW 对超过 MAX_PATH 的递归删除会遗漏中文目录，改为释放读者后自底向上删除已知路径。保存反例通过，但并行门禁复现轨迹文件冲突 |
| 0914017、RED bde7131 | 让两个进程也共用合成工作目录。即使进程均报告成功，预置的 trace_det_a.trace 和 trace_golden.trace 也消失 |
| e8151f5 | 使用各自的绝对轨迹路径。T1 至 T3 通过。独立追加中文 TEMP 时，Wine 窄字符流对中文路径无法正确读写，原有七项轨迹中四项失败 |
| f305e50、RED b3aff2d、GREEN 781f894 | 增加 T4。测试进程把自己的工作目录切换到独占目录。轨迹沿用原有相对文件名，退出前恢复。原始生成器、轨迹、黄金哈希及保存要求保持不变 |

## 研发自验

Ubuntu 24.04 x86-64、GCC 13、MinGW-w64 GCC 13、Wine 9。研发日志 /tmp/mkd81-last-{host,wine,repeat,replay}.log、/tmp/mkd81-{ascii,cjk}-green.log。首次尝试并行辅助脚本时常规 Wine 前缀中 cmd 缺少 zlib1.dll，改用既有独立打包前缀执行。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
scripts/test-windows.sh
unit: 163 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

Linux 连续三轮并行各两份 160 项全过。原有反例在共享和分开父目录下共四次 26 项全过。Wine 在 ASCII、中文两种临时目录中各执行两份 163 项。观察到两个目录同时存在。原始预置文件和目录均保留，正常退出后没有新增残留。

## 关卡②

隔离树证据在 /tmp/mkd81-review.bFQDOM。baseline/collision.log 对照旧版保存冲突，trace-proof.log 记录工作目录失去五个预置文件，rev2/cjk.log 复现新增绝对路径的字符集问题。最终复跑证据见 rev3/ 下的 host.log、win.log、parallel-ascii.log、parallel-cjk.log、trace-check.log、cleanup.log、fixed.log 和 collision.log。

独立复验 T1 至 T4 和架构师审查通过，允许合入 781f894。两类父目录分别实测两份 Linux 160/160 与两份 Wine 163/163。12 个临时文件与 5 个轨迹文件内容、权限、inode 和修改时间均不变。强制两个进程使用相同初始编号 8，预置的只读目录内容保留，两份测试分别取得 9 和 10。注入权限导致清理失败，报告 Permission denied，退出码 1。仅观察到自己目录的清理。原生 Windows、GUI、安装和性能未复跑。异常终止和权限阻止清理时仍可能残留独占目录。

## 五片复盘

本轮覆盖 0.1.1 交接、历史容量释放、字节快照、编辑器版本、并行测试隔离。版本资源没有更新和文件头移位属于交付缺陷。编辑器快照曾能绕过单读者预算。共享临时路径和轨迹文件引起的失败来自测试本身。Wine 的私有提交字段及峰值行为还需真实 Windows 佐证。

按 [MKD-33](https://hackers7corsair.atlassian.net/browse/MKD-33) 整理[真实评审样本](../../tests/agent-eval/mkd-81-fixtures.md)。可检验的假设是检查外部文件状态能减少仅凭进程返回码判断成功的误报。当前已有真实缺陷与修复对照，尚未用同模型、同预算和独立留出集进行正式评估。没有据此修改研发协议、工具规则或评分标准。
