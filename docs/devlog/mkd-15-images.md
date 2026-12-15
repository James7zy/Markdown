# MKD-15 · 本地图片解码

[验收报告](../reports/mkd-15-images.md) · [资源规则](mkd-15-resources.md) · [打开文件](mkd-15-files.md) · [Win32 入口](../../src/app/win32/local_image.hpp)

`![画面](<截图/设置 页.png>)` 使用当前文档的父目录。把当前解析树、图片节点索引、文档绝对位置和取消标志交给后台工作线程的 `markdow::win32::load_local_image`。此入口要求后台线程支持多线程 COM 公寓。路径为空时返回 NoDirectory。调用端在发布结果前再次核对文档版本，错误时显示标签和局部提示。

```mermaid
flowchart TD
  D[文档图片节点] --> P[相对路径与文件约束]
  P --> B[分块读取到有界输入]
  B --> H[预检 PNG 或 JPEG 尺寸和分段]
  H --> L[核对像素和字节限额]
  L --> W[Windows 系统解码器复核实际尺寸]
  W --> C[核对完成时间与取消状态]
  C --> R[返回预乘 BGRA 或错误]
```

系统解码器只接收内存流。结果自上而下，半透明纯绿的数值为 `0x80008000`。支持静态 PNG、普通及渐进 JPEG。无动画、EXIF 方向修正或色彩管理。格式和边界预检不能发现所有压缩数据错误。调用方不得据此推断文件完整或无损。单图 40 MiB 限额统计编码输入和像素输出，未统计系统组件内部用量。取消和时间限制在阶段之间生效。

运行 `scripts/build.sh` 后执行 `build/markdow-unit raster_` 验证预检。运行 `scripts/test-windows.sh` 可在 Wine 上连同实际系统组件路径复验像素。阅读窗口由 MKD-23 后续接入。
