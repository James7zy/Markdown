# MKD-46 · Windows 0.1.11 内测包验收

度量：关卡② 2 轮 · fix 提交 1 个 · 未运行项 无 · 实机待验 微软拼音、150% 以上缩放、多显示器、浏览器与 Office 图片、注销与关机、OneDrive 目录

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [规格](../specs/mkd-46-beta-0111.md) · [试用与回退](../devlog/mkd-46-beta-0111.md) · [路线图](../plans/execution-plan-windows-first.md)

## 版本边界

构建 6a549ec。Windows x86-64，未签名，本地内测。产品代码与 3a7122b 相同，在 0.1.10 之上增加 [MKD-44](mkd-44-follow-rename.md)。

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| `markdow-0.1.11-portable.zip` | 1392489 | `b127605b91b31cdada6190551e9589b2682f264a1e7f61eb527fde9c8c644cc3` |
| `markdow-0.1.11-setup.exe` | 1218577 | `f224af0c16938a613f9e1664720b5785fc9a6de2ba46f0e79f5912ae8a0e790a` |
| `markdow-0.1.11-SHA256SUMS.txt` | 185 | `ccff3a1aa923f6e5eca013f7b1fa2fb712ad09e98f41784717e8d58752ac3f16` |
| `markdow.exe` | 4575669 | `db18bd25846d3163fdf7aacb2d279959ef1cebc16262a5a9ec6259be33a29303` |

## 研发验证

- `scripts/package-windows.sh`、`scripts/test.sh`、`scripts/test-windows-vm.sh` 在 7c4007f 上通过；6a549ec 只改说明与一份报告，重跑了打包门禁与虚拟机安装，均通过。`scripts/test-gui.sh` 与 `scripts/test-windows.sh` 沿用 3a7122b 的结果。
- 0.1.5 至 0.1.10 的交付文件未变。

## Windows 11 虚拟机中的安装

| 步骤（最终交付文件） | 结果 |
| --- | --- |
| 安装 0.1.10，选深色主题，留下一份草稿 | 正常 |
| 0.1.10 运行时安装 0.1.11 | 拒绝，0.1.10 不变 |
| 关闭后升级 | 程序、卸载项、说明都是 0.1.11，主题保留 |
| 从开始菜单启动，恢复 0.1.10 的草稿 | 正文正确 |
| 粘贴中文与表情并保存 | 内容正确 |
| 有未保存修改时在资源管理器改名，切回选“是”，立即键入并保存 | 只有新名称的一份文件，内容完整 |
| 便携包启动 | 正常，程序与安装版逐字节相同 |
| 卸载 | 全部清除，`.md` 关联与安装前相同，文档不动 |

前两次试用在改名一步中断，原因都在试用脚本：终端挡住了点击；安装后资源管理器隐藏 `.md` 扩展名，脚本给的扩展名多了一个。程序行为正确。

## 关卡②

- **第一轮（7c4007f）通过**：另在 Wine 中验证升级、回退到 0.1.10 与两个方向的草稿恢复。指出说明缺两点（部分 U 盘不支持查找、只移动文档时图片要一起移），以及[证据报告](mkd-49-vm-evidence.md)中四处说得过满，都已改。
- **第二轮（6a549ec）通过**，没有新问题。第一次生成的包没有交给任何人。
