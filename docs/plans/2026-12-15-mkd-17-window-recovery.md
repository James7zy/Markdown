# MKD-17 Windows 窗口恢复 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 启动后由用户决定恢复到未保存副本，继续手动保存原件。
**Architecture:** MainWindow 按编辑代次连接 RecoveryJournal、DraftFile 和 Editor::restore。通过消息框处理冲突与损失。
**Tech Stack:** Win32、C++23、Wine、Xvfb。
**Spec:** [窗口恢复](../specs/mkd-17-window-recovery.md)

## Global Constraints

只操作当前会话。自测与用户数据隔离。原件不自动写回。禁止绕过确认和版本检查。

## Review Focus

实测异常退出、未确认的放弃、打开失败、源路径变化、重试与清理。核对文件内容、提示和崩溃前后状态。

### Task 1: 窗口草稿生命周期

- [x] scripts/check-gui-recovery.sh 与 scripts/test-gui.sh 增加独立进程脚本，先验证现有程序没有留下可恢复记录。自测只从测试脚本的独立目录读取。
- [x] src/app/win32/main.cpp、main_window.hpp、main_window.cpp、resource.h 接入窗口命令与启动逻辑，补充分支测试与日志观察。用独立 Wine 环境先复跑恢复专项。
- [x] 运行主机、Wine、GUI 三道门禁。独立验收、架构师审查、五片复盘、报告、开发说明与 Jira。

### Task 2: 修复删除延迟期间的重复认领

- [x] tests/unit/test_recovery_store.cpp 观察认领对象释放而字节视图尚在时的锁。scripts/check-gui-recovery.sh 在新底本提交和恢复后直接另存两条路径上验证菜单不再提供旧记录。
- [x] src/platform/platform.hpp、src/platform/win32/recovery_store.cpp 让每个已打开视图持有会话独占权，先关闭文件再释放锁。复验真实窗口、跨进程认领及三道门禁。
