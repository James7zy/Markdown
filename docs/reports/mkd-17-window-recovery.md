# MKD-17 · Windows 窗口编辑和重启恢复

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-17) · [规格](../specs/mkd-17-window-recovery.md) · [计划](../plans/2026-12-15-mkd-17-window-recovery.md) · [试用步骤](../devlog/mkd-17-window-recovery.md) · [ADR-0009](../adr/0009-local-recovery-journal.md)

## 关卡① 与修复

窗口连接已有的草稿日志、独占会话、只读底本、未保存副本和条件保存。启动或从菜单检查草稿，用户确认后恢复。原件继续手动保存。编辑按代次同步，写入失败提示且后续输入重试。关机查询保留草稿，只有收到结束通知且编辑代次未变才执行原去留选择。

| 提交 | 观察 |
| --- | --- |
| a43dbc3、d531963、65a05fd | 规格、进程外终止测试、窗口实现。初始测试终止后没有记录。接入后 217 步旧界面用例和重启脚本都通过 |
| 9bbaf78、b8c1af3、8dda74d | 新增 W6。旧底本删除延迟时，认领对象先释放导致可再次恢复一份待删除记录。四项专项中一项失败，实际菜单和第二窗口也能拿到旧记录。修复后只读视图持有会话，先关文件再放开独占权 |

## 研发自验

Ubuntu 24.04.3 x86-64、i5-13400、GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9、Xvfb。日志在 ~/.cache/mkd17-window-1797324913184。v2-host.log、v2-wine.log、v2-gui.log 为最终门禁，lock-red.log、lock-green.log 与 alias-red.log 为旧记录回归。

普通启动探针 normal.cpp 在私有 Wine 前缀创建两个窗口。分别输入甲和乙，第一份再发送十二个数字和终，发送最后一个字符后立即终止该进程，重放的 18 个 UTF-8 字节全对。重新启动并点击“是”，编辑后检查所有候选，打开第三窗口，再明确放弃和关闭，核对第二份仍可编辑。detail-normal.log 记录修复前存在三个文件名，其中旧记录可认领。fixed-normal.log 记录修复后即便仍枚举三个名字也都处于忙状态，第三窗口不再提示。一次发送最后一条 WM_CHAR 到进程退出为 5 毫秒，消息同步返回时写入已经完成，这个数字不能证明任意时刻的崩溃损失上限。

### 隔离卷写满

使用解包的 fuse2fs 1.47.0 在临时目录挂载一次性 8 MiB ext4 镜像，测试脚本及 test-local 位于卷内，原件和另存目标位于卷外。没有安装系统依赖。首次直接把挂载点当作草稿根目录时目录检查失败，不能据此推断写满。改为卷内普通子目录，确认启动无报错，再打开约 12 MiB 的原件并输入字符。disk/full.sh、disk/logged.log 与 trial.wqQ9cz/volume.log 提供复跑与文件系统证据。

```text
write[131693495209552] 65536 bytes to 6946960 flags: 0x8802
   unique: 1382, error: -28 (No space left on device), outsize: 16
write[131693360985056] 65536 bytes to 6946960 flags: 0x8802
   unique: 2542, error: -28 (No space left on device), outsize: 16
```

两次操作都遇到真实容量限制。首次弹出写入失败提示，未保存状态保留，原件与另存目标分别通过 cmp。再次写满后全选改成“好”，重试底本成功，重启恢复出该字，明确放弃后记录消失。用例 15 步与 8 步均通过。仅覆盖 Wine 下的受限卷，Windows 实机与真实 NTFS 仍需复验。

## 关卡②

独立测试在单独工作树审查 9d94abc..8dda74d，复跑 `scripts/test.sh && scripts/test-windows.sh && scripts/test-gui.sh`，退出码 0。研发和独立验收的最终日志一致。

```text
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 184 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: 217 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
```

首轮反例在 independent/{ordinary,vanish,parallel}.log。修复后 independent2/suite.log 记录全量门禁。real.log 和 parallel.log 记录三次强制终止后依次可恢复 11、12、13 字节。真实另存对话框写出的副本与预期逐字节相同，外部改写原件保持不变。同窗和新进程均未再次提供待删除旧稿。readers.log 覆盖 32 轮持有快照与最后读者释放。custom.log、failure.log、end.log、multiple.log 覆盖空正文、损坏、双记录、路径改名与硬链接、两轮权限失败、关机查询后继续编辑和清理失败重试。分项已执行，汇总脚本仅做语法检查。Wine 句柄数接口返回零，不据此断言无泄漏。

架构师批准 W1 至 W6 合入 develop。沿用窗口命令和只读字节源接口，恢复决策在窗口，文件锁在平台层。共享状态使 DraftFile 对象意外可复制，现有调用仅持唯一句柄，单列 [MKD-82](https://hackers7corsair.atlassian.net/browse/MKD-82) 约束接口。

## 五片复盘

第 15 至 19 项依次验证日志、文件、恢复副本、稳定读取和窗口。增量混入另一代编辑、提交后外部替换、恢复分配失败、延迟删除后再次认领四个反例已整理为[评审样本](../../tests/agent-eval/mkd-17-fixtures.md)。最后一个反例在常规门禁全绿时仍能重现。值得验证的假设是让独立评审观察后续重启与外部文件字节能提高检出率。后续由 [MKD-33](https://hackers7corsair.atlassian.net/browse/MKD-33) 使用固定模型、预算和留出样本比较。当前未做对照评估，干预次数和成本未采集，未变更协议。

## 后续

MKD-17 保持进行中。仍需测量连续输入的五秒目标、日志空间和大文档首次同步写入阻塞，补充写入、保存与清理中断，复核 Windows 11 x64 和 NTFS。强制结束可留下不参与恢复的空 .lock。草稿含明文，断电持久性没有保证。开发构建仍显示 0.1.1，试用时核对提交号 8dda74d。
