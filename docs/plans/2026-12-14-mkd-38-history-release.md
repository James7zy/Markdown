# MKD-38 编辑历史回收 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 真实切换文档后回收上一个文档的历史栈，并能对照各项容量。
**Architecture:** 两处既有重置点释放容器，给出只读容量值。核心不依赖平台。
**Tech Stack:** C++23、CMake、CTest、MinGW、Wine。
**Spec:** [文档历史释放](../specs/mkd-38-history-release.md)

## Global Constraints

保留未切换的文档，不能清理当前会话仍可使用的撤销。保持现有 resident_bytes 的统计口径。只动产品 PieceTree 和 Editor，FlatBuffer 仍为差分参考。

## Review Focus

- 核实计数来自容器真实容量，所有权和最终释放分别观察。
- 区分已清空和已释放、缓存和原文、进程驻留和容量估算。

### Task 1: 对照重置前后资源容量

- [ ] tests/unit/test_piece_tree.cpp 和 tests/unit/test_editor.cpp 先重现容量滞留。在 src/buffer/piece_tree.hpp 与 src/editor/editor.hpp 声明只读采样接口，提供可编译空桩。分别验证失败打开、成功打开和显式新建。
- [ ] src/buffer/piece_tree.cpp 与 src/editor/editor.cpp 在文档重置时释放历史容器，采样直接读 capacity。检查既有 resident_bytes 统计不变。运行 scripts/test.sh 与 scripts/test-windows.sh。
- [ ] 复跑 10 万次样本，独立复核后记录分项数据、上限和未覆盖资源。
