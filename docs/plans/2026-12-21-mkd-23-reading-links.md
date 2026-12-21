# MKD-23 阅读链接（4a）实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

[范围与验收](../specs/mkd-23-reading-links.md) · C++23；L3 负责定位链接和计算锚点，L4 负责触发、确认、启动和跳转。

### Task 1 L3 定位（RED → GREEN）
- [ ] 在 `tests/unit/test_reading.cpp` 写 `link_at` 和 `heading_for_anchor` 的用例，`reading.hpp` 中先放空桩，运行 `scripts/test.sh` 确认失败。
- [ ] 实现：`link_at` 在先序遍历中取最后一个包含该位置的 Link 节点；`heading_for_anchor` 按文档顺序为标题生成锚点并计数去重。运行 `scripts/test.sh` 确认通过。

### Task 2 窗口激活（RED → GREEN）
- [ ] 在 `scripts/gui-selftest.txt` 加入阅读链接段落，新增 `ctrl-click`、`expect-launch`、`expect-caret-at` 步骤。运行 `scripts/test-gui.sh` 确认失败。
- [ ] `MainWindow`：保存阅读视图的解析树；在 `WM_LBUTTONDOWN`（带 Ctrl）和 `VK_RETURN` 中调用 `activate_link`；核对版本，调用 `resolve_link`，按意图种类分派：网页先确认再 `ShellExecuteW`，自检时只记录网址；锚点跳到标题；其余情况给出提示。状态栏加入提示。运行三道门禁确认通过。

### Task 3 复验与交付
- [ ] 派全新 subagent 独立复验，写报告和 devlog，更新 CONTEXT，同步 Jira。
