# MKD-64 文本输入与打开保护 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 严格校验输入并保证打开失败不破坏旧文档。
**Architecture:** L2 通过 ByteSource 逐块扫描。L3 工厂创建候选，L4 只处理结果和路径。
**Tech Stack:** C++23、CMake、Ninja、Win32、Wine。
**Spec:** [MKD-64](../specs/mkd-64-text-input.md)

## Global Constraints

L2/L3 平台中立，读取块 ≤64 KiB。无编码转换。所有偏移包括 BOM，空文档合法。分开提交 RED 和 GREEN。

## Review Focus

- 跨块截断应指向首字节。
- UTF-32 BE 前导零应识别为不支持的 BOM。
- 第二遍 I/O 失败保留撤销和重做。
- 比较保存 BOM 与混合换行的原始字节。
- 拒绝新文后保存仍指向旧路径。

### Task 1: 文本与读取合同

- [ ] 在 CMakeLists.txt 注册 src/buffer/text_input.cpp 和 tests/unit/test_text_input.cpp。加入空桩及 I1–I3、I5。断言 `inspect_text(*memory_source("x\x80")).offset == 1`，检查两种缓冲区跨块只读副本、UTF-32 BE 与分块失败。
- [ ] scripts/build.sh && build/markdow-unit text_input 检查预期拒绝失败，提交 RED。
- [ ] src/buffer/text_input.hpp/.cpp 实现 `TextInputResult inspect_text(const ByteSource&)`。在 utf8.hpp 复用严格校验，保留跨块状态及首个 LF 风格。text_buffer.hpp 明确拥有字节的读取。
- [ ] scripts/test.sh 全绿后提交 GREEN。

### Task 2: 编辑器与窗口无损打开

- [ ] tests/unit/test_editor.cpp 验证 `!e.open(bad)` 后 `e.dirty()`、选区、撤销重做和上次结果，包含第二遍失败。scripts/test-gui.sh 和 scripts/gui-selftest.txt 覆盖 I6、原路径和 BOM 重开。
- [ ] scripts/build.sh && build/markdow-unit editor_open 以及 scripts/test-gui.sh 均要观察到旧行为失败，提交 RED。
- [ ] src/editor/editor.hpp/.cpp 以工厂创建候选，检查成功才替换，暴露 `TextInputResult last_open_result() const`。src/app/win32/main_window.cpp 使用结果分类，失败保留路径。
- [ ] scripts/test.sh && scripts/test-windows.sh && scripts/test-gui.sh 各自成功，提交 GREEN。关卡②独立验收后再合入与同步 Jira。
