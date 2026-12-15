# MKD-44 条件保存 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 保存前以及写出过程中识别目标变化，失败保留对方的文件。
**Architecture:** L1 后端实现文件身份查询，公共值类型定义相等条件。沿用现有分块临时文件与原子替换逻辑。
**Tech Stack:** C++23、POSIX、Win32、MinGW-w64、Wine。
**Spec:** [MKD-44](../specs/mkd-44-file-version.md)

## Global Constraints

UTF-8 路径，保留三参数保存调用。版本查询不读取全文，原保存合同 S1–S7 保持。用相同接口跑 host 和 Windows。

## Review Focus

- 同长度且时间相同的新文件不能冒充原件。
- 同一 inode 原地改写和截短均要比对。
- 已消失的目标不能重建或覆盖他人新建的目标。
- 临时文件写入时目标变化，不得继续替换。
- 目录、无效路径与不可探测版本不应被当成缺失文件。

### Task 1: 版本查询与写入前后核对

- [ ] 在 src/platform/platform.hpp 加入 `enum class FileState { Unavailable, Missing, Present }`、`FileVersion`、`file_version`、`SaveError::Conflict` 及 `std::optional<FileVersion> expected = std::nullopt`。两个后端先接空桩，测试用真实文件。
- [ ] 在 tests/unit/test_save.cpp 增加 V1–V3。断言 `file_version(old).state == FileState::Missing`、`save_file(path, size, read, old_version).error == SaveError::Conflict`，重读字节与目录计数。执行 scripts/build.sh 和 build/markdow-unit save_version，看到旧行为未拒绝过期版本后提交 RED。
- [ ] 在 src/platform/posix/platform_posix.cpp 用 stat，在 src/platform/win32/platform_win32.cpp 用打开的句柄获取文件版本。按规格在准备与替换前核对，异常清理临时文件。复跑聚焦测试。
- [ ] scripts/test.sh 和 scripts/test-windows.sh 全绿后提交 GREEN，关卡②独立测试专家按 V1–V4 验收。
