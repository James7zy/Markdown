# MKD-50 · Windows 后台查找与输入保护

[工单](https://hackers7corsair.atlassian.net/browse/MKD-50) · [范围](../specs/mkd-50-background-find.md) · [计划](../plans/2026-12-15-mkd-50-background-find.md) · [试用](../devlog/mkd-50-background-find.md) · [内核验收](mkd-55-literal-search.md)

2026-12-15，从 5d8c145 开始。7390382 批准范围，6f4a93b 窗口测试，5a6f05a 接入，de1305d 记录关卡②首次退回，92e3e25 新增失败反例，c77bd3c 完成第一次修复。

## 关卡及复跑

Ubuntu 24.04.3 x86-64，i5-13400，GCC 13.3，CMake 3.28.3，Ninja 1.11.1，MinGW-w64 GCC 13-posix，Wine 9.0 和 Xvfb。开发与独立验收分开工作树、显示和前缀。复跑 c77bd3c 时用以下命令。

```bash
scripts/test.sh
scripts/test-windows.sh
scripts/test-gui.sh
```

开发期用 scripts/build-windows.sh 后截取 scripts/gui-selftest.txt 中 MKD-50 background find 一节，在测试目录创建 out 并替换 @DIR@，按 scripts/test-gui.sh 的方式运行 markdow.exe --self-test。第一次 70 步观察到 24 次失败，随后全过。扩展后的测试在 92e3e25 有 4 次失败，c77bd3c 全过。日志摘录如下。

```text
FAIL: 70 steps, 24 failed
PASS: 70 steps, 0 failed
FAIL expect-text 🙂Abc 猫🙂 abc :: text is '🙂 猫🙂 abc'
FAIL expect-no-message :: unexpected message: 找不到“???”。
FAIL: 86 steps, 4 failed
PASS: 86 steps, 0 failed
```

## 触发第一次退回的证据

5a6f05a 原有 290 步通过，但仅向查找命令直接传入 UTF-8 并一次发完字符消息，遗漏了系统对话框和两次消息之间的状态。

- W5 独立驱动在查找已就绪、计时器尚未取回时发送高代理项，处理窗口消息后再发低代理项。原来第一次输入尚未改变文档，计时器选中 Abc，后半段输入误删这三个字符。现在第一条消息即取消。独立复跑保留完整的 🙂Abc abc ABC abc，光标为 4。
- W6 实际按 Ctrl+F，在控件中输入 猫🙂 并点击查找。原通知传回 003f 003f 003f。修复后由 UTF-16 编辑控件直接取值，独立驱动在控件与应用缓冲区都读到 732b d83d de42。另用未带自测参数的预览程序实际操作 Ctrl+F、Esc、F3、Shift+F3，检查剪贴板内容依次为 Abc、abc、Abc、猫🙂。首次探针只等待 350 毫秒，随后按窗口显示和选中内容复核。Wine 中 Esc 后窗口隐藏和句柄销毁的时点可能不同。

## 其余验收

- W1 无输入时捕获与发布。命中、无匹配、正反方向、ASCII 大小写及跨块由实际选区验证。计时器间隔 15 ms，不能据此推算呈现延迟。
- W2 输入、移动后回到原点、IME 开始、换词、Esc、关闭查找框、新建和关窗均有保护。对照确认用户在命中已经显示后主动输入仍可替换选区。只有自测解释器会等待就绪，生产代码不等待扫描结束后再处理输入。
- W3 完成后外部改写会拒收并提示。读取失败单独报告。独立驱动验证新增 64 MiB 仍能查找，新增 72 MiB 再加索引会明确拒绝。活跃快照预算是局部限制，尚未测全进程实机峰值。
- W4 在 100 MiB 文件发起查找后立即输入，核对光标、无迟到提示及保存结果。自测、独立复验及额外驱动记录保存在本机 ~/.cache/mkd50-find-1797329334906，最终版本优先看 v2- 开头的日志及 independent 目录。

## 预览包

本地 dist/markdow-preview-c77bd3c-win64.zip 未签名，内含程序、使用说明、查找示例与逐文件校验。版本资源仍为 0.1.2，关于窗口显示 c77bd3c。解压后校验全部文件，使用解出的程序和示例执行 373 步，含 25 轮选区往返与查询替换。另测 24 步输入与撤销对照，全部通过。保留原包，不生成新版安装器。

| 文件 | SHA-256 |
|---|---|
| ZIP | 4baf1aabe0aedb28116d0fbf166c5440a60a7f2ecd256996a8a1bf01ad5c3bd8 |
| markdow.exe | a55264dbfc365753ad0981fa63530d5f0e60576e07c81de55e6f190895cda64b |

## 五片复盘

第 20 至 24 项覆盖草稿所有权、诊断、打包、调度与查找内核。单独运行各模块的测试难以发现调用方在系统消息之间的行为。第 25 项将这一问题具体化，新增 [Windows 查找评审样本](../../tests/agent-eval/mkd-50-fixtures.md) 交 [MKD-33](https://hackers7corsair.atlassian.net/browse/MKD-33)。尚未用固定模型、预算和留出集做对照。没有修改 Loop 或评价标准。

## 最终验证

```text
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 201 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: 306 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI self-test under Wine
```

独立测试以实际保存文件补充验证 W4。共 104,857,608 字节，与 START、原 100 MiB 及 END 连起来逐字节相同，SHA-256 为 c739ca3080f9ee143af270a1c50ed30cd215763e4a51763e90d0659cc214d79d。独立参考串种子 20261215，54 次双向与换词共 365 步通过，含偏移 65535 的跨块 猫🙂。补充脚本起初假定撤销恢复原选区。核对现有 Editor::undo 约定后按折叠光标、完整正文和重做复核，保留了首次误判日志。

## 关卡②结论

第一次修正后，独立测试专家复跑全部三道门禁和原始反例，W1 至 W6 全部通过。架构师核对编辑线程独占状态、短回调、取消后的快照回收和退出顺序，批准合入。未测原生 Windows 11、真实微软拼音与窗口时延。文件版本查询和快照捕获仍在窗口线程，阻塞读取会延迟退出。未做后台打开、索引、替换和分批高亮。MKD-50、MKD-55 与 MKD-39 保持进行中，下一片按 0.1.3 路线处理 MKD-57。
