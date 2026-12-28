# MKD-46 · Windows 0.1.14 内测包验收

度量：关卡② 2 轮 · fix 提交 1 个（随包说明） · 未运行项 无 · 实机待验 与 0.1.13 相同：只给“更改”权限的共享文件夹、两人轮流保存、EFS 加密文件、微软拼音、触控板横滑、150% 以上缩放、多显示器、浏览器与 Office 图片、注销与关机、OneDrive 目录

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [规格](../specs/mkd-46-beta-0114.md) · [试用与回退](../devlog/mkd-46-beta-0114.md) · [路线图](../plans/execution-plan-windows-first.md)

## 版本边界

构建 70e5dce。Windows x86-64，未签名，本地内测。产品代码与 2361ff7 相同，在 0.1.13 之上修复[拖选途中失去鼠标](mkd-52-lost-capture.md)、[第三下单击](mkd-52-third-click.md)与[取消保存被忽略](mkd-44-extra-data-progress.md)，附加数据很大时保存有进度，多数[查找更快](mkd-83-rarest-byte.md)。

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| `markdow-0.1.14-portable.zip` | 1416745 | `4e08f85f90ab64c7e0042325f899ccddef40e37575f122d9a1cff3453d5a6da0` |
| `markdow-0.1.14-setup.exe` | 1239023 | `aaf7881bfcf56275851bdff27d5daced4d52333f9767b7d6c08c34dbb547e33f` |
| `markdow-0.1.14-SHA256SUMS.txt` | 185 | `54693188875a18bdeea318abae33fb56e3a7b23e1c556b1ef4c5b207644c8fbc` |
| `markdow.exe` | 4630135 | `01a4a5d850c746afae4496b2da42c91ece06ab46cf4495c900e406990af0466f` |

## 研发验证

- `scripts/package-windows.sh`、`scripts/test.sh`、`scripts/test-windows-vm.sh` 在 75b2c79 上通过；70e5dce 只改说明，重跑了打包门禁与虚拟机安装，均通过。`scripts/test-gui.sh`、`scripts/test-windows.sh` 沿用 2361ff7，大文件检查沿用 98c33aa。
- 0.1.5 至 0.1.13 的交付文件未变。

## Windows 11 虚拟机中的安装

| 步骤（最终交付文件） | 结果 |
| --- | --- |
| 安装 0.1.13，选深色主题 | 正常 |
| 0.1.13 运行时安装 0.1.14 | 拒绝，0.1.13 不变 |
| 键入文字后结束 0.1.13，留下一份草稿，再升级 | 程序、卸载项、说明都是 0.1.14，主题保留 |
| 从开始菜单启动，恢复 0.1.13 的草稿 | 正文正确 |
| 打开中文文档，查找 `150`，键入 `7`，保存 | 只有第 150 行改变 |
| 便携包启动 | 正常，程序与安装版逐字节相同 |
| 卸载 | 程序、设置与注册表项清除，留下说明中写明的草稿文件夹；`.md` 关联与安装前相同，文档不动 |

按键由虚拟机的宿主机发出。试用后已清理虚拟机。

## 关卡②

- **第一轮（75b2c79）通过**：另在 Wine 中验证升级、回退到 0.1.13 与两个方向的草稿恢复。指出查找提速的一句会误导：默认的不区分大小写查找纯英文时没有变快；另有两处措辞不够准，都已改并重新打包。第一次生成的包没有交给任何人。
- **第二轮（70e5dce）通过**：新旧程序只差提交号、链接时间与校验和。
