# MKD-46 · Windows 0.1.13 内测包

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [路线图](../plans/execution-plan-windows-first.md) · [0.1.12 规格](mkd-46-beta-0112.md) · [0.1.12 报告](../reports/mkd-46-beta-0112.md)

关卡①批准：交付 0.1.13 的安装器、便携 ZIP 和 SHA-256 清单。内容为 0.1.12 之后合入的：

- [保存保留原件的权限与属性](../reports/mkd-44-keep-metadata.md)（MKD-44）
- [双击后按词拖选、拖入图片后的列位置](../reports/mkd-52-word-drag.md)（MKD-52）
- [三击选中整行](../reports/mkd-52-triple-click.md)（MKD-52）

**范围变更**：第一项是数据安全缺陷，自 0.1.0 起存在，按 ADR-0007 可进入冻结范围，因此不等原生构建（MKD-71）与性能基线（MKD-70），两项再移到下一版。

- **产品改动**：无，只提升版本号。沿用 0.1.12 的打包模板与检查。

验收：

- **C1**：版本资源、注册表、说明和文件名都是 0.1.13，说明列出以上各项。
- **C2**：`scripts/package-windows.sh` 通过，`dist/` 中旧版交付文件不变。
- **C3**：Windows 11 虚拟机中，用交付文件完成 0.1.12 升级到 0.1.13、恢复旧草稿、保存只允许本人访问的文件并核对权限、三击，以及卸载；便携包启动一次。
- **C4**：产品代码与 75ad0f2 相同，GUI、Wine 与大文件门禁沿用其结果；版本号改动后重跑 `scripts/test.sh` 与虚拟机门禁。
- **C5**：独立验收通过。不签名，不对外发布。
