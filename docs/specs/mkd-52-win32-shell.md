# MKD-52 规格：首版 Win32 外壳（源码编辑窗口）

- Jira：MKD-52（MD-013 Windows 窗口 / 输入探针）、MKD-27（MD-039 文本显示与软换行）、MKD-50（MD-015 编辑集成，第 2 部分）
- 依据：[ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md) §4–§6、[ADR-0005](../adr/0005-gui-win32-direct2d.md)、编辑器核心 [mkd-50-editor-core](mkd-50-editor-core.md)、保存 [mkd-44-save](mkd-44-save.md)

## 目标

`markdow.exe`：一个能新建、打开、输入（含中文输入法）、粘贴、撤销 / 重做、查找、跳行、保存、另存为并重新打开 Markdown 源文件的 Windows 窗口程序。编辑逻辑全部来自 `src/editor/`；本切片只写 Win32 外壳（`src/app/win32/`，L4）。

## 范围

- 窗口：菜单（文件 / 编辑 / 视图 / 帮助，中文）、ADR-0004 §5 快捷键表、标题栏“*文件名 - markdow”、状态栏（行、列、换行风格、字节数、换行模式、已修改）。
- 渲染：Direct2D + DirectWrite，只为可见行读取字节；软换行默认开，可在“视图”中关闭；超过 64 KiB 的行只显示前 64 KiB 且不换行（行尾加“…”）；字体按 Consolas → Cascadia Mono → Noto Sans Mono CJK SC → DejaVu Sans Mono → Courier New 取第一个已安装的，中文由系统回退；Ctrl+滚轮 / Ctrl+0 缩放。
- 输入：WM_CHAR（含代理对）、IMM32 组字窗与候选窗跟随光标；方向键、Home/End、PgUp/PgDn、Ctrl+方向键按单词、Shift 扩展选区、鼠标点击 / 拖选 / 双击选词、滚轮与滚动条。
- 剪贴板：CF_UNICODETEXT；复制 / 剪切 > 64 MiB 拒绝并提示。
- 文件：打开 / 另存为对话框（`.md` 过滤、覆盖确认）、拖放打开、命令行参数打开；关闭、新建、打开前询问是否保存；按 [MKD-64](mkd-64-text-input.md) 拒绝 UTF-16/32 BOM、非法 UTF-8 及任意位置的 NUL，保留原文和路径；保存走 `platform::save_file`，失败时原文件不变、文档保持未保存并提示是否另存为。
- 查找：非模态“查找”对话框（区分大小写、方向）、F3 / Shift+F3；跳到行对话框。
- DPI：清单声明 PerMonitorV2，`WM_DPICHANGED` 重新排版。
- 点击测试：光标位置、点击定位、上下移动与选区高亮用 DirectWrite 的 `HitTestTextPosition` / `HitTestPoint` / `HitTestTextRange`。启动时探测一次；不可用时（Wine 9 中三者都是桩）退回等宽网格估算（CJK 计 2 格、制表符 4 格），同时关闭软换行。Wine 冒烟覆盖的是退回路径；DirectWrite 路径列入实机验证缺口。
- 自测：`markdow.exe --self-test 脚本 日志` 按脚本发送真实窗口消息并核对结果，退出码 0 为通过；`scripts/test-gui.sh` 在 Wine + Xvfb 下运行并截图。

## 验收

- G1 `scripts/test-gui.sh` 输出 `PASS: GUI self-test under Wine`：脚本覆盖新建、输入中英文与 emoji、换行、退格、撤销 / 重做、选区与剪切 / 粘贴（CRLF 归一）、查找与 F3、跳行、另存为、保存后重新打开核对字节、CRLF 文件保持 CRLF、UTF-16 与二进制文件被拒、保存失败（目录不存在）后原状态不变、保存到正在读取的原文件后继续编辑与撤销。
- G2 截图留证（Xvfb）：中文可见、选区高亮、状态栏。
- G3 `markdow.exe` 只导入系统 DLL（`test-gui.sh` 检查白名单，不区分大小写）。
- G4 `scripts/bootstrap-toolchain.sh` 同时解包 Xvfb 与 Wine 字体；`windres` 用 posix 版 gcc 预处理；版本号与提交号写入生成的 `version.h`。
- 门禁：`scripts/test.sh`、`scripts/test-windows.sh`、`scripts/test-gui.sh`。
- Wine 不能证明的项（微软拼音、真实 DPI 切换、Windows 字体效果、剪贴板与其他程序互通）在 Jira 记为 `Verification Gap`，由用户在 Windows 11 实机验收（见报告的清单）。

## 不在范围

Markdown 预览与语法高亮；后台建索引（MD-008）；外部修改检测（MD-021 其余部分）；安装包（MD-019，下一切片）。

## 关卡② 补充（第一轮发现后写入）

- 超长行：自动换行时一行最多排版 32 KiB（Wine 的 DirectWrite 超过 65535 个 UTF-16 单元会崩溃）；不换行时只排版约三个窗口宽度的文字，其后显示“  …”（没有水平滚动，多排版看不见，Wine 对超过约 16k 像素宽的字形串不绘制）。光标与选区可以落在省略部分，状态栏照常显示行列。
- 注销、重启或系统更新结束会话时（`WM_QUERYENDSESSION`），有未保存更改就像关闭窗口一样询问；选“取消”阻止会话结束。
- 剪贴板：写入失败时剪切不删除文字；粘贴先按剪贴板块大小拒绝超过 64 MiB 的内容，再做转换。
- 状态栏的“自动换行 / 不换行”显示实际生效的状态。
