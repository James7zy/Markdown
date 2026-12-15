# MKD-55 可取消普通查找 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 在有界快照上查找下一个或上一个普通匹配，及时响应取消，过期结果不改选区。
**Architecture:** 正反向流式 KMP 分两段覆盖全部合法起点，复用现有发布命令和字节源。
**Tech Stack:** C++23、GCC、MinGW-w64、Wine。
**Spec:** [查找验收](../specs/mkd-55-literal-search.md)

## Global Constraints

保持 ADR-0004、0010 和现有同步 Editor::find 入口，不触碰 GUI。后台计算不得访问可变 Editor。

## Review Focus

观察读取范围和次数、无效查询和过期命中，使用参考串校验重叠、反向与跨 CRLF 查找。核对内存与取消边界。

### Task 1: 双向扫描与后台发布

- [x] 添加 src/editor/literal_search.hpp、src/editor/literal_search.cpp 与 DocumentTasks::request_find 空桩。CMakeLists.txt 接入 tests/unit/test_literal_search.cpp，scripts/build.sh 后 build/markdow-unit literal_search 须先红。
- [x] 在同一实现中记录各方向的匹配前缀，按起点区间读取，检查停止、CRLF 邻字节和错误。src/editor/editor.cpp 的同步查找改用相同扫描。src/editor/document_tasks.cpp 以 Search 请求提交，发布前核对选区。复跑专项与 editor_find。
- [x] scripts/test.sh 和 scripts/test-windows.sh，记录 1 GiB 文件和独立复验，交付报告与开发说明，更新 CONTEXT 和 Jira。
