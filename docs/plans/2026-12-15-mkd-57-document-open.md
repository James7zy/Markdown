# MKD-57 后台打开内核 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 一个候选工作线程在一次读取中交付只读首段和可接管的稳定 Piece Tree。
**Architecture:** 以顺序 ByteSource 适配器复用平台工厂，流式校验并构造索引。编辑线程通过原子就绪标志取得所有权。
**Tech Stack:** C++23、GCC、MinGW、Wine。
**Spec:** [后台打开](../specs/mkd-57-document-open.md)

## Global Constraints

平台中立，沿用稳定底本，保持旧编辑器地址、旧快照的绑定与过期检测。预览不可作为可保存内容，尚不接入窗口。

## Review Focus

先用同步点隔离首块与尾部错误。检查真实读量、版本和代次竞争、停止与释放、索引偏移和历史，防止重新全读、混合底本或静默丢失旧修改。

### Task 1: 异步打开、单遍建树与提交

- [x] 在 src/editor/document_open.hpp 和 src/editor/document_open.cpp 加入最小空桩，CMakeLists.txt 引入 tests/unit/test_document_open.cpp。scripts/build.sh 后 build/markdow-unit document_open 观察失败。
- [x] 在 src/buffer/text_input.hpp 与 src/buffer/text_input.cpp 复用流式校验，在 src/buffer/piece_tree.hpp 与 src/buffer/piece_tree.cpp 添加按块建树入口。src/editor/document_open.cpp 实现工作线程、预览、核对与收取，src/editor/editor.hpp 授权受控接管。复跑新增测试和原有文本校验。
- [x] scripts/test.sh、scripts/test-windows.sh，记录真实文件计时、独立复验与评审，交接报告、开发说明、CONTEXT 和 Jira。
- [x] 在 tests/unit/test_document_open.cpp 纠正 Windows 模拟外部写入的共享条件。保持读取在第二块暂停，验证同一文件被实际截短，复跑全部门禁并由原测试专家复验。
