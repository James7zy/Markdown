# MKD-46 切片报告：Windows 内测安装包（MD-019 第 1 部分）

- Jira：MKD-46（MD-019）· 规格 [docs/specs/mkd-46-windows-package.md](../specs/mkd-46-windows-package.md) · devlog [docs/devlog/mkd-46-windows-package.md](../devlog/mkd-46-windows-package.md) · 架构 [ADR-0005](../adr/0005-gui-win32-d2d.md) §8
- 提交：RED `de7f3f9` → GREEN `afe3771` → 关卡② RED `45f54c3` → 修复 `b95a1c7` → 文档（本提交）

## 结果

`scripts/package-windows.sh` 生成 `dist/`（不入库）：

| 文件 | 大小 | 内容 |
|---|---|---|
| `markdow-0.1.0-setup.exe` | 约 770 KB | NSIS 3 Unicode、64 位、简体中文；按用户安装到 `%LOCALAPPDATA%\Programs\markdow`，不需要管理员权限 |
| `markdow-0.1.0-portable.zip` | 约 820 KB | `markdow/markdow.exe` + `markdow/内测说明.txt` |

- 安装：程序、内测说明（UTF-8 BOM、CRLF）、卸载程序、开始菜单快捷方式；HKCU 卸载项（含 EstimatedSize、QuietUninstallString）；`markdow.md` ProgID 与 `.md` / `.markdown` 的“打开方式”，不改默认程序；版本资源。
- 运行中的 markdow（命名互斥体 `markdow.app.running`）会让安装 / 卸载提示先关闭；静默模式退出码 3、不做任何改动。
- 卸载只删除自己写入的内容，别的程序的 `.md` 关联保留。
- 冒烟（全新 Wine prefix + Xvfb）：预置别的程序关联 → 静默安装 → 文件、`cmp`、注册表、快捷方式 → 已安装程序新建、输入中文、另存为、字节校验 → 运行中卸载与重装被拒（退出码 3，无改动）→ 按 `QuietUninstallString` 卸载 → 无残留且别的程序关联不变。

## 门禁

`scripts/test.sh` 43/43、中立检查 PASS；`scripts/test-windows.sh` 单测 122/122、Wine 冒烟 PASS；`scripts/test-gui.sh` 91 步 0 失败；`scripts/package-windows.sh` PASS。

## 关卡②（独立测试专家）

第一轮 FAIL（1 Major、6 Minor），先写测试再修复，复验 PASS。

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| M1 | Major | markdow 运行时卸载会删掉卸载项却留下 exe（无法再从设置卸载）；运行时静默升级报告新版本，实际仍是旧文件 | 程序持有命名互斥体，安装 / 卸载在 `.onInit` 检查：交互提示重试 / 取消，静默退出码 3 且无改动（规格 P9） |
| m1 | Minor | Wine 菜单生成器在 Linux 主机留下指向已删除 prefix 的 `.desktop` 文件 | 冒烟时禁用 `winemenubuilder.exe` |
| m2 | Minor | 失败时临时目录不清理；trap 设置太晚；部分步骤在 `set -e` 下无 FAIL 信息退出 | trap 最先设置，清理 Xvfb、wineserver 与临时目录；补 FAIL 信息 |
| m3 | Minor | 冒烟不走真实的 `QuietUninstallString`；别的程序关联在安装后才预置 | 按 `QuietUninstallString` 卸载；安装前预置默认值与 `OpenWithProgids` |
| m4 | Minor | 内测说明引用 Linux 基准数字作产品承诺；没写反馈渠道；漏写查找阻塞、截断行列位置、卸载前关闭 | 逐条修正 |
| m5 | Minor | 安装程序没有版本资源 | `VIProductVersion` 与版本键 |
| m6 | Minor | GREEN 提交改了 RED 脚本里的图标路径（直接用 `src/app/win32/markdow.ico`，避免复制一份） | 记录 |

复验 PASS：安装到含空格与中文的路径并经 ProgID 打开文件；运行中静默卸载 / 升级退出码 3、文件与注册表不变；交互安装出现重试 / 取消，关闭 markdow 后重试继续；关闭后升级与卸载正常，用户文件保留；版本资源存在；内测说明为 UTF-8 BOM + CRLF。复验另记：`QuietUninstallString` 方式被拒时退出码仍为 0（规格 P9 已写明）；便携版运行同样会阻止安装与卸载。

## 实机验证缺口（只有 Windows 能证明）

SmartScreen 与下载标记（安装程序未签名）；“设置 > 应用”中的显示与卸载；“打开方式”列表的显示；`SHChangeNotify` 是否刷新资源管理器；用户选过“始终使用此应用”后再卸载的表现；完成页打开内测说明；运行中覆盖 / 删除 exe 的行为与 Wine 是否一致。

## 不在范围

代码签名、自动更新、文件图标关联、MSIX、ARM64 包。

## 合入后修复

- 在 `develop` 上重打包时冒烟偶发失败：“uninstall left uninstall.exe”。静默卸载程序把自己复制到 `%TEMP%` 运行，原 `uninstall.exe` 可能还被启动它的进程占用片刻，删除静默失败、安装目录留下。卸载段改为最多重试 10 秒（每 250 ms 一次）再删目录；修复后连续 3 次 `package-windows.sh` PASS。真实 Windows 上慢机器同样可能遇到这个竞态。
