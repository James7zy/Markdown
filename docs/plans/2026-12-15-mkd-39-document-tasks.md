# MKD-39 单文档任务调度 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 通过可重放的实际任务交接验证输入优先、取消、版本拒收和清理。
**Architecture:** 编辑线程拥有固定容量的待发槽和单一活动任务，独立线程按原子状态接收快照，返回短发布命令。
**Tech Stack:** C++23、std::thread、atomic wait、GCC、MinGW、Wine。
**Spec:** [调度验收](../specs/mkd-39-document-tasks.md)

## Global Constraints

保留一个编辑器同时一份快照，核心无平台分支。避免阻塞输入或在工作线程修改编辑器。当前不改 GUI。

## Review Focus

重放已完成但未发布时的取消与替换、文档修订和外部变化，检查工作者和发布者的线程及可观察字节，确保退出无悬挂。

### Task 1: 请求、工作、提交与释放

- [x] src/editor/document_tasks.hpp 给出最小接口空桩，tests/unit/test_document_tasks.cpp 覆盖 T1 至 T6，CMakeLists.txt 接入。scripts/build.sh 后 build/markdow-unit document_tasks 必须观察到失败。
- [x] 实现 src/editor/document_tasks.cpp 的 request、cancel、cancel_all、pump、工作线程与退出。复用 Editor::snapshot、is_current 和预算错误。复跑相同用例。
- [x] scripts/test.sh 和 scripts/test-windows.sh，补充原始样本、环境、故障复验，独立关卡通过后整理报告、开发说明、CONTEXT 和 Jira。
