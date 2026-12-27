# MKD-46 · Windows 0.1.12 内测包

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [路线图](../plans/execution-plan-windows-first.md) · [0.1.11 规格](mkd-46-beta-0111.md) · [0.1.11 报告](../reports/mkd-46-beta-0111.md)

关卡①批准：交付 0.1.12 的安装器、便携 ZIP 和 SHA-256 清单。内容为 0.1.11 之后合入的：

- [折行文本中的上下键与行尾单击](../reports/mkd-52-wrapped-rows.md)（MKD-52）
- [按词、按小句撤销](../reports/mkd-56-undo-steps.md)（MKD-56）
- [关闭自动换行时横向移动](../reports/mkd-52-sideways.md)（MKD-52）

**范围变更**：第一项缺陷在默认设置下写长段落就会遇到，会干扰 MKD-49 的个人试用，因此不等原生构建（MKD-71）与性能基线（MKD-70），两项再移到下一版。

- **产品改动**：无，只提升版本号。沿用 0.1.11 的打包模板与检查。

验收：

- **C1**：版本资源、注册表、说明和文件名都是 0.1.12，说明列出以上三项。
- **C2**：`scripts/package-windows.sh` 通过，`dist/` 中旧版交付文件不变。
- **C3**：Windows 11 虚拟机中，用交付文件完成 0.1.11 升级到 0.1.12、恢复旧草稿、保存、折行中上下移动、按词撤销，以及卸载；便携包启动一次。
- **C4**：产品代码与 3638efd 相同，GUI 与 Wine 门禁沿用其结果；版本号改动后重跑 `scripts/test.sh` 与虚拟机门禁。
- **C5**：独立验收通过。不签名，不对外发布。
