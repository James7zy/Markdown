# MKD-23 阅读窗口实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

[范围与验收](../specs/mkd-23-reading-window.md) · C++23，L3 生成样式区间，L4 负责窗口切换和 DirectWrite 呈现。

### Task 1 行内样式区间（L3）

- [ ] 在 `src/markdown/reading.hpp/.cpp` 声明 `StyleRun{begin, end, kind, value}`、`style_runs(const Reading&, uint32_t max_runs)` 和 `runs_in(runs, begin, end)`，实现先写成返回失败的空桩；在 `tests/unit/test_reading.cpp` 写用例：标题、嵌套粗斜体、删除线、行内代码、代码块各行、链接跨硬换行、图片、引用，以及空区间不输出、同起点时外层在前、`max_runs` 恰好够用与少一个。运行 `scripts/test.sh` 确认失败（RED）。
- [ ] 实现：先记录阅读正文中各 LF 的位置；按先序遍历节点，用二分查找把每个样式节点按行切开，最后按起点做稳定排序。运行 `scripts/test.sh` 确认通过（GREEN）。

### Task 2 DocumentTasks 按类查询（L3）

- [ ] 在 `tests/unit/test_document_tasks.cpp` 写用例：`busy(kind)` 对排队、运行中和已取消的同类任务分别给出正确结果，且不受其他类任务影响。先 RED，再在 `document_tasks.hpp/.cpp` 实现 GREEN。

### Task 3 窗口切换与呈现（L4）

- [ ] 在 `scripts/gui-selftest.txt` 新增 MKD-23 段落和 `reading`、`begin-reading`、`await-reading`、`expect-mode`、`expect-shown`、`expect-format` 步骤，覆盖规格验收第 1–4 条；运行 `scripts/test-gui.sh` 确认失败（RED）。
- [ ] `TextView`：在 `make_layout` 里应用样式区间，精确排版时正文改用比例字体，增加阅读模式的状态栏文字，以及只供自检使用的 `format_at`。`MainWindow`：新增 `ID_VIEW_READING` 和 Ctrl+/；用只读的 `reading_` 编辑器接入 `displayed()`；拦截编辑命令；复制改从 `displayed()` 取；把 `pump_find` 改为 `pump_tasks`，按事件的 kind 分别处理；处理过期后重新生成、Esc 取消和各类失败提示。运行三道门禁确认通过（GREEN）。

### Task 4 复验与交付

- [ ] 派一个全新 subagent 在同一提交上独立复验（只给规格、待验提交和复跑命令）。写报告和 devlog，更新 CONTEXT，同步 Jira MKD-23。Windows 11 实机检查不在本片宣告完成。
