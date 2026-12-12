# MKD-46 规格：Windows 内测安装包（MD-019 第 1 部分）

- Jira：MKD-46（MD-019）· 架构：[ADR-0005](../adr/0005-gui-win32-d2d.md) §8（NSIS 按用户安装）
- 前置：MKD-52 Win32 外壳已合入 `develop`。

## 目标

把 `markdow.exe` 交付成用户可以在 Windows 10/11 x64 上直接安装、使用、卸载的内测包，不需要管理员权限。

## 交付物（`dist/`，不入库）

| 文件 | 内容 |
|---|---|
| `markdow-<版本>-setup.exe` | NSIS 3 Unicode、64 位安装程序（`Target amd64-unicode`），简体中文界面 |
| `markdow-<版本>-portable.zip` | `markdow/markdow.exe` + `markdow/内测说明.txt` |

版本号取自 `CMakeLists.txt` 的 `project(markdow VERSION …)`。

## 要求

- P1 按用户安装到 `%LOCALAPPDATA%\Programs\markdow`，`RequestExecutionLevel user`，不写 HKLM。
- P2 安装内容：`markdow.exe`、`内测说明.txt`（CRLF、UTF-8 BOM）、`uninstall.exe`；开始菜单快捷方式；卸载项写入 `HKCU\…\Uninstall\markdow`（DisplayName、DisplayVersion、Publisher、UninstallString、QuietUninstallString、InstallLocation、DisplayIcon、NoModify、NoRepair、EstimatedSize）。
- P3 “打开方式”：在 HKCU 注册 `markdow.md` ProgID 与 `Applications\markdow.exe`，并把它加入 `.md` / `.markdown` 的 `OpenWithProgids`；**不**抢占默认程序。安装与卸载后调用 `SHChangeNotify(SHCNE_ASSOCCHANGED)`。
- P4 卸载删除 P1–P3 写入的全部文件、快捷方式与注册表项，不删除用户文档，不删除别的程序的 `.md` 关联。
- P5 静默参数：`/S` 安装、卸载均可无人值守（供冒烟测试与用户脚本）。
- P6 `scripts/package-windows.sh`：交叉构建 → 暂存 → `makensis` → 便携 zip → Wine 下冒烟（静默安装 → 文件与 `cmp` 校验 → 卸载项与版本 → 已安装的程序跑一次 `--self-test` 最小脚本 → 静默卸载 → 无残留文件与注册表项）。最后打印 `PASS: Windows packages built and install/uninstall checked under Wine`。
- P7 `scripts/bootstrap-toolchain.sh` 解包 `nsis`、`nsis-common`；脚本优先用系统 `makensis`。
- P8 内测说明覆盖：功能范围、快捷键、已知限制、Windows 实机验证清单（输入法、高 DPI、点击定位、剪贴板与其它程序互通、保存覆盖正在打开的文件、大文件）、反馈方式、卸载方法。

## 不在范围

代码签名（SmartScreen 会提示“未知发布者”，内测说明写明处理方法）、自动更新、文件图标关联、MSIX、ARM64 包。

## 验收

`scripts/test.sh`、`scripts/test-windows.sh`、`scripts/test-gui.sh`、`scripts/package-windows.sh` 全部 PASS；关卡② 独立测试 PASS。

## 关卡② 补充

- P9 `markdow.exe` 运行期间持有命名互斥体 `markdow.app.running`。安装程序与卸载程序启动时检查它：交互模式提示“请先关闭 markdow”（重试 / 取消）；静默模式以退出码 3 结束，不改动任何文件与注册表（按 `QuietUninstallString` 运行时，卸载程序先把自己复制到 `%TEMP%` 再执行，调用方看到的退出码是 0，只有 `_?=` 方式能看到 3）。互斥体名称对安装版与便携版相同，任一 markdow 在运行都会阻止安装与卸载。
- P10 冒烟测试按“设置 > 应用”的方式卸载（执行 `QuietUninstallString`），并在安装前预置另一程序的 `.md` 默认值与 `OpenWithProgids` 项，安装与卸载后都保持不变；Wine 的菜单生成器被禁用，不在 Linux 主机留下菜单项。
- P11 安装程序带版本资源（ProductVersion = 项目版本）。
