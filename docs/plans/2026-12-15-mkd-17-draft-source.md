# MKD-17 草稿只读底本 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 认领和读取本地记录无需另写一份完整日志，清理记录后仍可编辑。
**Architecture:** L1 使用现有 Win32FileSource。通过只读文件共享策略与版本核对取得稳定的日志字节。
**Tech Stack:** C++23、Win32、MinGW、Wine。
**Spec:** [只读底本](../specs/mkd-17-draft-source.md)

## Global Constraints

L2 和 L3 不引用平台细节。普通文件继续允许共享写。读取失败保留原记录。禁止访问用户真实草稿。

## Review Focus

检查刚刚替换的身份、原地写入、视图持有期间清理、局部缓存遮掩读失败以及打开失败后的资源释放。

### Task 1: 认领日志并保持只读

- [ ] src/platform/platform.hpp 提供可编译 open_source 空桩。tests/unit/test_recovery_store.cpp 添加 P1 至 P3，先运行 scripts/build-windows.sh 和 Wine 的 markdow-unit.exe draft_source。
- [ ] src/platform/win32/recovery_store.cpp 检查会话阶段和目录项，src/platform/win32/platform_win32.cpp 取得版本一致的只读句柄，复用现有字节源。运行原回归。
- [ ] 双平台门禁、1 GiB 全量核对和独立评审后撰写报告、开发说明并更新 CONTEXT.md。
