# MKD-17 未保存副本 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 把用户已接受的恢复结果作为未保存内容交给编辑器，保留正文和后续编辑行为。
**Architecture:** 统一普通打开与恢复的候选装载流程。成功再替换，原件路径留在调用方。
**Tech Stack:** C++23、CTest、MinGW、Wine。
**Spec:** [未保存副本](../specs/mkd-17-recovered-copy.md)

## Global Constraints

不修改文件，不自动接受损坏尾部。核心中立，遵守编辑器快照与撤销预算。

## Review Focus

逐字节比对、没有签名却以 U+FEFF 开头、没有换行时的 CRLF 策略、先前历史及已保存状态、读失败保护。

### Task 1: 恢复后的文档生命周期

- [ ] 在 src/editor/editor.hpp 添加 restore 接口空桩，tests/unit/test_recovery.cpp 验证 R1 至 R4，build/markdow-unit recovery_restore 先失败。
- [ ] 在 src/editor/editor.cpp 与 src/editor/editor.hpp 复用候选加载。仅替换成功后重置历史、设为未保存并采用记录的文件头与换行策略。
- [ ] 重跑专项与主机、Wine 两个门禁。独立评审后补充报告与开发说明。

### Task 2: 恢复时内存分配失败

- [ ] tests/unit/test_recovery.cpp 注入候选工厂分配异常，断言显式失败、历史和快照保留及重试。
- [ ] src/editor/editor.cpp 将恢复时的分配失败转换为返回值。复跑主机、Wine 与独立真实分配反例。
