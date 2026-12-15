# MKD-44 稳定底本 Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 外部写入者修改原件后仍能完整另存当前编辑内容。
**Architecture:** L1 管理临时文件，L3 选择底本、核对磁盘版本，L4 在打开失败时提示用户。
**Tech Stack:** C++23、POSIX、Win32、MinGW、Wine。
**Spec:** [稳定底本](../specs/mkd-44-stable-document-source.md)

## Global Constraints

核心保持 OS 中立，底本不等于恢复日志。额外驻留原文至多 1 MiB，复制块上限 1 MiB。成功打开后才替换现有文档。

## Review Focus

- 截短和同长改写不能悄悄改变另存字节。
- 临时文件独占，释放后清理，读取失败不交出半份内容。
- 覆盖大小文件以及跨块随机读，避免缓存带来的假阳性。

### Task 1: 在两个平台建立受保护的文档来源

- [ ] 在 src/platform/platform.hpp、src/platform/{posix,win32}/platform_*.cpp 增加 `std::shared_ptr<const ByteSource> temporary_copy(const ByteSource&)`，先返回空值。在 src/editor/document_source.{hpp,cpp} 增加 `DocumentSource open_document_source(const std::string& path)`，先返回原始文件源，CMakeLists.txt 加入编译和链接。
- [ ] tests/unit/test_file_source.cpp 加入 D1、D2。scripts/test-gui.sh 生成小文件与超出阈值的跨块原件，scripts/gui-selftest.txt 通过 external-write、saveas 检查 D3。用 `scripts/build.sh && build/markdow-unit stable_source` 和窗口复现确认失败，提交 RED。
- [ ] Linux 创建后立即 unlink，Win32 独占 CREATE_NEW 与 FILE_FLAG_DELETE_ON_CLOSE，复用现有两个文件源。按大小分配底本，打开前后核对版本。src/app/win32/main_window.cpp 的 load 接入候选源，保留失败路径。验证实际目标字节与外部原件。
- [ ] `scripts/test.sh && scripts/test-windows.sh && scripts/test-gui.sh`，1 GiB Linux 探针，以独立验收复核；通过后交接。
