# MKD-55 保存读取错误 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 数据源读取错误必须中止保存，保留目标和编辑历史。
**Architecture:** L2 报告当前读取的完整性，Win32 保存回调直接传递结果给 L1。
**Tech Stack:** C++23、MinGW-w64、Wine、Xvfb。
**Spec:** [MKD-55](../specs/mkd-55-read-exact.md)

## Global Constraints

L2 保持平台中立，保留 read 的所有权与视图用法。无全量副本、无新依赖。

## Review Focus

- 任何块失败均中止写入，暂时失败后能重试，不能靠搜索 NUL 判断失败。
- 读取失败不应触发保存点变更，原目标与编辑历史可用。

### Task 1: 补上受检读取与保存回调

- [ ] 在 src/buffer/text_buffer.hpp 提供 `virtual bool read_exact(uint64_t offset, std::span<char> out) const`。先复用旧回调的长度判断逻辑。在 tests/unit/test_piece_tree.cpp 与 tests/unit/test_save.cpp 写 R1–R3。用 scripts/test-gui.sh、scripts/gui-selftest.txt 和 src/app/win32/main_window.cpp 的自检入口复现外部截短。执行 `scripts/build.sh && build/markdow-unit read_exact` 及界面反例，确认失败后提交 RED。
- [ ] 在 src/buffer/piece_tree.hpp 和 .cpp 复用原区间遍历并累计读取失败，在 Win32 的 save_to 中返回 `b.read_exact(off, out)`，只在保存成功时更新保存点。
- [ ] 执行 `scripts/test.sh && scripts/test-windows.sh && scripts/test-gui.sh`，通过后提交 GREEN，独立复验 R1–R4。
