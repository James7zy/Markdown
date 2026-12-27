# MKD-44 规格（第 1 部分）：原子保存 `platform::save_file`

- Jira：MKD-44（MD-021 Windows 文件契约，本切片只做保存与替换）
- 依据：[ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md) §1、§5（打开期间持有源文件句柄），[ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md) §5（保存失败原文件不变、提示另存为），[ADR-0005](../adr/0005-gui-win32-direct2d.md) §5

## 目标

编辑器把文档写回磁盘时，要么完整替换目标文件，要么目标文件保持原样；而且保存到正在被 Piece Tree 按需读取的原文件时，编辑器手里的旧句柄仍读得到旧内容，保存后可以继续编辑、撤销。

## 接口（L1，`src/platform/platform.hpp`）

```cpp
enum class SaveError : uint8_t { None, CreateTemp, Read, Write, Replace };
struct SaveResult { SaveError error = SaveError::None; std::string detail; };  // detail: 系统错误文本（UTF-8）
SaveResult save_file(const std::string& path, uint64_t size,
                     const std::function<bool(uint64_t offset, std::span<char> out)>& read);
```

## 语义

- S1 在目标同目录建临时文件（名字以 `.` 开头（Windows 自 [keep-metadata](mkd-44-keep-metadata.md) 起不带点）、含进程号、递增序号与 `.markdow-tmp`；名字已存在时换下一个序号，崩溃遗留的旧临时文件不会挡住保存），按 1 MiB 分块调用 `read` 写入，刷到磁盘（`fsync` / `FlushFileBuffers`）后替换目标。
- S2 任一步失败：目标文件内容不变，临时文件删除，返回对应 `SaveError` 与系统错误文本。`read` 返回 false 记为 `Read`。
- S3 目标已存在时替换它；不存在时新建。目标目录不存在返回 `CreateTemp`。目标是文件夹（各平台）或只读文件（Windows）时，在动任何东西之前返回 `Replace`。
- S4 替换时目标正被 `open_file_source` 打开：替换成功，旧 `ByteSource` 继续读出旧内容（POSIX：`rename`；Windows：`FileRenameInfoEx` + `FILE_RENAME_FLAG_POSIX_SEMANTICS | FILE_RENAME_FLAG_REPLACE_IF_EXISTS`，不支持时退回 `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`；经典语义（FAT/exFAT、网络共享、Wine）拒绝替换仍被打开的文件时，先把原文件改名到同目录隐藏名 `.<名>.<pid>-<序号>.markdow-old`（序号保证不与尚未删除的旧文件冲突）（所有句柄共享 DELETE 时允许），再移入新文件并删除旧文件（旧源关闭后消失）；第二步失败则把原文件改回原名；改回也失败时，错误文本写明原文件现在的名字）。只在目标是普通文件、且失败原因是拒绝访问或共享冲突时走这条路径。旧源关闭后目录里不残留临时或旧文件。
- S5 POSIX 上替换已有文件时保留原文件权限位。
- S6 路径为 UTF-8；Windows 走 `to_win_path`（长路径、UNC），临时文件与让位文件的路径达到 248 字符时同样加 `\\?\` 前缀（`win32::sibling_path`）。
- S7 POSIX 上目标是符号链接时，写入链接指向的真实文件，链接本身保留。

## 不在范围

外部修改检测、只读文件提示、编码选择（首版只写 UTF-8，原样写出字节）。

## 验收

`tests/unit/test_save.cpp` 在 host 与 Wine 下都跑：新建、替换、权限保留（仅 POSIX）、读失败时原文件不变且无残留临时文件、目录不存在、替换正被读取的文件后旧源仍读旧内容且新文件为新内容、中文路径。门禁：`scripts/test.sh`、`scripts/test-windows.sh`。
