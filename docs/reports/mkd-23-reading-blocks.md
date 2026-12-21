# MKD-23 · 阅读视图的块级排版

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-23) · [本片规格](../specs/mkd-23-reading-blocks.md) · [计划](../plans/2026-12-21-mkd-23-reading-blocks.md) · [用法与原理](../devlog/mkd-23-reading-blocks.md) · [完整验收](../specs/mkd-23-source-reading-modes.md)

## 范围

基线 6ed575e，关卡① 52246d8。f23e39c 先改写正文期望，并加入块级排版、表格与分割线的单测和 GUI 用例。91268ad 实现排版：`make_reading` 输出段间空行、引用竖线前缀、列表续行缩进、按显示宽度补齐的表格和分割线；`style_runs` 增加 Rule、Table、Header 三类区间；窗口中表格行用等宽字体，表头加粗，分割线为灰色。

GREEN 阶段从 Wine 截图发现，框线字符回退到中文字体后按全角绘制，表头分隔线错位，所以表格分隔符改为 ASCII，并同步修改了规格和 RED 期望。4de4d14/3a6512a 和 fd35fc7/b3fb782 处理关卡②的发现。本片没有改动打包。

## 研发验证

环境：Ubuntu 24.04 x86-64，GCC 13.3，CMake 3.28，Ninja 1.11，MinGW-w64 GCC 13-posix，Wine 9.0，Xvfb。

RED（f23e39c）：

```text
[FAIL] reading_visible_ranges_cover_nested_and_repeated_styles
[FAIL] reading_blocks_are_spaced_and_nested_lines_carry_prefixes
[FAIL] reading_list_markers_and_table_columns
[FAIL] reading_style_runs_split_at_line_breaks_with_outer_first
[FAIL] reading_style_runs_split_nested_quotes_per_line
[FAIL] reading_style_runs_mark_tables_headers_and_rules
242 tests, 6 failed
FAIL: 602 steps, 14 failed
```

GREEN（b3fb782）：

```text
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
PASS: Windows smoke under Wine
PASS: 603 steps, 0 failed
PASS: GUI self-test under Wine
```

## 独立复验

测试专家（全新 subagent，只拿到规格、待验提交和复跑命令）在独立工作树、复制的 Wine 前缀和 Xvfb :96 上运行。

第一轮（91268ad）：三道门禁通过。
- 它自写对照程序，覆盖以下情况：引用套列表再套引用；带空行的代码；序号从 9 到 10；引用和列表中的表格；单元格过多或过少；带格式与表情的单元格；只有表头的表格；末列空单元格的右对齐和居中；相邻的块。
- 正文始终是合法 UTF-8，区间嵌套正确。
- 从实际长度减 400 到加 2 的每个上限值，结果都是完整正文或 Limit；只因补齐才超过 8 MiB 的表格也返回 Limit。
- 400 次随机时刻取消大表格，结果只有完整正文或 Cancelled 两种。
- 自写的 GUI 探针 23 步通过。

发现三个次要问题：
1. 🚀、✅ 等表情按 1 列计宽。
2. 嵌套在引用或列表里的表格，第一行的前缀没有被 Table 区间覆盖。精确排版下，这一行的前缀用比例字体，其余行用等宽字体，列会错开。
3. 引用中代码块的空行留有行尾空格。

处理：4de4d14 先加入会失败的用例，3a6512a 修复。计宽改用 Unicode 东亚宽字符表（含默认按表情显示的字符）；Table 区间的第一行回扩到行首；代码空行只保留竖线。

第二轮（3a6512a）：门禁通过，前两项修复完整，对照程序结果为 `FAILS 0`。第三项只修好了中间和末尾的空行，代码块第一行为空时仍留空格。fd35fc7/b3fb782 补上会失败的用例并修复。

第三轮（b3fb782）：`scripts/test.sh` 和 `scripts/test-windows.sh` 通过，对照程序结果为 `FAILS 0`，三个反例都给出预期正文。测试专家还构造了 15 种情况，检查删除行尾空格时会不会误删其他节点的字节，全部通过，例如：
- 列表项、有序任务项、嵌套引用的第一个子节点就是代码块；
- 以空格或硬换行结尾的段落后面接代码块；
- 文档开头的代码块；
- 行内代码末尾的空格（会被保留）。

删除的只有容器自己的行尾空格，这一行变成 `•` 或 `│`，与“空行只留竖线”的规则一致。本轮只改动 L3 正文生成，主机对照程序已逐字节覆盖，所以没有重跑 GUI 门禁；研发侧在 b3fb782 上跑过，结果为 `PASS: 603 steps, 0 failed`。

## 关卡②评审

- 排版集中在 `make_reading` 的 `Writer` 内，仍是原有的生成器结构，没有新增类型。L4 只增加三类样式的映射。
- 表格两遍生成的开销只落在表格本身，取消和上限两遍都检查。8 MiB 上限计入新增的前缀和补齐字节。
- 计宽表按 Unicode 15 的东亚宽度整理，二分查找。组合表情序列按码点分别计宽，已在 devlog 中注明。
- 自检把“等宽字体”和“代码样式”分成两个属性。Wine 下所有阅读文字都是等宽字体，等宽检查不能区分，日志中有说明。

结论：通过。

## 已知缺口

- Wine 下的阅读视图全部使用等宽字体，所以表格行等宽、比例字体正文、精确排版下的表格对齐和缩进效果都要在 Windows 11 实机确认。
- 零宽连接、肤色修饰、组合重音等序列的计宽与显示宽度不一致，同一行里与 ASCII 混排时会错位。
- MKD-23 保持进行中。下一片：链接点击（经 MKD-15 策略），然后是图片像素和 0.1.5 打包。
