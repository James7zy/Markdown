# MKD-44 切片报告（第 1 部分）：原子保存 `platform::save_file`

- Jira：MKD-44（MD-021 Windows 文件契约，本切片只做保存与替换）· 规格 [docs/specs/mkd-44-save.md](../specs/mkd-44-save.md) · devlog [docs/devlog/mkd-44-save.md](../devlog/mkd-44-save.md)

## 结果

`platform::save_file(path, size, read)`：同目录临时文件、1 MiB 分块写入、刷盘、替换；任何一步失败都保持目标文件不变并删除临时文件，返回 `SaveError` 与系统错误文本（UTF-8）。

| 后端 | 替换方式 | 正被读取的原文件 |
|---|---|---|
| POSIX | `rename`，保留原权限位 | 旧描述符继续读旧 inode |
| Win32 | ① `FileRenameInfoEx` + POSIX 语义（NTFS，Windows 10 1809+）② `MoveFileExW` ③ 原文件改名让位 → 移入新文件 → 删除旧文件（经典语义：FAT/exFAT、网络共享、Wine） | 旧句柄继续读旧内容；旧源关闭后不留残余文件 |

`tests/unit/test_save.cpp` 8 个用例（POSIX 7 + 权限 1）在 host 与 Wine 下都跑：新建、跨 1 MiB 分块替换、空文档、读失败保持原文件且无残留、目录不存在、替换正被读取的文件（含再次保存与关闭后无残留）、中文路径、POSIX 权限位。

## 门禁

`scripts/test.sh` 43/43、中立检查 PASS；`scripts/test-windows.sh` 单测全部通过。

## Windows 实机验证缺口

Wine 走的是第 ③ 条路径。第 ① 条（NTFS POSIX 语义替换）只能在 Windows 10/11 实机证明，列入 MD-019 内测清单：保存正在编辑的文件后继续编辑、撤销、再保存，确认文件内容与目录里无 `.markdow-tmp` / `.markdow-old` 残留。

## 不在范围

外部修改检测、只读文件提示、编码选择。
