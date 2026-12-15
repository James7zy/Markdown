# MKD-56 只读字节快照 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 在显式容量上限内按逻辑顺序捕获不可变原始字节，独立于后续文档。
**Architecture:** PieceTree 的中序片段索引与只读 ByteSource，稳定底本共享，仅复制仍可见的新增片段。
**Tech Stack:** C++23、CMake、GCC、MinGW、Wine。
**Spec:** [快照数据](../specs/mkd-56-snapshot-bytes.md)

## Global Constraints

不可克隆全量原件、缓存或撤销链。不得超预算回退到全量字符串。核心中立。按现有 ByteSource 不可变约定，活动磁盘句柄不可充当稳定底本。

## Review Focus

- 原始字节区间和新增字节区间交错，跨界错误及溢出检查。
- 失败保留现场，快照载荷独立计量，原件与历史生命周期分离。

### Task 1: 实现有界快照并验证独立字节

- [ ] 在 src/buffer/piece_tree.hpp 声明返回 std::expected 的捕获函数并提供失败桩。tests/unit/test_piece_tree.cpp 先验空读、UTF-8、跨段、原件释放、redo 分支、失败底本、精确预算、独立对照，tests/unit/test_file_source.cpp 复核外部改写。
- [ ] src/buffer/piece_tree.cpp 先遍历活跃片段计算载荷，溢出或预算不足返回失败。随后填充定长数组，按起点二分定位。底本共享只读，固定数组无活动树指针。
- [ ] 跑 scripts/test.sh、scripts/test-windows.sh 和 1 GiB 样本。比对捕获的真实额外读次数、字节与释放。记录独立复验。
