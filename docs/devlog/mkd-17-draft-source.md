# MKD-17 · 大草稿如何直接读取

[验收报告](../reports/mkd-17-draft-source.md) · [ADR-0009](../adr/0009-local-recovery-journal.md) · [Windows 存储](mkd-17-recovery-store.md) · [未保存副本](mkd-17-recovered-copy.md)

应用已经在自己的目录里保存了一份完整底本。恢复时如果再写一份临时副本，磁盘空间紧张恰好会阻止用户取回未保存的文字。现在 Windows 宿主可以直接使用已认领记录的字节。

1. DraftFile::claim 成功后，在只读会话上调用 open_source。返回空指针时保留记录并告知用户。不能按路径重新打开一个允许写入的活动文件来绕过检查。
2. 把返回的只读视图交给 recover_draft。取得字节不代表记录完整，仍须检查校验与尾部状态。说明原件路径和可能的内容损失，得到用户确认后再调用 Editor::restore。
3. 编辑器和快照可以继续引用底本。按照保存、明确放弃或新底本已确认的约定清理旧记录。删除成功时，系统有可能等最后一个引用释放才回收空间。

只读句柄允许其他读者，并允许删除共享。允许删除共享不保证所有改名调用都能成功。若其他程序先移开旧日志再换入新文件，原视图继续读取原来的字节。下次读取和清理都要拒绝不再匹配的路径。对普通 Markdown 文件继续使用原来的私有副本，用户可以同时在其他应用里修改原件。

在根目录复跑专项用例。验证持有读者时无法写入，最后一个读者释放后可写，替换身份或存在其他硬链接时读取失败。第三项在清理后核对编辑器与快照的所有字节。

```sh
scripts/build-windows.sh
source scripts/windows-env.sh
"$WINE" build-win/markdow-unit.exe draft_source
```
