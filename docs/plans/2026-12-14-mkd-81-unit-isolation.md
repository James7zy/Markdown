# MKD-81 并行单测隔离 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 并发进程在同一临时卷上互不影响。
**Architecture:** 单测进程持有原子创建的隔离目录，按已知所有权清理。
**Tech Stack:** filesystem、Bash、CTest、Wine。
**Spec:** [质量回归](../specs/mkd-81-unit-isolation.md)

## Global Constraints

只改 tests 和 CTest 定义，不修改产品、测试语义和治理协议。禁止清理共享父目录中的历史残留。

## Review Focus

- 预置文件和目录是否保留，两个进程是否真的同时运行，有无遗漏样本、清理失败和长路径退化。

### Task 1: 消除跨工作树碰撞

- [ ] 在 tests/unit/check_temp_isolation.sh 和 CMakeLists.txt 加入常驻对照，先复现旧版覆盖固定文件名。复验需检查本轮用例数。
- [ ] 在 tests/unit/test_temp.hpp 抽取测试目录持有者，在 tests/unit/test_file_source.cpp 与 tests/unit/test_save.cpp 统一所有样本入口。保留超长中文路径处理，正常退出清理。
- [ ] 重跑 scripts/test.sh、scripts/test-windows.sh、两平台共享父目录并行样本和 MKD-56 原反例。

### Task 2: 同时隔离工作目录中的轨迹样本

- [ ] 5e287b9 复跑时两份进程同时使用工作目录中的 trace_det_a.trace 和 trace_golden.trace。先将 tests/unit/check_temp_isolation.sh 的子进程放到同一合成工作目录，预置同名哨兵，保留失败用例原文。
- [ ] tests/unit/test_trace.cpp 所有读写统一使用进程私有路径。不得改变轨迹数据、种子与黄金哈希。对照原失败并重复并行复验和双平台门禁。

### Task 3: 兼容中文临时父目录

- [ ] e8151f5 通过 T1 至 T3 后，追加 Wine 中文 TEMP 发现原先正常的轨迹读写变成 4 项失败。在 tests/unit/test_trace.cpp 检查轨迹用例确实以私有根作为进程工作目录，常驻并行复验使用含中文的父路径。
- [ ] tests/unit/test_main.cpp 让测试进程在已创建的独有目录执行，结束前恢复工作目录。轨迹只传原有相对文件名，避免向窄字符流传入中文目录。按同一组中文 TMP、TEMP 复核 Linux 和 Wine 结果、轨迹内容和清理。
