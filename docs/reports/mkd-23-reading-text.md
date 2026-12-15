# MKD-23 · 未保存 Markdown 的阅读正文与样式范围

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-23) · [本片规格](../specs/mkd-23-reading-text.md) · [计划](../plans/2026-12-15-mkd-23-reading-text.md) · [原理与样例](../devlog/mkd-23-reading-text.md) · [完整验收](../specs/mkd-23-source-reading-modes.md)

## 范围

基线 ea94088，关卡① 9c353e5。f431a0a 先加入五组会失败的测试及空实现。35d1c434e80f1526254dde61eedb545f5e5c5fb5 在 L3 复用解析树与原始字节，按先序下标生成独立的正文和样式范围。没有引入平台代码或依赖。未接入窗口，0.1.4 的安装和便携文件不变。

`md::make_reading` 的输入是只读字节源和取消标志。未保存快照用例通过已有 Parse 槽在工作线程执行，取消和过期的结果均未发布。收取当前结果后依然是逆向选区，版本和修改状态不变，一次撤销恢复含 CRLF 和表情的原文。源文和正文各有 8 MiB 硬上限。可见位置为 UTF-8 字节下标，不能直接当成 Windows 的 UTF-16 下标。

## 研发验证

在 Ubuntu 24.04 x86-64、i5-13400、GCC 13.3、MinGW 13-posix 与 Wine 9.0 上执行 `scripts/test.sh` 和 `scripts/test-windows.sh`。日志位于 `~/.cache/mkd23-reading-1797355334286`，包含 red.log、green.log、host.log、windows.log 以及额外的 mixed.cpp、mixed.sh 和 mixed.log。

```text
[FAIL] reading_visible_ranges_cover_nested_and_repeated_styles
[FAIL] reading_list_markers_and_table_columns
[FAIL] reading_link_and_picture_keep_distinct_labels_and_targets
[FAIL] reading_limits_cancel_and_invalid_text_are_atomic
[FAIL] reading_snapshot_only_publishes_current_unsaved_text_and_preserves_selection
[PASS] reading_visible_ranges_cover_nested_and_repeated_styles
[PASS] reading_list_markers_and_table_columns
[PASS] reading_link_and_picture_keep_distinct_labels_and_targets
[PASS] reading_limits_cancel_and_invalid_text_are_atomic
[PASS] reading_snapshot_only_publishes_current_unsaved_text_and_preserves_selection
237 tests, 0 failed
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 252 tests, 0 failed
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
PASS: 5000 mixed documents, seed 23015, UTF-8, leaf content, nested ranges, exact and short budgets
PASS: 8 MiB exact text, 8 MiB expanding list rejected even with UINT32_MAX
```

额外以 GCC AddressSanitizer 和 UndefinedBehaviorSanitizer 运行固定种子 23015 的混合语法输入。逐项核对 UTF-8 边界、子节点位置、叶子内容、重复生成与少一个字节的预算。8 MiB 普通文本成功。同长度列表因添加圆点而溢出，调用方放宽参数到 UINT32_MAX 仍返回 Limit。未据此作延迟或内存性能结论。

## 独立复验

测试专家在同提交的独立工作树中执行主机和 Windows 门禁，另启 Wine 前缀，日志位于同一目录的 independent 子目录。在复验树构建完成后运行 `bash ../independent/probe.sh`。覆盖精确位置、重复标签、限制前后、分块读取、取消及分配失败。

```text
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 252 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
PASS fixed outputs, exact UTF8 offsets, node/target preservation, tightened budgets
PASS 1024 independently composed documents, 24576 headings
PASS source 8 MiB, output 8 MiB, node 262144 limits and +1, chunk read and EOF invalid UTF8
PASS traversal cancellation before pending byte limit, traversal allocation fault
```

`bash ../independent/windows-probes.sh` 在 Wine 重跑两个探针。`bash ../independent/snapshot.sh` 还让工作线程在完成阅读正文后等待。主线程编辑再撤销，使字节恢复一致而版本不同，旧结果依然被拒绝。同时复查取消、失败、成功发布、反向选区和撤销重做。

```text
PASS 64 delayed cycles each Cancelled/Failed/identical-bytes stale/Published, revision, BOM, CRLF, reverse selection, undo, redo, dirty
```

## 关卡②评审

复核 ea94088 至 35d1c43。沿用解析器的节点深度与总数上限，每个节点只访问一次。分隔符归父节点，区间数组和原树下标一一对应，无须再次查找同名文本。输出追加前检查剩余字节，取消与分配失败不发布半份结果。工作线程的参数只在调用期间借用，结果保存自己的原文和区间。没有新增 I/O 或框架。评审通过。

本片不涉及 Win32 窗口和打包，未重跑 GUI 或安装检查。MKD-23 保持进行中。下一步复用 LineText 的字节与 UTF-16 映射，接入 DirectWrite 的样式和只读选择，验证实际复制、切换、资源占位与回退。Windows 11 实机、手动操作和性能证据仍待补齐。
