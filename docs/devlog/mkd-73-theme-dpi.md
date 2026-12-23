# MKD-73d · 明暗主题与 DPI：用法与原理

[验收报告](../reports/mkd-73-theme-dpi.md) · [规格](../specs/mkd-73-theme-dpi.md) · [产品验收](../specs/mkd-73-compact-window.md) · [73a 状态栏](mkd-73-status-bar.md)

## 用法

- 窗口跟随 Windows 的“设置 > 个性化 > 颜色 > 应用模式”显示浅色或深色。运行中切换设置，窗口随之改变，不需要重启。
- 正文、阅读模式的样式文字、状态栏、标题栏和滚动条跟随主题；菜单和对话框保持浅色。
- 当时不能在 markdow 内单独选择主题，MKD-78a 已加入。
- 首次打开的窗口按显示器的缩放比例放大，不会超出屏幕的可用区域。

## 原理

- **调色板**：`text_view.cpp` 中有浅色和深色两组颜色。`TextView::set_dark` 在主题变化时丢弃绘图设备并请求重绘，下次绘制用新颜色重建画笔和排版。设备丢失时走的也是这条路径。
- **读取设置**：`MainWindow::apply_theme` 读取注册表中的 `AppsUseLightTheme`，读不到时用浅色。窗口创建时调用一次，之后每次收到 `WM_SETTINGCHANGE` 再调用。
- **系统部件**：标题栏通过 DWM 的沉浸式深色属性切换，滚动条通过 `SetWindowTheme` 切换。系统不支持时保持浅色。
- **重绘**：窗口只缩小、或只有 DPI 改变而大小不变时，Windows 不会要求重绘，旧画面会留在窗口上。现在两种情况都主动请求重绘。

## 验证

- GUI 自检（`scripts/gui-selftest.txt` 的 MKD-73d 一节）把主题值写入单独的测试注册表键，再发送 `WM_SETTINGCHANGE`，读回画笔的实际颜色并计算对比度。`scripts/test-gui.sh` 另外检查深色截图的像素。
- 自检发送带建议矩形的 `WM_DPICHANGED`，在 96、144、192 DPI 下检查画面范围、状态栏入口和文末光标。其中“只有 DPI 改变”的一步在加入重绘之前会失败。
- Wine 在窗口缩小时总会重绘，因此缩小后的重绘请求在 Wine 中看不出差别。真实缩放、跨屏移动、标题栏与滚动条的深色效果需 Windows 11 实机记录。
