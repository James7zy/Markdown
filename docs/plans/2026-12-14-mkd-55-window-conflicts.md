# MKD-55 窗口文件冲突处理 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 外部文件变化时保留用户的编辑和磁盘内容，提供重载或另存。
**Architecture:** 编辑器层重读校验写出的字节和版本，窗口复用平台条件保存、加载事务、对话框与激活事件。
**Tech Stack:** C++23、Win32、MinGW、Wine。
**Spec:** [MKD-55](../specs/mkd-55-window-conflicts.md)

## Global Constraints

保存手动触发，失败保留编辑和原有绑定。禁止以最后一次看到的外部版本自动更新保存基准。核对输出按块读取，不能把临时占位字节持久化。

## Review Focus

- 未编辑时保留或重载，双方均修改时保护两份。
- 另存回原名、路径别名、首次另存和写入中目标变化均需保护。
- 没有明确成功写入本地内容时不更新保存点。
- 对话框激活不能造成重复交互，关闭冲突时保留窗口。

### Task 1: 文件保存核对与窗口绑定

- [ ] 在 src/editor/document_source.{hpp,cpp} 和 tests/unit/test_save.cpp 定义 `platform::FileVersion verified_version(const std::string& path, const TextBuffer& buffer)`，先直接返回路径版本，再用同长度不同内容、临时读取失败、空文件及跨块样例触发错误。窗口在 src/app/win32/main_window.{hpp,cpp} 自检入口增加文件变更模拟，scripts/gui-selftest.txt 与 scripts/test-gui.sh 增加 W1–W4。执行 `scripts/build.sh && build/markdow-unit verified_version` 和窗口片段验证，再提交 RED。
- [ ] 分块校验保存后字节及版本。窗口记录基准与最近一次已提示的版本，重新激活和手动保存时检测外部变化，复用已有加载事务、冲突提示、另存和失败处理。另存同名与别名不能绕过版本检查，确认覆盖其他文件前记录预期版本。
- [ ] 执行 scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh，提交 GREEN，独立复验 W1–W4。
