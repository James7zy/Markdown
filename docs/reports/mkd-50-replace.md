# MKD-50 · Windows 替换窗口验收

[任务](https://hackers7corsair.atlassian.net/browse/MKD-50) · [规格](../specs/mkd-50-replace.md) · [计划](../plans/2026-12-15-mkd-50-replace.md) · [试用](../devlog/mkd-50-replace.md) · [内核](mkd-55-replace.md)

## 关卡①与首次退回

从 d8b88bc 开始，dd9e556 批准范围。6c82e8a 驱动系统控件，Ctrl+H 不能打开对话框，5 步中 1 步失败。ac73f39 接入替换窗口与取消，专项 85 步、完整 GUI 452 步和独立门禁都通过。测试选择在消息分发后等待后台就绪，避免待处理的鼠标消息阻止任务开始。切换文件的样本先保存旧文，避免未保存提示掩盖待测操作。

独立测试在 W1 发现实际误改。选中 `??? 猫🙂` 末尾的 `猫🙂`，只将替换栏填为 Z 并全部替换，得到 `Z 猫🙂`。测试曾覆盖两个输入栏，掩盖了自动填入的问号。过长或非法条件还能在重开时变成可执行条件，多行输入也未被拒绝。

abec97e 补充 W1，9605123 引入新断言，旧实现 106 步有 24 次失败，包含一次误改后的连锁差异。f313c3d26789ea50563a5eafaa0a444657e58899 直接用 Unicode 控件预填和回读，保留最后一次合法条件，显式显示替换窗口。第一次修复后专项 106 步通过。外部驱动再次只写替换栏，结果为 `??? Z`。512 单元及孤立高代理项拒绝后均未留存错误替换值。

## 研发复验

Ubuntu 24.04 x86-64、i5-13400、GCC 13.3、MinGW 13-posix、Wine 9.0、Xvfb。日志根目录为 ~/.cache/mkd50-replace-1797332437006。red、red2、green2b 与 repeat/repro.log 保留前后对照。一次快速试验因虚拟显示器共用及超时退出，分别用独立显示器和完整时限重跑，未采信中止结果。

- v2-large.log 对 100 MiB 含 BOM 和 CRLF 的正文，从偏移 65535、33554431 和文件末尾三处将 猫🙂 替换为 大海🌊。保留原文件，撤销另存与原件一致，重做另存与 Python 生成的预期逐字节一致，重开查找位置正确。另对 1048577 个连续 a 验证超预算提示、无脏标记、另存内容一致。共 30 步，另有三次 cmp。
- scripts/check-gui-recovery.sh 用含两个 猫🙂 的文档全部替换，结束进程后确认恢复未保存副本，核对两个 海🌊，放弃后检查记录清理。
- driver/final.log 是普通启动的 markdow.exe。外部程序向窗口发送 Ctrl+H，从可见系统对话框进行查找、单次和全部替换。通过剪贴板核对选区、撤销和重做，保存并关闭后比较磁盘上的 `海🌊,海🌊!`。repeat/check.log 分别提交有效文字、孤立代理项、含 CRLF 的替换串及 512 单元，四组各 4 步通过。

## 五片复盘

第 25 项查找和第 29 项替换都出现过 Unicode 控件与内部命令不同。第 25 项需要核对通知返回值，第 29 项还要核对用户尚未输入时的两栏和拒绝后的两栏。将有缺陷提交和合法对照纳入[评审样本](../../tests/agent-eval/mkd-50-fixtures.md)。两个场景的回归断言均能在旧实现上失败。没有盲测与固定预算下的重复评估，不据此修改协议。

## 交付边界

Windows 11 实机的微软拼音、DPI、输入延迟、Job Object 限制下的 2 GiB 文档、五秒恢复与 NTFS 行为仍待验证。替换使用普通单行条件，首尾相距很远时草稿可能需要重建。底本、草稿和另存目标要预留磁盘空间。MKD-50、MKD-55、MKD-17 保留进行中。

0.1.3 打包前还需处理验证输入。单独从空临时目录调用 scripts/check-gui-recovery.sh 会依赖 scripts/test-gui.sh 的预览样本，导致 queued 在 begin-open 失败，见 v2-bare.log。下一片 MKD-46 必须让便携版在干净目录复验该场景。

## 关卡②

在 f313c3d 依次执行 scripts/test.sh、scripts/test-windows.sh 与 GUI_DISPLAY=96 scripts/test-gui.sh，原文见 v2-host.log、v2-wine.log 与 v2-gui.log。

```text
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 217 tests, 0 failed
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: 473 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI self-test under Wine
```

独立测试采用隔离前缀，GUI_DISPLAY=98，外部控件用 :99。independent2/restore.log 中的两栏分别测试 CR、LF、CRLF、512 单元、单独高代理、单独低代理，12 次重开都保持上次合法值。校验 511 单元末尾的代理对、切换 Ctrl+F 与 Ctrl+H 以及真正选中问号时可替换。外部程序的首次等候窗口为 25 秒，未完成全部消息，延到 65 秒后 13 步通过。change.log 中修改查找条件、切换大小写、保持条件不变三组各 4 步通过。cancel.log 在取消后终止进程，再启动恢复，原文件未变。

independent2/gates.log 及 test*.log 记录主机 45 项、Wine 217 项、窗口 473 步和恢复及真实 SEH 均通过。special.log 在 35 MB 样本做 90 步，覆盖跨块、EOF、BOM、CRLF、保存重开、过期结果和预算拒绝，四次 cmp 通过。底层读取失败有内核测试，未另向 GUI 注入读取故障。

独立验收通过。架构师复核 d8b88bc 至 f313c3d 的窗口、消息、测试与恢复改动，匹配和历史保留在中立内核，窗口仅负责控件、提交、取消与反馈。首次反例已有回归保护，W1 至 W4 通过，允许合入 develop。
