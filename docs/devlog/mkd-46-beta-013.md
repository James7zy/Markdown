# MKD-46 · Windows 0.1.3 试用与回退

[交付报告](../reports/mkd-46-beta-013.md) · [任务](https://hackers7corsair.atlassian.net/browse/MKD-46) · [验收矩阵](../specs/mkd-13-product-acceptance.md)

## 取包

本机项目根目录的 dist 下提供 Windows x86-64 内测文件。主程序提交为 53ad8ff。未签名，先用文档副本。便携版和安装版二选一即可。

- 解压 markdow-0.1.3-portable.zip，打开 markdow 目录中的 markdow.exe。不要在压缩包里直接运行。
- 或者关闭所有 markdow 窗口，运行 markdow-0.1.3-setup.exe。安装到当前用户目录，保留既有的 Markdown 默认打开程序。
- 在“帮助”菜单的“关于”中确认 0.1.3 和 53ad8ff。校验值见 markdow-0.1.3-SHA256SUMS.txt。可在 PowerShell 中运行以下命令，对照同名文件。

```powershell
Get-FileHash -Algorithm SHA256 .\markdow-0.1.3-portable.zip
Get-FileHash -Algorithm SHA256 .\markdow-0.1.3-setup.exe
```

## 先试这三件事

1. 试用[普通替换](mkd-50-replace.md)。将 `??? 猫🙂 猫🙂` 保存为临时文档。选中第一个 `猫🙂`，按 Ctrl+H，确认查找栏原样显示，只填写替换栏 `海🌊`。点全部替换，核对结果为 `??? 海🌊 海🌊`。关闭替换框，按一次 Ctrl+Z 恢复两处。Ctrl+Y 重做，Ctrl+S 保存后重开。
2. 试用[后台打开](mkd-57-window-open.md)。先保存原稿，再打开大于 1 MiB 的 UTF-8 文档。只读预览期间可浏览开头或按 Esc 取消。再次打开并等到标题恢复正常，按 Ctrl+End 核对结尾。小文件和快盘上可能看不到过渡状态。
3. 试用[后台查找](mkd-50-background-find.md)。Ctrl+F 查找文档末尾的文字，关闭查找框，F3 向后，Shift+F3 向前。查找和替换尚在进行时按 Esc 可取消。替换完成后可撤销。仅支持普通单行条件，忽略大小写只适用于 ASCII。

本版以源码编辑为主。阅读模式、源码着色和极简布局按后续版本交付。超预算操作会拒绝。大文件首次修改、草稿重建和保存都可能等待，原件仍需手动保存。

## 回退和反馈

两版共用 %LOCALAPPDATA%\markdow 下的明文恢复记录与本地诊断。卸载后仍保留这些文件。先在 0.1.3 确认所需草稿已恢复并另存，备份文档，再关闭所有窗口。便携版从另一目录启动 0.1.2 即可。安装版在系统设置中卸载 0.1.3，再安装保留的 0.1.2。旧版没有本次新增的普通替换与后台打开。

记录 Windows 版本、显示缩放、输入法、包版本和提交，附上文档大小、操作、期望与实际结果。请勿附上工作文档、恢复记录或含私人信息的截图。
