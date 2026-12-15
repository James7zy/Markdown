# MKD-15 版本化资源策略 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 按文档上下文和用户操作区分链接与本地图片，限制单图资源消耗。
**Architecture:** Markdown 节点、资源策略、绑定文档目录的图片适配器与 ByteSource。
**Tech Stack:** C++23、CMake、MinGW、Wine。
**Spec:** [资源策略](../specs/mkd-15-resources.md)

## Global Constraints

遵守 ADR-0002、0007、0013 和 0014。中立组件不启动网络、程序或平台文件操作。

## Review Focus

拒绝路径不调用打开接口。核对解码量、读取上限、取消和迟到结果、失败后续图及源字节不变。

### Task 1: 链接与图片合同

- [ ] CMakeLists.txt 接入 src/markdown/resources.hpp、resources.cpp 的空桩和 tests/unit/test_resources.cpp，驱动真实解析树与替身。scripts/build.sh 后确认 build/markdow-unit resources_ 失败。
- [ ] src/markdown/resources.cpp 实现类型校验、跳转决定、本地相对目标、限量读取和解码。重跑同一套测试及故障探针。
- [ ] scripts/test.sh、scripts/test-windows.sh 与独立验收，补齐报告、devlog、CONTEXT 和 Jira 交接。

### Task 2: 补齐网页空白与控制字符

- [ ] tests/unit/test_resources.cpp 从真实节点覆盖 Unicode 空白、C1、编码控制字符和编码反斜线，保留合法编码空格与中文。scripts/build.sh 后 build/markdow-unit resources_ 复现。
- [ ] src/markdown/resources.cpp 区分原始空白与解码后的控制字符。复跑专项、完整门禁和原独立探针。
