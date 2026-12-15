# MKD-17 草稿增量记录 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 从最后一个完整记录读回本地正文，任何阶段都不自动写回用户原件。
**Architecture:** 复用 Editor 修改范围、只读底本和 PieceTree。L3 用同步回调生成记录，调用者负责落盘。
**Tech Stack:** C++23、CTest、MinGW、Wine。
**Spec:** [草稿日志](../specs/mkd-17-recovery-journal.md)

## Global Constraints

核心不依赖 OS。分块读取必须检查返回值。损坏和过期记录不能假装完整。限制增量载荷，不能每次按键复制整份文件。

## Review Focus

- 真正写出的字节数、提交失败后重建行为、撤销重做方向。
- 逐字节截断与损坏的可验证前缀、恢复时原件无依赖、容量及释放。

### Task 1: 首次底本、增量与可验证重放

- [ ] CMakeLists.txt 接入 src/editor/recovery.cpp 与 tests/unit/test_recovery.cpp。在 src/editor/recovery.hpp 提供可编译接口，先复现 J1 至 J4 的缺口。
- [ ] src/editor/editor.hpp、src/editor/editor.cpp 暴露最近成功编辑的范围。src/editor/recovery.cpp 编码与解析版本 1，验证长度、字段、序号及链式校验，复用稳定底本、Piece Tree 与快照。
- [ ] 双平台门禁，额外大样本、差分和故障注入，独立复验。报告和开发记录列出未完成的持久化、界面与实机验证。

### Task 2: 修复关卡②发现的回调期间正文变化

- [ ] tests/unit/test_recovery.cpp 固定增量头后同线程编辑的反例，覆盖底本、提交期间编辑与重试。
- [ ] src/editor/recovery.cpp 和 recovery.hpp 固定本次身份，校验正文代次，记录单线程同步及禁止重入约束。用原反例和双平台门禁复验。
