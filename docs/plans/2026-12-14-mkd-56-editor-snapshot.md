# MKD-56 编辑版本与发布检查 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 后台结果发布前能拒绝已过期或来自其他窗口的视图。
**Architecture:** 编辑器单调代次、快照弱引用、平台中立的 FileVersion 值。
**Tech Stack:** C++23、CTest、MinGW、Wine。
**Spec:** [编辑器版本](../specs/mkd-56-editor-snapshot.md)

## Global Constraints

不改变保存点、撤销行为或 GUI。捕获限定编辑线程，只读工作线程持有自己的结果副本。文件版本由调用方给出，绝不把不可用的版本视为一致。

## Review Focus

- 无路径草稿、原件冲突、跨窗口、撤销回到原内容和重开同一路径都要单独验证。
- 快照读者退出前不重复分配，拒绝过期结果的同时保持旧字节和历史可用。

### Task 1: 绑定编辑版本和稳定底本

- [ ] src/buffer/text_buffer.hpp 提升快照接口并默认返回 Unsupported。src/buffer/piece_tree.hpp 实现同一接口。src/editor/editor.hpp 定义只读结果与失败桩。tests/unit/test_editor.cpp 和 tests/unit/test_file_source.cpp 覆盖 V1 至 V5。
- [ ] src/editor/editor.cpp 在改变内容、文档或保存身份时推进代次，捕获时记录身份与活跃源，发布前验证代次、来源和磁盘。重跑 scripts/test.sh、scripts/test-windows.sh 与独立复验。
