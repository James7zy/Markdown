# MKD-46 · Windows 0.1.5 内测包

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [Windows 日用范围](../adr/0007-windows-daily-scope.md) · [0.1.4 报告](../reports/mkd-46-beta-014.md) · [MKD-23 产品验收](mkd-23-source-reading-modes.md)

关卡①批准：交付 0.1.5 的安装器、便携 ZIP 和 SHA-256 清单。这一版首次提供 MKD-23 的只读阅读模式（Ctrl+/）：
- 行内样式、块级排版；
- 网页链接（确认后打开）、锚点和目录内的相对文档；
- 本地 PNG/JPEG 图片。

复用既有的命令分派、`--self-test` 脚本和打包检查，不新增面向用户的入口或框架。
- **模式对照**：沿用 0.1.4 的模板方法：`package-windows.sh` 固定构建、安装、自测、卸载的骨架，每一版只换自测脚本。阅读检查是新的一段脚本，对安装版和便携版各运行一次，与 `check-gui-markdown.sh` 的形式相同。不另造抽象。

- **B1**：版本资源、注册表、说明和文件名都与 0.1.5 一致。说明为带 BOM 的 UTF-8、CRLF 换行，写清楚以下内容。只改版本号的旧说明不能通过。
  - 阅读模式的用法与限制：只读，Ctrl+/ 切换，Esc 取消生成，8 MiB 正文上限；
  - 链接与图片的范围：网页先确认，只能打开目录内的 Markdown 文档，只显示本地 PNG/JPEG，不加载远程图片，未保存的新文档只显示占位；
  - 回退到 0.1.4。
- **B2**：安装版和便携版都运行同一段阅读自测：
  - 在已保存的文档中进入阅读视图，核对阅读正文；
  - 绘制本地图片并核对尺寸；
  - Ctrl+单击打开目录内的相对文档，跟随锚点；
  - 返回源码后，源码与磁盘一致，没有未保存标记。

  同一段脚本改错一处期望后必须失败（反向对照）；0.1.4 程序没有阅读命令，同一脚本在旧程序上也必须失败。
- **B3**：保留已有的安装、替换、保存、卸载、文件关联、异常、恢复和 Markdown 自测检查。
- **B4**：`scripts/test.sh`、`scripts/test-windows.sh`、`scripts/test-gui.sh`、`scripts/package-windows.sh` 和独立验收都通过。Windows 11 x86-64 实机验收另记，不签名，不对外发布。
