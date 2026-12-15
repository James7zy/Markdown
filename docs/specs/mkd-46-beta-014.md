# MKD-46 · Windows 0.1.4 内测包

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [Windows 日用范围](../adr/0007-windows-daily-scope.md) · [0.1.3 报告](../reports/mkd-46-beta-013.md)

关卡①批准。采用既有命令分派和适配器。交付 0.1.4 的安装器、便携 ZIP 和 SHA-256 清单。界面仍为源码编辑，阅读模式交 MKD-23。通过已有自测脚本在实际 EXE 中验证 MKD-54 和 MKD-15，复用只读快照和 Win32 图片适配器。无需增加面向用户的模式、外部启动入口或新的框架。

- B1 版本资源、注册表、说明、文件名与 0.1.4 一致，说明为带 BOM 的 UTF-8 CRLF，清楚标注源码模式、阅读模式尚未提供、图片范围、手动保存和回退。旧说明仅改版本不能通过。
- B2 安装与便携包都从当前编辑器快照识别未保存的标题、链接、图片，验证实际颜色、远程图片拒绝与错误占位，文档保持未保存，撤销后与磁盘原件一致。仅限既有 --self-test。使用有界样例和后台线程，不打开链接。自测命令在旧程序上失败，错误期望不得被当作成功。
- B3 保留已有 Windows 安装、替换、保存、卸载、文件关联、异常与恢复检查。0.1.3 升级到 0.1.4、卸载回退 0.1.3 后核对文档、草稿与诊断，保留旧版本文件及校验值。
- B4 scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh、scripts/package-windows.sh 和独立验收，交付前后比对本地文件。真实 Windows 11 x86-64 验收另记。不签名、不对外发布。
