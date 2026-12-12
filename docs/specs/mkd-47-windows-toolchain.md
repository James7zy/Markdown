# MKD-47 规格：MD-018 Windows x86-64 工具链、win32 后端与 Wine 冒烟（含 MD-057）

- 里程碑：M1 · Jira：MKD-47（MD-018），含 MKD-69（MD-057 Windows 内存采集最小部分）
- 关卡①：架构师批准（2026-12-12）
- 依据：[ADR-0001](../adr/0001-core-cpp23-zero-deps.md)、[ADR-0002](../adr/0002-platform-arch-layering.md)、[ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md)、[ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md)、[MKD-68 规格](mkd-68-results-row.md)

## 目标

1. **可复现的工具链，无需 root**：`scripts/bootstrap-toolchain.sh` 用 `apt-get download` + `dpkg-deb -x` 把 Ubuntu 24.04 的 MinGW-w64 GCC 13（posix 线程模型）、Wine 9.0 与 NSIS 解包到 `$MARKDOW_TOOLCHAIN`（默认 `~/.local/opt/markdow-toolchain`），并记录包版本清单。系统里已装的同名工具优先。
2. **交叉构建**：`cmake/mingw-w64.cmake` 工具链文件；`scripts/build-windows.sh` 构建到 `build-win/`，静态链接 libstdc++/libgcc/winpthread，产物不依赖 MinGW 运行库 DLL。
3. **win32 后端**（`src/platform/win32/platform_win32.cpp`，L1）：
   - `open_file_source`：`CreateFileW`（`GENERIC_READ`，共享 `READ | WRITE | DELETE`），`GetFileSizeEx`，拒绝非普通文件（目录、设备）；`read_at` 用 `ReadFile` + `OVERLAPPED` 偏移循环读满，处理短读。
   - 路径参数是 UTF-8，内部转 UTF-16；长度 ≥ 248（`CreateDirectoryW` 的上限 `MAX_PATH - 12`）的绝对路径加 `\\?\` 前缀；转换函数 `win32::to_win_path` 单独可测，因为 Wine 不强制 `MAX_PATH`（关卡② Major）。
   - `write_file`、`make_dirs`；`drop_file_cache` 返回 false（Windows 冷缓存由 MD-054 定义方法）。
   - `memory_stats`（MD-057）：`GetProcessMemoryInfo` + `PROCESS_MEMORY_COUNTERS_EX`，填 `peak_working_set_kib = PeakWorkingSetSize / 1024`、`private_usage_kib = PrivateUsage / 1024`，`peak_rss_kib` 为空。Windows 8 起 `PagefileUsage` 与 `PrivateUsage` 同为提交量；Wine 把 `PrivateUsage` 留为 0，此时改用 `PagefileUsage`（关卡② Minor 1）。
   - `os_name`：`RtlGetVersion` 的主/次/构建号（形如 `Windows 10.0.22631`；Wine 下照实记录 Wine 报告的版本）；`cpu_name`：`HKLM\HARDWARE\DESCRIPTION\System\CentralProcessor\0\ProcessorNameString`。
4. **Wine 冒烟**：`scripts/test-windows.sh` 交叉构建后在 Wine 下运行 `markdow-unit.exe` 与 64 KiB 夹具上的 `markdow-bench.exe check`（四类轨迹 PASS、`drop-edit` 故障被抓到），以及一次 `run` 行格式校验。首行打印工具链版本与 Wine 版本，作为留证。

## 非目标

GitHub Actions 等远端 CI（需推送权限与 Windows runner，记为验证缺口留在 MKD-47）；Windows 实机基线（MD-054）；原生构建（MD-055）；GUI（MD-013）；`FILE_SHARE_DELETE` 下的替换语义（MD-021）。

## 验收

| # | 条件 | 证据 |
|---|---|---|
| W1 | 在干净的 `$MARKDOW_TOOLCHAIN` 上，`bootstrap-toolchain.sh` 无需 sudo 完成，再次运行不重复下载 | 运行日志 |
| W2 | `build-windows.sh` 产出 PE32+ x86-64 的 `markdow-bench.exe`、`markdow-unit.exe`；`objdump -p` 显示只导入系统 DLL（无 `libstdc++-6.dll`、`libgcc_s_seh-1.dll`、`libwinpthread-1.dll`） | `test-windows.sh` 的 imports 步骤（`objdump -p` 的 DLL Name 与系统 DLL 白名单比对） |
| W3 | Wine 下 `markdow-unit.exe` 全部通过，包括 win32 字节源测试（与 posix 相同的 `test_file_source` 用例）与 `memory_stats_win32` | `test-windows.sh` 输出 |
| W4 | Wine 下 `markdow-bench.exe fingerprint` 与 host 相同（生成器跨平台确定）；`check --impl flat` 四类轨迹 PASS；`--fault drop-edit:10` 退出码 1 且首行 `FAIL flat` | `test-windows.sh` 输出 |
| W5 | Wine 下 `run` 产出的行 27 列，`peak_rss_kib=na`，两 Windows 内存列为正整数 | `test-windows.sh` 输出 |
| W6 | 中文路径与超过 260 字符的路径能被 `open_file_source` 打开；Windows 上长路径转换结果带 `\\?\` 前缀 | 单测 `file_source_unicode_and_long_path`（两个后端都跑）、`win_path_*`（Windows）；真实 `MAX_PATH` 行为由 Windows 实机验证（MD-054） |
| W7 | host 门禁不退化；win32 源文件只在 `src/platform/win32/` | `scripts/test.sh`；中立检查 |

## 可能的假阳性

- **测试在 Wine 里没真正运行**：`test-windows.sh` 必须检查 `markdow-unit.exe` 的退出码和“N tests, 0 failed”行，Wine 启动失败不能当作通过。
- **静态链接没生效**：只看构建成功不够，W2 用导入表判断。
- **单测里 posix 专属的断言**：`memory_stats_posix` 在 Windows 上要换成 `memory_stats_win32`，不能简单跳过让 Windows 上没有内存断言。
