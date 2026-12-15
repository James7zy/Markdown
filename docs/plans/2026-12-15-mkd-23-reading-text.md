# MKD-23 阅读正文实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

[范围与验收](../specs/mkd-23-reading-text.md) · C++23，沿用 L3 Markdown 树和现有编辑器调度。

### Task 1 阅读正文

- [ ] 在 src/markdown/reading.hpp 和 reading.cpp 提供失败空桩，在 CMakeLists.txt 接入 tests/unit/test_reading.cpp。在 tests/unit/test_document_tasks.cpp 使用真实未保存快照。先运行 scripts/test.sh 留下失败证据。
- [ ] 根据 next 遍历，按节点下标记录可见范围。复跑正文、预算、过期及取消用例和主机、Windows 门禁。
- [ ] 独立复验同一提交，检查窗口未触及、重复节点和空内容定位、错误路径。补报告和 devlog，同步 Jira。实机排版不在本片宣告完成。
