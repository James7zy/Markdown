# MKD-72 本地崩溃诊断 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 为未处理的 Windows 异常留下最小诊断记录。
**Architecture:** Win32 外壳安装系统回调，启动前准备目标，固定长度格式化，独占新文件，失败放弃。
**Tech Stack:** C++23、MinGW、Win32、Wine、Xvfb。
**Spec:** [本地崩溃诊断](../specs/mkd-72-local-crash-log.md)

## Global Constraints

不读编辑器状态，不上传，不在异常回调分配内存。自测只用临时根目录。保持草稿独立。

## Review Focus

实际 SEH 是否到达应用回调，短写和拒绝访问是否仍能退出，时间和提交是否来自正确进程，日志是否包含用户输入，进程间是否冲突。

### Task 1: 记录与异常回调

- [ ] 在 tests/unit/test_crash_stamp.cpp 覆盖 UTC 和 DWORD 边界，CMakeLists.txt 登记，src/app/crash_stamp.hpp 提供空桩。scripts/build.sh 与 build/markdow-unit crash_stamp 先失败。在 scripts/check-gui-crash.sh 触发真实异常，接入 scripts/test-gui.sh，旧应用无法产生日志。
- [ ] 实现固定时间与代码字段，在 src/app/win32/crash_log.cpp 和 crash_log.hpp 准备目录并安装一次性回调。version.h.in 补 ASCII 提交，main.cpp 接入，main_window.cpp 仅在脚本模式支持故障注入。验证保留正文和不覆盖其他日志。
- [ ] 独立复跑 scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh 和故障专项。交接报告与开发说明，更新 CONTEXT 和 Jira。
