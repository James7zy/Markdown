# MKD-57 Windows 大文件预览 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 首段可浏览，复制和索引期间可取消，旧稿不丢失。
**Architecture:** DocumentOpen 工作线程准备候选，窗口空闲时显示只读前缀、处理取消、接管完整版本。复用 TextView。
**Tech Stack:** C++23、Win32、DirectWrite、MinGW、Wine、Xvfb。
**Spec:** [窗口验收](../specs/mkd-57-window-open.md)

## Global Constraints

遵守 ADR-0008 至 ADR-0011。不得从不完整预览保存，任何中断不得破坏旧会话。同步普通打开与既有恢复保持可用。

## Review Focus

检查开始与结束的区别、视图所绑定的实际字节、前缀和旧稿的隔离、重载和未保存旧稿、快捷键、窗口及草稿生命周期。

### Task 1: 只读首段和正式接管

- [x] src/app/win32/main_window.cpp、src/app/win32/main_window.hpp 加入自测同步点，scripts/gui-selftest.txt 与 scripts/test-gui.sh 新增可控输入和失败断言。scripts/build-windows.sh 后专项须在同步实现失败。
- [x] 同一窗口文件接入定时消息、源版本核验、原稿与预览的视图切换、取消与延迟恢复。复跑实际窗口专项。
- [x] 运行三道门禁，独立验收，记录使用说明和原始观察，更新 CONTEXT 和 Jira。
