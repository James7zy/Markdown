# MKD-44 devlog：原子保存

- 先写 POSIX 版：同目录临时文件 → 分块写 → `fsync` → `rename`。`rename` 替换目标时，打开着的描述符仍指向旧 inode，Piece Tree 可以继续读旧字节。
- Win32 第一版只用 `FileRenameInfoEx`（POSIX 语义）和 `MoveFileExW`。Wine 下“替换正被读取的文件”失败，错误为 Access denied：Wine 不支持该信息类，`MoveFileExW` 又按经典语义拒绝替换仍打开的文件。真实 NTFS（Windows 10 1809+）走第一条路径即可，但 FAT/exFAT U 盘和网络共享同样是经典语义。
- 补第三条路径：所有句柄都共享 DELETE 时允许给打开着的文件改名，于是先把原文件改名到隐藏名，再移入新文件并删除旧文件（它在旧源关闭后消失）；第二步失败就把原文件改回原名。测试加了“旧源关闭后目录里只剩目标文件”。
- Windows 测试用路径必须用 `u8string()` 转 UTF-8；`path::string()` 在 MinGW 下按 ANSI 代码页转换，中文会丢。
