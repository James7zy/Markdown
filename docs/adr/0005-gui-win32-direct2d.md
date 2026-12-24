# ADR-0005：首版 GUI 框架——Win32 + Direct2D/DirectWrite，编辑逻辑放在中立的 `src/editor/`

- 状态：已接受（2026-12-12，架构师裁定；用户授权“中间默认使用推荐答案”）
- 相关：[ADR-0001](0001-core-cpp23-zero-deps.md)、[ADR-0002](0002-platform-arch-layering.md)、[ADR-0003](0003-byte-source-and-absolute-memory-budget.md)、[ADR-0004](0004-first-release-requirements-and-acceptance.md) §5
- Jira：MD-013（MKD-52）关单时必须产出 GUI 框架 ADR（ADR-0004 §5）

## 背景

用户的目标是尽快得到“能装到 Windows 上初步体验”的版本（执行计划第 1 节的“Windows 源码内测切片”，出口为 MD-019）。GUI 需要满足：中文显示与微软拼音输入、100%/150%/200% 与跨显示器 DPI、超过内存的文件只渲染可见窗口、零第三方依赖（ADR-0001）、在 Linux host 上用 MinGW-w64 交叉编译并能在 Wine 下冒烟。

候选：

| 方案 | 结论 |
|---|---|
| Win32 + GDI（`ExtTextOutW`） | 实现最少；但 CJK 字体回退、高 DPI 下的度量与点击定位都要自己处理，后续还要换 |
| **Win32 + Direct2D / DirectWrite** | 系统组件，不算第三方；自带字体回退、ClearType、按 DPI 度量与点击测试（`HitTestPoint` / `HitTestTextPosition`）；MinGW-w64 自带头文件与导入库 |
| Qt / wxWidgets / Dear ImGui | 第三方依赖，违反 ADR-0001；ImGui 的中文输入法支持弱 |
| WinUI 3 / XAML | 需要 MSVC 与 C++/WinRT 工具链，无法在 Linux host 交叉编译 |

## 决策

1. **窗口与输入**：原生 Win32（`RegisterClassExW`、消息循环、菜单与加速键表）。输入法用 IMM32：在 `WM_IME_STARTCOMPOSITION` / 光标移动时调用 `ImmSetCompositionWindow` 与 `ImmSetCandidateWindow` 把组字窗定位到光标；上屏文字经 `WM_CHAR`（UTF-16，处理代理对）进入编辑器。2026-12-23 修订：上屏文字改由窗口处理 `WM_IME_CHAR` 后原样插入，不再转成 `WM_CHAR`，以便与键盘字符区分（MKD-75c）。首版只验收微软拼音（ADR-0004 §5）；TSF 留到有证据需要时。
2. **文本渲染**：Direct2D（`ID2D1HwndRenderTarget`）+ DirectWrite。每个可见行建一个 `IDWriteTextLayout`，只为可见窗口取字节（`TextBuffer::read`），与文件大小无关。默认字体 `Consolas`，CJK 由 DirectWrite 系统回退（`Microsoft YaHei`）。
3. **DPI**：清单声明 per-monitor v2；`WM_DPICHANGED` 时按建议矩形调整窗口并重建与 DPI 相关的资源。
4. **对话框**：`GetOpenFileNameW` / `GetSaveFileNameW`（`.md` 过滤器、长路径）、`FindTextW`（非模态查找）、`MessageBoxW`；跳到行用一个内存模板对话框。清单启用 Common Controls v6。
5. **分层**：
   - `src/editor/`（L3，OS 中立，纳入 `check-neutrality.sh`）：`Editor` 持有 `TextBuffer`，负责光标与选区（字节偏移，始终落在 UTF-8 字符边界）、按字符/行/页移动、输入与删除、撤销/重做、查找、跳到行、换行风格检测与粘贴换行归一、脏标记。全部在 Linux host 上单元测试。
   - `src/app/win32/`（L4，Windows 专属）：窗口、消息分派、渲染、剪贴板、文件对话框、输入法。只做“把 Win32 事件翻译成 `Editor` 命令、把 `Editor` 状态画出来”，不含编辑逻辑。
   - 文件保存走 L1 平台接口（`src/platform/`），语义见 MD-021 切片。
6. **线程**：首版 UI 单线程。打开文件时同步扫描建立行统计（Piece Tree 的 `load`）；后台可取消扫描属于 MD-008。
7. **验证**：
   - 编辑逻辑：host 单元测试（严格 RED→GREEN）。
   - GUI 外壳：Wine + Xvfb 冒烟——程序提供 `--self-test <脚本>` 模式，按脚本发送真实窗口消息（打开、输入、撤销、保存、退出），核对保存的字节；同时截图留证。
   - 输入法、DPI、剪贴板与真实字体效果：Wine 不能证明，在 Jira 标为 `Verification Gap`，由用户在 Windows 11 实机按 MD-013 / MD-015 的清单验收。
8. **打包**（MD-019）：NSIS 生成按用户安装、无需管理员权限的安装包（`%LOCALAPPDATA%\Programs\markdow`，开始菜单快捷方式、卸载程序），另附便携 zip。NSIS 由 `scripts/bootstrap-toolchain.sh` 解包，Linux 上直接生成。

## 后果

- 零第三方依赖保持不变；只链接系统 DLL（`d2d1`、`dwrite`、`imm32`、`comdlg32`、`user32`、`gdi32`、`ole32`、`shell32`）。 2026-12-23 补充：另链接 `advapi32`、`dwmapi`、`uxtheme`，后两者用于标题栏与滚动条跟随系统主题（MKD-73d）。
- 编辑逻辑全部可在 host 测试；Windows 外壳很薄，Wine 冒烟能覆盖消息流与保存结果，覆盖不到的输入法与 DPI 明确记为验证缺口。
- 以后换渲染（如 GPU 文本、富文本预览 MD-014）只动 `src/app/win32/`。
- 后续 Linux / macOS 外壳以 `src/app/<平台>/` 方式加入，复用 `src/editor/`。
