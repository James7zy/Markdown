# MKD-82 草稿会话唯一所有权 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 杜绝复制可写会话，继续允许转移句柄并共享只读视图。
**Architecture:** 沿用平台接口和既有锁生命周期。
**Tech Stack:** C++23、GCC、MinGW、Wine。
**Spec:** [草稿会话](../specs/mkd-82-draft-ownership.md)

## Global Constraints

仅修改平台头文件和平台接口回归测试。保留原有窗口测试与草稿格式。

## Review Focus

对照 29ff610 和候选，直接编译复制构造与赋值的调用，复核读者释放前后的认领。

### Task 1: 限制会话复制

- [x] 在 tests/unit/test_file_source.cpp 用 type_traits 断言 DraftFile 不可复制构造和复制赋值、Handle 可移动构造和移动赋值。运行 scripts/build.sh 和 build/markdow-unit draft_source，旧代码两个复制断言均须失败。
- [x] 在 src/platform/platform.hpp 增加 `DraftFile(const DraftFile&) = delete;` 与 `DraftFile& operator=(const DraftFile&) = delete;`，复跑同一测试。
- [x] 跑 scripts/test.sh、scripts/test-windows.sh、独立 Wine 前缀重启专项。独立复验后更新报告、开发说明、CONTEXT 和 Jira。
