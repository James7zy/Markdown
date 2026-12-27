# MKD-92 第 2 片 · 保存进度与取消

[验收报告](../reports/mkd-92-save-progress.md) · [规格](../specs/mkd-92-save-progress.md)

`DocumentSave` 写出并核对，`MainWindow::save_behind()` 停用窗口、运行消息循环并显示进度。检查：`markdow-starts` 的 `saving` 组；自检步骤 `slow-save 毫秒 [fail]`、`save-meanwhile 动作`、`expect-save-meanwhile`。

## 经验

- **自动弹出的对话框不能把焦点放在有后果的按钮上。** 用户正在打字，下一个空格就会按下它。
- **先量再下结论。** 大文件检查在 Wine 中报告停顿，起初以为是刷盘拖住了整个 Wine，测量后否定；真正原因是没有窗口管理器时，Wine 关闭任何对话框都固定要 2 秒，与 markdow 无关。
- **Windows 上的测试夹具要考虑共享方式。** `platform::write_file` 要求独占，文件正被核对时会失败；仍开着的临时文件也会让目录清理失败。
- **回调里的异常会越过清理代码。** 平台层的保存函数按返回值清理，传给它的读取回调因此不能抛出异常。
