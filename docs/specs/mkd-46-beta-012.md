# MKD-46 · Windows 0.1.2 本地恢复内测包

[工单](https://hackers7corsair.atlassian.net/browse/MKD-46) · [版本计划](../plans/execution-plan-windows-first.md) · [原规格](mkd-46-windows-package.md) · [上版](../reports/mkd-46-beta-011.md) · [验收矩阵](mkd-13-product-acceptance.md)

## 关卡①

为 Windows 11 x64 的实际恢复试用交付内测版。沿用 CMake、NSIS 和 ZIP，打包验证复用已有窗口脚本。已检查现有工厂、适配和命令模式，打包属于脚本组合，无需引入对象层。只在本机 dist 交付，既往版本保留，不发布到外部。

- B1 版本 0.1.2 一致。构建提交可核对，PE、安装器、注册表、ZIP 内容与说明匹配。说明保留 UTF-8 BOM 和 CRLF，包含明文存放位置、原件手动保存、首次写入风险、磁盘预算、清理与回退。旧版不能恢复新草稿。
- B2 在原打包检查基础上验证实际便携包和安装版。ZIP 的文件清单、主程序及说明必须与待发文件字节一致，不能只检查文件名或重建版。实测从一份异常中断的文档恢复到新文件、正文与诊断分离，回读新文件。成功完成打包验证后生成 SHA-256 清单。
- B3 新前缀内从 0.1.1 原位升级，再卸载并回退到 0.1.1。打开样本核对回退程序，用户文档和本机记录保留。保留 0.1.0 与 0.1.1 产物的原始哈希。
- B4 scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh 与 scripts/package-windows.sh，独立复跑和架构师评审。Windows 11 实机、NTFS、五秒目标和本人反馈需另记。不以打包成功关闭上层能力。
