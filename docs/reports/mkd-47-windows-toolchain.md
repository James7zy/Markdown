# MKD-47 切片报告：MD-018 Windows 工具链、win32 后端与 Wine 冒烟（含 MKD-69 MD-057）

- Jira：MKD-47（MD-018）、MKD-69（MD-057）· 规格 [docs/specs/mkd-47-windows-toolchain.md](../specs/mkd-47-windows-toolchain.md) · devlog [docs/devlog/mkd-47-windows-toolchain.md](../devlog/mkd-47-windows-toolchain.md)
- 提交：RED `7669825` → GREEN `ce77f3c` → 关卡② RED `ceceaeb` → 修复 `1c50141` → 文档（本提交）

## 结果

- **工具链无需 sudo**：`scripts/bootstrap-toolchain.sh` 用 `apt-get download` + `dpkg-deb -x` 把 15 个 Ubuntu 24.04 包解包到 `~/.local/opt/markdow-toolchain`，记录 `packages.txt`；再次运行不重复下载。版本：MinGW-w64 GCC 13.2.0（posix）、binutils 2.41.90、mingw-w64 11.0.1、Wine 9.0、NSIS 3.09。系统里装了同名工具时优先用系统的。
- **交叉构建**：`cmake/mingw-w64.cmake` + `scripts/build-windows.sh`，静态链接；两个 exe 只导入 `KERNEL32`、`ADVAPI32`、`msvcrt`。
- **win32 后端**：`CreateFileW`（共享读/写/删除）+ `ReadFile` 定位读；UTF-8 路径转 UTF-16，长度 ≥ 248 加 `\\?\`（UNC 为 `\\?\UNC\`）；`GetProcessMemoryInfo` 填 `peak_working_set_kib`、`private_usage_kib`；`RtlGetVersion` 版本号；注册表 CPU 名称。
- **Wine 冒烟**：`scripts/test-windows.sh` 依次检查导入表、`markdow-unit.exe`（以退出码和汇总行判定）、生成器指纹与 host 相同（`e6420e8688052183`）、四类轨迹 PASS、植入故障被抓到、`run` 行 27 列且 Windows 内存列为正整数。

## 门禁

- `scripts/test.sh`：`100% tests passed, 0 tests failed out of 38`，`neutrality check: PASS`。
- `scripts/test-windows.sh`：`unit: 74 tests, 0 failed`、`bench: fingerprint e6420e8688052183, 4 traces PASS, planted fault caught`、`run: os=Windows 10.0.19043; 27 columns with Windows memory`、`PASS: Windows smoke under Wine`。

ADR-0002 §3 规定每个 Delivery 切片的必需门禁包括 Windows 交叉构建与 Wine 单测；从本切片起 `scripts/test-windows.sh` 是必需门禁。

## 关卡②（独立测试专家）

首轮 W1–W7 通过（W1 用假 `apt-get` 证明不下载、不需 sudo；W2 去掉 `-static` 时脚本确实失败；Wine 起不来或单测失败时脚本确实失败）。发现：

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| 1 | Major | Wine 不强制 `MAX_PATH`，去掉 `\\?\` 前缀后 W6 仍通过，长路径证据是假阳性 | 先写 RED：Windows 专属单测直接检查 `to_win_path` 的结果字符串；修复后用“阈值改回 260”的变异验证测试会失败 |
| 2 | Minor | `PrivateUsage` 为 0 时退回 `PagefileUsage`，规格没写 | 写进规格：Windows 8 起两者同为提交量，Wine 只填后者 |
| 3 | Minor | `CreateDirectoryW` 上限 248，阈值 260 会让 248–259 的目录失败 | 阈值改为 248 |
| 4 | Minor | `cpu_name` 只去掉前导空格 | 两端都去掉 |

复验（`1c50141`）：通过。去掉前缀与阈值改回 260 两种变异都会让 Wine 下单测失败；248–259 的目录路径带前缀且 `make_dirs` 成功。无新发现。

## 架构师评审

通过。平台代码只在 `src/platform/win32/`；测试中的 `_WIN32` 只用于选择平台专属断言，不在 L2/L3。

## 已知缺口（Verification Gap）

- **远端 CI**：MKD-47 原文要求“Windows CI”。本切片交付的是本地可复跑的交叉构建与 Wine 门禁；GitHub Actions 需要推送权限与 Windows runner，未做，MKD-47 保持 In Progress。
- **真实 Windows**：`MAX_PATH`、`PrivateUsage` 真实取值、`FILE_SHARE_DELETE` 语义只能在 Windows 实机证明（MKD-70 MD-054、MKD-44 MD-021）。
- Wine 报告的 OS 是 `Windows 10.0.19043`，不是 Windows 11。

## 下一步

MKD-59 MD-006 Piece Tree。
