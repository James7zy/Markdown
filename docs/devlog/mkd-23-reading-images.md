# MKD-23 · 阅读视图中的本地图片

[验收证据](../reports/mkd-23-reading-images.md) · [本片规格](../specs/mkd-23-reading-images.md) · [ADR-0014](../adr/0014-markdown-resources.md) · [图片策略](../specs/mkd-15-images.md)

0.1.5 的第六步，也是阅读模式的最后一块：已保存的文档在阅读模式下显示同目录里的 PNG 和 JPEG 图片。

## 怎么用

- 保存文档后按 Ctrl+/。`![猫](images/cat.png)` 会显示为 `[猫]`，图片画在它下面一行。
- 图片按原始像素显示，每 20 像素占一行，随 Ctrl+滚轮缩放。
  - 宽于 640 的图片缩到 640，窗口太窄时继续缩小。
  - 一张图最多占 24 行，更高的图片会等比缩小。
- 以下情况只显示 `[替代文字]`，不弹出提示：
  - 未保存的新文档；
  - 远程图片，或文档目录之外的图片；
  - 文件缺失或损坏，或超过单张上限（8 MiB 文件、8192 边长、800 万像素）；
  - 超过整页上限（64 张、64 MiB 像素、128 次加载）。
- 图片所在的空行是正文的一部分：复制会得到空行，光标可以停在空行上。

## 原理

- **正文里预留空行**：生成阅读正文时，每遇到一张不在表格里的图片，就询问要预留几行，在这一行结束后插入相应数量的空行。引用中的空行保留竖线。
  - 窗口在这些空行上绘制位图。精确排版和 Wine 下的估算排版用的是同一个结构。
  - 选择这种做法，是因为 DirectWrite 的内联对象在估算排版下无法验证。
- **在后台加载**：加载在生成阅读视图的同一个后台任务里进行，复用 MKD-15 的 `load_local_image`，只读已校验的句柄，用系统解码器解码。剩余的像素预算作为每次解码的上限，超出预算的图片在解码前就被拒绝。
- **按需创建位图**：位图在第一次绘制时创建，设备丢失后重建。离开阅读模式时，图片随视图一起释放。

## 怎么验证

- `scripts/test.sh`：`tests/unit/test_reading.cpp` 中的 `reading_figure_rows_*` 和 `reading_reserves_figure_rows_after_the_line_of_each_picture`。
- `scripts/test-gui.sh`：`scripts/gui-selftest.txt` 的 “Pictures” 两段。
  - `expect-figures` 读回已绘制的图片，并检查它没有超出预留行或窗口宽度。
  - `expect-pictures` 检查整页上限。
  - 截图在 `build-win/gui-shots/pictures.png`。
