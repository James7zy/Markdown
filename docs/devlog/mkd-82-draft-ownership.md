# MKD-82 · 传递草稿句柄和只读视图

[验收报告](../reports/mkd-82-draft-ownership.md) · [恢复试用步骤](mkd-17-window-recovery.md) · [ADR-0009](../adr/0009-local-recovery-journal.md)

窗口持有一个 DraftFile::Handle。移交会话时移动句柄。多个调用方需要读取同一份已认领草稿时，使用 open_source() 返回的只读视图。复制视图会延长底本和独占锁的寿命，不能通过视图写入或请求清理。

恢复后继续编辑时，编辑器可能仍需要读取旧底本。即使旧稿已请求删除，只要任一视图仍在使用，另一个窗口就不能再恢复这份旧稿。最后一个视图退出后，先关闭数据文件，再释放会话。

这次改动把会话不可复制的约束写入类型。用户操作和草稿格式不变。复验可运行 `scripts/build.sh && build/markdow-unit draft_source` 检查接口，再运行 `scripts/test-windows.sh` 检查实际读者行为。
