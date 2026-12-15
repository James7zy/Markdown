# MKD-17 Windows 草稿文件 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 让每个窗口可以独立提交草稿，下一次启动能安全认领遗留记录。
**Architecture:** L1 适配现有同步写出接口。会话持有独占句柄。格式解析仍在 L3。
**Tech Stack:** C++23、Win32、MinGW、Wine。
**Spec:** [Windows 草稿文件](../specs/mkd-17-recovery-store.md)

## Global Constraints

零外部依赖。只触及应用专属目录。不自动删除未确认的记录。测试与真实用户目录隔离。

## Review Focus

检查失去写入能力后的旧文件、独立进程的独占权、枚举与认领之间的变化、任意名字被当成记录的风险。

### Task 1: 文件提交、隔离与认领

- [ ] CMakeLists.txt、src/platform/platform.hpp 和 src/platform/win32/recovery_store.cpp 提供 Windows 可编译接口。在 tests/unit/test_recovery_store.cpp 验证 S1 至 S4，先运行 scripts/build-windows.sh 和 Wine 的 markdow-unit.exe draft_store。
- [ ] src/platform/win32/platform_win32.cpp 获取用户目录并复用现有文件版本。src/platform/win32/recovery_store.cpp 管理独占、枚举、提交、追加、认领和显式删除。重跑相同测试。
- [ ] scripts/test.sh 与 scripts/test-windows.sh、额外进程终止实验、独立复验和整片审查。文档记录实机与窗口缺口。

默认 Wine 首次加载 shell32 与 ole32 时因缺少 zlib1.dll 退出 53，独立前缀和设置 WINEPATH 的对照均为 4/4。接入 scripts/windows-env.sh 的解包工具链路径。把用户目录查找放进存储对象文件，通过 src/platform/win32/win_path.hpp 复用 UTF-16 转换，避免给命令行基准带入窗口库。验证默认前缀与命令行导入表。

### Task 2: 文件名大小写与受阻清理

- [ ] tests/unit/test_recovery_store.cpp 固定大小写异名误删与旧临时文件导致重试持续失败的独立反例，检查清理前发生改名与临时文件被替换。
- [ ] src/platform/win32/recovery_store.cpp 精确核对枚举到的名字。只有版本匹配且为本会话拥有的临时文件才允许重试前清理。核对原反例、强制终止、主机和 Wine 门禁。

### Task 3: 已检测到替换冲突后保留己方版本

- [ ] 将发布后版本确认逻辑等价提取至 src/platform/win32/draft_publish.hpp。tests/unit/test_recovery_store.cpp 覆盖 S7 的所有权变更。以临时 Win32 调用替身独立验证真实替换的后续操作。
- [ ] 确认失败不采纳外部身份。复跑测试与首轮所有阻塞反例，执行双平台门禁，独立评审。
