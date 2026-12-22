# MKD-84 · GUI 门禁按检出隔离 Wine 前缀

度量：关卡② 1 轮 · fix 提交 0 个 · 未运行项 `scripts/test.sh`、`scripts/test-windows.sh`（只改 GUI 脚本，不涉及单测与核心代码） · 实机待验 无

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-84) · 协议依据：[Loop 必需门禁](../loop/README.md#必需门禁)

## 问题

`scripts/test-gui.sh` 把 `WINEPREFIX` 写死为 `~/.local/opt/markdow-toolchain/wineprefix-gui`，所有检出共用。关卡②要求在独立工作树复验，两个检出同时运行时共用一个前缀和 wineserver，退出时的 trap 执行 `wineserver -k`，可能中断另一方。以往报告靠“复制的 Wine 前缀”手工绕开。

## 改动（60c833b）

默认前缀改为各检出自己的 `build-win/wineprefix-gui`（`build-win/` 不入库，`build-windows.sh` 不清空它），`GUI_WINEPREFIX` 可覆盖。首次运行会在新位置执行 `wineboot -i`。工具链目录下的旧前缀不再使用，未删除。

## 验证

环境：Ubuntu 24.04 x86-64，GCC 13.3，MinGW-w64 GCC 13，Wine 9.0，Xvfb。

1. 主检出单独运行 `scripts/test-gui.sh`：新建前缀后通过，`773 steps, 0 failed`，用时 5 分 40 秒。
2. 主检出（`GUI_DISPLAY=97`）与 60c833b 的独立工作树（`GUI_DISPLAY=98`）**同时**运行。两边都在 06:32:45 开始，分别在 06:38:42 与 06:38:55 结束，运行完全重叠。两边均输出：

   ```text
   PASS: 773 steps, 0 failed
   PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
   PASS: real SEH, minimal local crash records, independent recovery and blocked directory
   PASS: GUI self-test under Wine
   ```

   工作树中生成了自己的 `build-win/wineprefix-gui`。

关卡②：只有一处 3 行的脚本改动，由主会话复核差异并完成上述并行验收，未另派测试专家 subagent。

## 已知缺口

- 未在旧版本上复现两路并行互相中断的反例，“共用会出错”的依据来自脚本逻辑与以往报告的绕行做法。
- `scripts/test-windows.sh` 仍默认使用工具链目录下的共享前缀，并行运行时需另设 `WINEPREFIX`（已写入 [Loop 协议](../loop/README.md)）。
