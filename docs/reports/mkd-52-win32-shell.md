# MKD-52 切片报告：Win32 外壳（首版可用 GUI）

- Jira：MKD-52（MD-013 Win32 外壳）、MKD-27（MD-039 输入法）、MKD-50（MD-015 第 2 部分：编辑集成）
- 规格 [docs/specs/mkd-52-win32-shell.md](../specs/mkd-52-win32-shell.md) · devlog [docs/devlog/mkd-52-win32-shell.md](../devlog/mkd-52-win32-shell.md) · 架构 [ADR-0005](../adr/0005-gui-win32-d2d.md)
- 提交：RED `61be950` → GREEN `ad5c220` → 关卡② RED `80aaa67` → 修复 `f31f5b1`、`99d01b6` → 文档（本提交）

## 结果

`markdow.exe`（L4，`src/app/win32/`，约 1600 行）：Direct2D/DirectWrite 文本视图、菜单与快捷键、IMM32 输入法（组合窗口跟随光标）、剪贴板（CF_UNICODETEXT）、非模态查找、跳到行、拖放打开、新建 / 打开 / 保存 / 另存为（`platform::save_file`）、未保存提示（关闭、新建、打开、注销 / 重启）、缩放、自动换行、状态栏（行列、编码、换行风格、大小、换行状态、已修改）、PerMonitorV2 DPI、长路径清单。编辑逻辑全部经 `src/editor`。

- 只导入系统 DLL（`test-gui.sh` 白名单检查）；静态链接，单文件约 2.9 MB。
- `--self-test SCRIPT LOG`：脚本语言驱动真实窗口消息（输入、按键、菜单命令、剪贴板、查找、打开 / 保存、断言文本 / 文件 / 光标 / 选区 / 标题 / 提示 / 布局宽度、截图）。
- `scripts/test-gui.sh`：交叉构建 → Wine + Xvfb 下跑 `scripts/gui-selftest.txt`（91 步：中文与 emoji 输入、撤销重做、复制粘贴、查找、CRLF、保存再打开、拒绝 UTF-16 与二进制、100 MiB 文件打开编辑并覆盖保存、超长行、会话结束提示）→ 截图 `build-win/gui-shots/`；带看门狗，崩溃不会挂起。

## 门禁

`scripts/test.sh` 43/43、中立检查 PASS；`scripts/test-windows.sh` 单测 122/122、Wine 冒烟 PASS；`scripts/test-gui.sh` 91 步 0 失败。

## 关卡②（独立测试专家）

第一轮 FAIL（1 Blocker、1 Major、11 Minor），先写测试再修复，复验 PASS。

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| B1 | Blocker | 超过 64 KiB 的 ASCII 行（打开或粘贴）让 Wine 的 DirectWrite 16 位计数溢出崩溃，未保存内容丢失 | 换行时排版上限 32 KiB；不换行时只排版约三个窗口宽度（另发现 Wine 对超过约 16k 像素宽的字形串不绘制）；`expect-max-layout-width` 断言 |
| M1 | Major | 注销 / 重启不处理 `WM_QUERYENDSESSION`，未保存更改静默丢失 | 与关闭窗口同样询问，“取消”阻止会话结束；自检 `answer`、`expect-endsession` |
| m | Minor | 剪贴板 `GlobalLock` 未检查、写入失败时剪切仍删除文字 | 检查；失败时不删除并提示 |
| m | Minor | 粘贴先整体转换再判断 64 MiB | 先按块大小拒绝 |
| m | Minor | 拖动滚动条与设置位置的比例不一致，短文件滑块回跳 | 两处同一比例 |
| m | Minor | 精密触控板小于 120 的滚轮增量不滚动 | 累积余数 |
| m | Minor | `CreateTextFormat` / `CreateTextLayout` 未检查；设备重建后不重绘 | 检查（缩放失败保留原字号，启动失败则窗口创建失败）；重建后重绘 |
| m | Minor | 退回路径强制不换行时状态栏仍显示“自动换行” | 显示实际状态 |
| m | Minor | 自检 `new` 步骤绕过菜单命令，标题不更新 | 走 `ID_FILE_NEW` |
| m | Minor | 退回路径点击测试二次复杂度（两行 6 万字符间上下移动卡 4 秒） | 不换行排版上限后约束到窗口宽度 |
| m | Minor | 无水平滚动；截图无选区高亮；双击选词与编码拒绝规则在 L4 | 记为已知缺口 |

复验 PASS：65535 / 65536 / 70000 字节与 1 MiB 单行打开约 3 秒无崩溃；粘贴 7 万字符行不崩溃；截断行省略号之后的查找、选区、End、输入、上下移动、保存撤销重做 50 步全部通过；会话结束的取消 / 保存 / 不保存三种回答正确；100 MiB 文件覆盖保存后字节精确。复验另记 Minor：截断行上下移动时列被限制在可见部分；省略号之后的光标画在屏幕外（同属无水平滚动）；未调用 `ShutdownBlockReasonCreate`，Windows 11 是否等待提示框需实机验证；启动时字体格式失败会从窗口回调抛异常（已改为窗口创建失败）。

## 实机验证缺口（Wine 无法证明，列入内测清单）

- 微软拼音等输入法的组合 / 候选窗口位置（Wine 不内联显示组合串）。
- DirectWrite 真实点击测试与自动换行：Wine 的 HitTest 系列是桩，冒烟只覆盖等宽估算的退回路径。
- 超长行在真实 DirectWrite 下的表现。
- 100/150/200% DPI 切换与跨显示器移动。
- Consolas / 微软雅黑渲染（Wine 下菜单与 emoji 显示为方框）。
- 与其它程序的剪贴板互通；查找对话框与模态对话框的交互；注销 / 重启时的保存提示。
- NTFS 上保存的第 ① 条（POSIX 语义替换）路径；性能体感。

## 已知缺口（后续切片）

- 不换行时没有水平滚动：长行只显示约三个窗口宽度，光标可以在屏幕外。
- 双击选词与 UTF-16 / NUL 拒绝规则写在 L4，宿主测试覆盖不到，后续移入 `src/editor`（ADR-0002）。
- 撤销按每次按键计；查找同步、不可取消（MD-010）。
- 截图证据里没有选区高亮画面（选区行为由断言覆盖）。

## 合入后修复

- 合入 `develop` 后在主工作目录交叉构建失败：已有的 `build-win/` 在加入 RC 语言之前配置过，`CMAKE_RC_FLAGS_INIT` 只在首次配置时生效，缓存里的 windres 参数为空，windres 找不到不带后缀的 gcc。`cmake/mingw-w64.cmake` 改为每次配置都强制写入缓存；旧缓存（RED：`FAILED: markdow.rc.res`）与全新目录都能构建，四个门禁脚本全部 PASS。
