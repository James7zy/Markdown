# MKD-46 · Windows 0.1.9 内测包

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [路线图](../plans/execution-plan-windows-first.md) · [0.1.8 规格](mkd-46-beta-018.md) · [0.1.8 报告](../reports/mkd-46-beta-018.md)

关卡①批准：交付 0.1.9 的安装器、便携 ZIP 和 SHA-256 清单。内容为 Windows 11 虚拟机中发现的原生缺陷修复：[MKD-85、87](../reports/mkd-86-vm-acceptance.md) 与 [MKD-88、89](../reports/mkd-88-native-trial.md)。没有新功能。

- **产品改动**：无，只提升版本号。
- **模式对照**：沿用 0.1.8 的打包模板与检查，不另写检查。

验收：

- **C1**：版本资源、注册表、说明和文件名都是 0.1.9。说明列出修复的内容，删去不再成立的限制与已经验证的疑问；试用项标明哪些已在虚拟机中验证，请内测者优先试虚拟机做不到的部分。
- **C2**：`scripts/package-windows.sh` 全部检查通过，`dist/` 中 0.1.5 至 0.1.8 的交付文件不变。
- **C3**：在 Windows 11 虚拟机中，用交付的安装包完成一次 0.1.8 升级到 0.1.9、启动、保存中文文档与卸载；用便携包启动一次。升级保留设置，卸载清除程序、注册表项与设置，文档不动。
- **C4**：产品代码与 develop 的 cb8ca8a 相同，四道门禁沿用其结果；版本号改动后重跑 `scripts/test.sh` 与虚拟机门禁。
- **C5**：独立验收通过。不签名，不对外发布。
