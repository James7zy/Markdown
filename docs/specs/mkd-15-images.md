# MKD-15 · 实际本地图片

[任务](https://hackers7corsair.atlassian.net/browse/MKD-15) · [决定](../adr/0014-markdown-resources.md) · [策略](mkd-15-resources.md) · [文件](mkd-15-files.md)

关卡①批准。复用现有图片适配器合同，解码端只接收内存。目标是能够从真实文档的节点得到本地图片像素。界面交互归 MKD-23。未承诺动画、色彩管理、EXIF 旋转或全部编码变体。

- I1 主机和 Windows 共用 PNG、JPEG 尺寸预检。检查格式、首部、尺寸及终止标记，拒绝截断、零尺寸、越界段。声明过大时，由已有策略在解码前返回 Limit。预检不生成像素。
- I2 从实际 Markdown 节点，通过文档目录打开真实 PNG 和 JPEG。Windows 后台线程用系统解码器核对尺寸和帧数。验证不同位置、颜色通道、透明与半透明预乘值以及 JPEG 的允许误差。禁止从磁盘重开图片或启动其他程序。
- I3 缺失、超限、损坏、取消、路径拒绝、扩展名错误、远程图片都没有可交付像素，下一张可成功。文档原文与节点不变。验证实际解码失败分支，单用错误签名不能代表解码失败。
- I4 scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh 和独立复验。记录 Wine 与 Windows 11 的差异及样例来源。GUI 门禁只验证现有窗口未回退，不作为阅读模式已接入的证据。
