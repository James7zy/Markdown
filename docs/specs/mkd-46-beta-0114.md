# MKD-46 · Windows 0.1.14 内测包

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [路线图](../plans/execution-plan-windows-first.md) · [0.1.13 规格](mkd-46-beta-0113.md) · [0.1.13 报告](../reports/mkd-46-beta-0113.md)

关卡①批准：交付 0.1.14 的安装器、便携 ZIP 和 SHA-256 清单。内容为 0.1.13 之后合入的：

- [拖选途中失去鼠标时结束，大文档保存后接着拖选](../reports/mkd-52-lost-capture.md)、[三击只认双击过的那一行](../reports/mkd-52-third-click.md)（MKD-52）
- [附加数据很大时保存有进度，可取消；最后一块读取期间的取消不再被忽略](../reports/mkd-44-extra-data-progress.md)（MKD-44）
- [查找跳到最少见的字节](../reports/mkd-83-rarest-byte.md)（MKD-83）

**范围变更**：不等原生构建（MKD-71，等用户同意）与性能基线（MKD-70，需要物理机），两项再移到下一版。理由：0.1.13 中拖选途中弹出对话框后，选区会自己变大，接着键入会替换多选的文字；取消保存也可能不生效。

- **产品改动**：无，只提升版本号。沿用 0.1.13 的打包模板与检查。
- MKD-83 的已知代价随包说明，是否再改仍由用户决定。

验收：

- **C1**：版本资源、注册表、说明和文件名都是 0.1.14，说明列出以上各项。
- **C2**：`scripts/package-windows.sh` 通过，`dist/` 中旧版交付文件不变。
- **C3**：Windows 11 虚拟机中，用交付文件完成 0.1.13 升级到 0.1.14、恢复旧草稿、保存、查找，以及卸载；便携包启动一次。
- **C4**：产品代码与 2361ff7 相同，GUI 与 Wine 门禁沿用其结果，大文件检查沿用 98c33aa；版本号改动后重跑 `scripts/test.sh` 与虚拟机门禁。
- **C5**：独立验收通过。不签名，不对外发布。
