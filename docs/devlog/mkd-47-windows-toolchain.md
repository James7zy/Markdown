# devlog：Windows 交叉工具链、win32 后端与 Wine 冒烟（MKD-47、MKD-69）

报告：[docs/reports/mkd-47-windows-toolchain.md](../reports/mkd-47-windows-toolchain.md)

## 用法

```sh
scripts/bootstrap-toolchain.sh   # 一次：解包 MinGW-w64、Wine、NSIS 到 ~/.local/opt/markdow-toolchain（无需 sudo）
scripts/build-windows.sh         # 交叉构建到 build-win/
scripts/test-windows.sh          # 交叉构建 + Wine 冒烟，最后一行 PASS 才算通过
source scripts/windows-env.sh    # 交互使用：PATH 中有 x86_64-w64-mingw32-*，$WINE 指向 wine
"$WINE" build-win/markdow-unit.exe
```

## 工作原理

- **解包而非安装**：Ubuntu 的 MinGW-w64 GCC 可以从任意前缀运行（按自身位置找 `lib/gcc`）。Wine 的 Debian 打包有两处写死路径：`wineserver` 包装脚本指向 `/usr/lib/wine/wineserver64`（脚本把它换成指向解包副本的符号链接），以及从 `/usr/x86_64-w64-mingw32/lib` 加载 `zlib1.dll`（`windows-env.sh` 用 `WINEDLLPATH` 指过去）。`WINEPREFIX` 放在工具链目录里，与用户自己的 Wine 配置隔离。
- **静态链接**：工具链文件设置 `-static`，exe 不依赖 `libstdc++-6.dll` 等运行库；`test-windows.sh` 用 `objdump -p` 的导入表核对。
- **字节源**：`CreateFileW(GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE)`，`ReadFile` 带 `OVERLAPPED` 偏移，循环读满，读到 0 字节视为失败（文件被截短）。
- **长路径**：`win32::to_win_path` 先 `GetFullPathNameW` 规范化（处理 `/`、`.`、`..`、相对路径），长度 ≥ 248 时加 `\\?\`。不依赖系统的 LongPathsEnabled 策略。
- **内存**：`PROCESS_MEMORY_COUNTERS_EX` 的 `PeakWorkingSetSize`（驻留峰值）和 `PrivateUsage`（提交量，不是驻留内存）。Wine 不填 `PrivateUsage`，此时用同义的 `PagefileUsage`。

## 验证证据

见报告“门禁”与“关卡②”两节。
