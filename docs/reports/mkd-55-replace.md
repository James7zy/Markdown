# MKD-55 · 普通替换内核验收

[任务](https://hackers7corsair.atlassian.net/browse/MKD-55) · [决策](../adr/0012-replace-transaction.md) · [验收条件](../specs/mkd-55-replace.md) · [计划](../plans/2026-12-15-mkd-55-replace.md) · [调用](../devlog/mkd-55-replace.md)

2026-12-15，基于 91195e0。e90f4fa 通过关卡①，54050fc 记录初次失败，ad14ba7 接入后台替换，1ec662a 记录关卡②反例，ecb6a95 加入分配故障进程，6ba353a 修复请求提交。开发与独立复验均在 Ubuntu 24.04.3 x86-64、i5-13400、GCC 13.3、MinGW GCC 13-posix、Wine 9.0 下执行，分开工作树和 Wine 前缀。

## 复跑与结果

```bash
scripts/test.sh
build/markdow-unit literal_replace
build/markdow-replace-allocation
scripts/test-windows.sh
```

```text
7 tests, 7 failed
9 tests, 0 failed
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 217 tests, 0 failed
allocation phase=0 rejected=3
allocation phase=1 rejected=3
allocation phase=2 rejected=3
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

第一行为空桩，其余为修复后。宿主 ASan 和 UBSan 替换专项 9/9。单测含 seed 5517 的 240 次独立串对照，核对完整内容、换行位置、穿插编辑及历史恢复。另验读入暂停后取消、候选最后一块读取失败、快照来源及代次失效。恢复日志逐次重放替换、撤销与重做。

## 关卡②反例与独立复验

ad14ba7 在查询复制、替换规范化和封装命令时，三次注入的 bad_alloc 会越过布尔接口。ecb6a95 的专用进程在请求、取快照、发布三个阶段分别对前 6 次分配位置尝试注入，初次报告如下。

```text
bad_alloc escaped phase=0 allocation=1
bad_alloc escaped phase=0 allocation=2
bad_alloc escaped phase=0 allocation=3
FAIL: replacement allocation faults
```

6ba353a 在取消旧任务后捕获请求构造失败。专用进程三个阶段各实际拒绝 3 次，均保留原文、选区、版本、脏标志和历史，并成功重试。独立进程复验最初反例，另在旧替换已就绪且有撤销、重做的条件下验证新请求分配失败。独立验收还复跑全量门禁和以下对照。

```text
exceptions escaped=0
PASS seed=550012 blocks=1,2,7,65536 cases=6000 replaced=5077 unchanged=235 not_found=688 draft_checks=22154
PASS hit limit 1048576 cleared, 1048577 refused
PASS expansion exactly 64 MiB added once, over and normalized over rejected
PASS node bytes=72 default allowed=466033 denied=466034
PASS 64KiB query beginning at byte 1
```

## 1 GiB 文件回放

[原始值](mkd-55-replace.tsv) 由 GCC 13.3、-O2、C++23 本机驱动记录。样本首尾各为 cat，中间填 x，SHA-256 为 5097fabbc656e14831ae37203257fb2f7a646133c8f9b51b45592f581268f404。全部替换为 猫🙂。在同一会话中交替取消和完成各三次。完成后分块逐字节核对替换、一次撤销和一次重做，再撤销以恢复输入。每次完整后台读取 2,147,483,648 字节，扫描与建立候选各一遍。发布时无源读取。

- ready_us 计请求到观察到结果可收取，完整三次约 536、1274、546 ms。pump_us 计收取与提交，分别为 9.4、856.8、761.2 微秒，后两次还需释放已有的重做树。
- 可观察读量达到 8 MiB 后发出取消，线程调度使实际读量可能超过触发点。cancel_us 计发出到取回，三次为 85.7、74.3、66.6 微秒。resident 为缓冲区估算字节，进程峰值 RSS 为 8132 KiB。
- 另有并行构建，未控制缓存。这些是本机功能观察，无法推断 Windows 窗口延迟、草稿写入和实机内存。

本机证据保存在 ~/.cache/mkd55-replace-1797331836719，含 large.sh、v2- 开头的门禁记录、independent 和 independent2 下的首轮及复验程序与日志。

## 评审结论

两端独立门禁 45/45、217/217 和分配故障均通过。另用 4,295,032,903 字节模拟源实测跨块单次读取 4 次，最大一块 65,536 字节，发布零读取。相距超过 4 GiB 的两处匹配，追加区容量为 15 字节，验证了中间未修改区间复用原始片段。准备时取消及最后一次读取失败都保留历史，重试成功。

R1 至 R5 通过，关卡②批准。复用 Search 命令与原撤销备忘录，无额外工作线程。先预留历史和完成追加，再按既有边界交换子树。未改变草稿格式。拒绝超预算任务时显式返回原因。MKD-55、MKD-50 保持进行中。下一步验收 Windows 对话框、快捷键、取消与恢复，实机验收另做。
