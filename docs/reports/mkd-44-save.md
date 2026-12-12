# MKD-44 切片报告（第 1 部分）：原子保存 `platform::save_file`

- Jira：MKD-44（MD-021 Windows 文件契约，本切片只做保存与替换）· 规格 [docs/specs/mkd-44-save.md](../specs/mkd-44-save.md) · devlog [docs/devlog/mkd-44-save.md](../devlog/mkd-44-save.md)
- 提交：RED `aee94e4` → GREEN `1690774` → 关卡② RED `50599ce` → 修复 `58fd71a` → 文档（rebase 到含编辑器核心的 `develop` 之后的哈希；测试专家复核时的修复提交为 `df21115`，代码相同）

## 结果

`platform::save_file(path, size, read)`：同目录临时文件、1 MiB 分块写入、刷盘、替换；任何一步失败都保持目标文件不变并删除临时文件，返回 `SaveError` 与系统错误文本（UTF-8）。

| 后端 | 替换方式 | 正被读取的原文件 |
|---|---|---|
| POSIX | `rename`，保留原权限位 | 旧描述符继续读旧 inode |
| Win32 | ① `FileRenameInfoEx` + POSIX 语义（NTFS，Windows 10 1809+）② `MoveFileExW` ③ 原文件改名让位 → 移入新文件 → 删除旧文件（经典语义：FAT/exFAT、网络共享、Wine） | 旧句柄继续读旧内容；旧源关闭后不留残余文件 |

`tests/unit/test_save.cpp` 共 12 个用例（各平台 10 个，另有 POSIX 权限与符号链接、Windows 只读各自的用例）在 host 与 Wine 下都跑：新建、跨 1 MiB 分块替换、空文档、读失败保持原文件且无残留、目录不存在、替换正被读取的文件（含再次保存与关闭后无残留）、中文路径、POSIX 权限位。

## 关卡②（独立测试专家）

第一轮 FAIL：

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| B1 | Blocker | Windows：目标是文件夹时，第 ③ 条路径把文件夹改名让位并返回成功 | 动手前拒绝文件夹目标；第 ③ 条只用于普通文件、且失败原因是拒绝访问 / 共享冲突 |
| M1 | Major | Windows：只读目标走第 ③ 条后删不掉旧文件，留下永久 `.markdow-old` | 动手前拒绝只读目标（与系统行为一致） |
| M2 | Major | 经典语义下，上一次的 `.markdow-old` 尚未删除时，再次保存（另有源打开新文件）失败 | 让位文件名加递增序号，已存在则换下一个 |
| m1 | Minor | 崩溃遗留的同 pid 临时文件让保存永远失败 | 临时文件名加序号并在已存在时重试 |
| m2 | Minor | 临时 / 让位文件路径可能越过 MAX_PATH 却没有 `\\?\` 前缀 | `win32::sibling_path`，字符串测试 |
| m3 | Minor | 回滚失败时原文件只剩隐藏名 | 错误文本写明原文件现在的名字 |
| m4 | Minor | POSIX 符号链接被替换成普通文件 | 裁定为规格 S7：写入链接指向的真实文件，保留链接 |

复验 PASS：B1、M1、M2、m1、m2、m4 的复现用例在 host 与 Wine 下都通过且无残留（预埋 20 个旧临时文件与 40 个旧让位文件也不影响保存）；m3 经代码审阅。复验另记两条 Minor：悬空符号链接仍被替换为普通文件（S7 未覆盖，记录）；序号计数器在多线程同时保存时有数据竞争，已改为 `std::atomic`（首版只在 UI 线程保存）。

## 门禁

`scripts/test.sh` 43/43、中立检查 PASS；`scripts/test-windows.sh` 单测 99/99、Wine 冒烟 PASS。

## Windows 实机验证缺口

Wine 走的是第 ③ 条路径。第 ① 条（NTFS POSIX 语义替换）只能在 Windows 10/11 实机证明，列入 MD-019 内测清单：保存正在编辑的文件后继续编辑、撤销、再保存，确认文件内容与目录里无 `.markdow-tmp` / `.markdow-old` 残留。

## 不在范围

外部修改检测、只读文件提示、编码选择。
