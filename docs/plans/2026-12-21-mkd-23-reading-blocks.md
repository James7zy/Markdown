# MKD-23 阅读块级排版实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

[范围与验收](../specs/mkd-23-reading-blocks.md) · C++23；L3 生成排好版的正文，L4 只增加三类样式。

### Task 1 正文块级排版（L3，RED → GREEN）

- [ ] 改写 `tests/unit/test_reading.cpp` 中受影响的期望，并新增用例：列表续行、列表中的引用、引用中的代码、项内第二段，以及表格的列宽、对齐和缺失单元格；`style_runs` 的两个用例按新正文重新计算偏移，并加入 Rule、Table、Header。运行 `scripts/test.sh` 确认失败。
- [ ] 在 `src/markdown/reading.cpp` 的 `Writer` 中实现：用 `newline()` 和 `blank_line()` 输出换行和前缀；Quote 压入 `│ `，Item 压入按标记码点数计算的空格；Table 先量出列宽再生成正文；`style_runs` 加入三类区间。运行 `scripts/test.sh` 确认通过。

### Task 2 窗口样式（L4，RED → GREEN）

- [ ] `scripts/gui-selftest.txt` 的 MKD-23 段落改为新正文格式，并加入表格和分割线：`expect-format` 检查表格行 `mono`、表头 `bold`、分割线 `dim`，复制全文与显示一致。运行 `scripts/test-gui.sh` 确认失败。
- [ ] 在 `TextView::apply_styles` 中加入 Table → 等宽，Header → 加粗，Rule → 灰色。运行三道门禁确认通过。

### Task 3 复验与交付

- [ ] 派全新 subagent 独立复验，写报告和 devlog，更新 CONTEXT 和产品验收的“当前状态”，同步 Jira MKD-23。
