# MKD-55 · 窗口文件冲突处理

[MKD-55](https://hackers7corsair.atlassian.net/browse/MKD-55) · [规格](../specs/mkd-55-window-conflicts.md) · [计划](../plans/2026-12-14-mkd-55-window-conflicts.md) · [交互与原理](../devlog/mkd-55-window-conflicts.md)

## 关卡① 与研发验证

基线 develop@19c48e5，758d4cc 批准窗口接入文件版本，复用加载事务、稳定底本和条件保存。重新激活时通过现有窗口消息检测，无新增线程。另存其他文件先取得目标版本再确认，减少确认窗口内的误覆盖。写后校验增加一次完整读取，需记录实机成本。

- RED c84d64c，`build/markdow-unit verified_version` 两项失败，窗口独立片段 `FAIL: 75 steps, 25 failed`。旧实现按 Ctrl+S 后将外部 newer 覆盖为 old。双方修改时，外部 outside 也被写成 oldX，修改标记丢失。
- GREEN 05a7585，两个聚焦单测通过，窗口独立片段 `PASS: 75 steps, 0 failed`。包括保留或重载、重复激活、双方已改、关闭选择保存遇到冲突时阻止退出、原路径变体、取消覆盖已有目标、另存后连存、删除、替换及重载拒绝无效内容。
- `scripts/test.sh` 输出 `100% tests passed, 0 tests failed out of 43`、`neutrality check: PASS`。`scripts/test-windows.sh` 输出 `unit: 147 tests, 0 failed`，指纹 e6420e8688052183，双实现四轨迹和故障注入通过。`scripts/test-gui.sh` 输出 `PASS: 206 steps, 0 failed`。
- Linux 额外程序 /tmp/mkd55win-memory.cpp 在 `ulimit -v 65536` 下打开 doc-1g-s1，在末尾加入中文，条件新建临时目标，复核全文、撤销、再次条件替换并复核。最终目标与原件经 cmp 逐字节比对通过，`bytes=1073741824 create-edit-undo-replace=OK rss=7996`。峰值单位为 KiB，未改样本。没有据此推测 Windows 速度。

## 关卡②

独立验收 19c48e5..05a7585 通过。Ubuntu 24.04.3、Linux 6.8.0-111、i5-13400、GCC 13.3、MinGW-w64 13-posix、Wine 9.0、Xvfb。复跑三套门禁，host 43/43，核心中立通过，Wine 单测 147/147，GUI 206/206，聚焦 2/2。

| 验收 | 额外证据 |
| --- | --- |
| W1 和 W2 | 139 步独立脚本含中文、非 BMP 字符与 CRLF。实测外部非法 UTF-8 C0 AF 重新加载失败，原文、选区、标题、保存点及撤销重做保持 |
| W3 | 同长改写、替换、截短、删除、硬链接及 ./ 别名均受保护。16 MiB 样本在临时文件写到 4096 字节时及替换后分别改写，均保留未保存状态和历史，另存的 16777217 字节与预期逐字节一致 |
| W4 | 非自检模式的 Wine 窗口使用实际对话框。WM_CLOSE 保存遇冲突时拒绝另存仍保留窗口，取消可继续操作，放弃后退出。另存覆盖对话期间改写也被拒绝，没有嵌套弹窗 |

独立日志和脚本在 /tmp/mkd55gate.SkCnZg，包括 custom.log、live.log、race.log。实际对话框首次测试未定位嵌套编辑框，修正观察程序后通过。架构师复核 W1–W4 无阻塞。额外覆盖的非法 UTF-8 重载失败后撤销重做可进一步移入常驻回归，当前仓内重载测试用 NUL。

## 后续

MKD-55 保持进行中，普通搜索与替换在 0.1.3 交付。MKD-44 继续跟踪可靠识别改名、访问受限目录、真实 Windows NTFS 和 OneDrive。现阶段原路径消失时保留本地内容并提供另存。元数据同值改写与最终替换时的竞争窗口仍存在。Windows 2 GiB、延迟与实际个人文档待验。

本轮五个切片复盘涵盖 MKD-64 文本输入、MKD-44 文件版本、MKD-55 读取失败、MKD-44 稳定底本、MKD-55 窗口保护。四片首次独立验收通过，文件版本片因路径处理两次被打回，第二轮修复通过。100 MiB GUI 夹具生成耗时明显，可在独立试验中比较仅生成相同正文与当前生成整套轨迹的用时，并核对正文、故障注入和独立门禁。尚未做对照试验，保留现有协议和脚本。
