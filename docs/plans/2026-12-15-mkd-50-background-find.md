# MKD-50 后台查找窗口 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 在 Win32 窗口无需等待全文扫描即可处理输入和取消。
**Architecture:** 沿用单编辑器任务与定时消息，窗口线程接收结果。
**Tech Stack:** C++23、Win32、Wine、Xvfb。
**Spec:** [窗口查找](../specs/mkd-50-background-find.md)

## Global Constraints

仅修改窗口和真实窗口自测。不得在编辑线程同步兜底或等待查找，测试专用的明确同步点除外。

## Review Focus

界面线程与后台线程职责，选区移动往返、撤销和换词，迟到结果与计时器生命周期，读错不报未找到。

### Task 1: 在 Win32 命令和空闲消息之间交接

- [x] 在 src/app/win32/main_window.cpp 的自测解释器加入同步点，scripts/gui-selftest.txt 加入能在旧同步实现中失败的窗口用例。scripts/build-windows.sh 后在 Xvfb 和 Wine 中运行窗口专项观察失败。
- [x] src/app/win32/main_window.hpp 和 src/app/win32/main_window.cpp 接入 request_find、定时取回、输入取消、磁盘检查、提示与退出。复跑专项。
- [x] scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh，独立复验与关卡②，通过后交付说明、报告、CONTEXT 与 Jira。

### Task 2: 输入首段和系统查找对话框

- [x] src/app/win32/main_window.cpp 的自测解释器增加分段 WM_CHAR 和系统对话框提交，scripts/gui-selftest.txt 复现 W5、W6。scripts/build-windows.sh 后跑专项，确认两个反例均失败。
- [x] 在 src/app/win32/main_window.cpp 处理高代理项时取消，查找通知从编辑控件读取 UTF-16。重跑窗口专项、外部键盘探针及原始反例。
- [x] scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh，原测试专家复验。记录首次退回、最终证据与未覆盖项。
