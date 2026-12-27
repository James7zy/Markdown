# MKD-46 · Windows 0.1.10 内测包

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [路线图](../plans/execution-plan-windows-first.md) · [0.1.9 规格](mkd-46-beta-019.md) · [0.1.9 报告](../reports/mkd-46-beta-019.md)

关卡①批准：交付 0.1.10 的安装器、便携 ZIP 和 SHA-256 清单。内容为 0.1.9 之后已合入的改进：[MKD-90](../reports/mkd-90-long-line-ime.md)、[MKD-27](../reports/mkd-27-graphemes.md)、MKD-92（[草稿](../reports/mkd-92-background-draft.md)、[保存](../reports/mkd-92-save-progress.md)）。

**范围变更**：路线图原把 Windows 原生构建（MKD-71）与物理机性能基线（MKD-70）列入 0.1.10。两项分别等待用户同意在虚拟机放置工具链和一台物理机，不影响使用者，因此移到下一版，本版先交付改进。

- **产品改动**：无，只提升版本号。
- **模式对照**：沿用 0.1.9 的打包模板与检查，不另写检查。

验收：

- **C1**：版本资源、注册表、说明和文件名都是 0.1.10。说明列出改进，删去不再成立的限制，写明新的取舍（底本写完之前异常退出会丢失其间的编辑）与新的试用项。
- **C2**：`scripts/package-windows.sh` 全部检查通过，`dist/` 中 0.1.5 至 0.1.9 的交付文件不变。
- **C3**：在 Windows 11 虚拟机中，用交付的安装包完成 0.1.9 升级到 0.1.10、启动、保存中文文档、保存一份大文档与卸载；用便携包启动一次。升级保留设置，0.1.9 留下的草稿能在 0.1.10 中恢复。
- **C4**：产品代码与 develop 的 2c0e9b4 相同，四道门禁沿用其结果；版本号改动后重跑 `scripts/test.sh` 与虚拟机门禁。
- **C5**：独立验收通过。不签名，不对外发布。
