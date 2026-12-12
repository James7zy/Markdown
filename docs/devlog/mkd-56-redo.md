# MKD-56 devlog：TextBuffer redo

- 撤销与重做共用一种记录：文档在 `start` 处现有 `cur_len` 字节，换入 `other` 即完成撤销或重做，并返回反向记录。两个实现各写一个 `swap`，undo / redo 只是在两个栈之间搬运记录。
- PieceTree 的 `other` 是片段子树：撤销时被撤下的插入片段挂到重做记录上，重做时再挂回，不复制字节；新的编辑丢弃重做栈时才把这些节点从计数中扣掉（add 缓冲区本来就只追加）。
- RED 时 `redo_cleared_by_new_edit_and_load` 对桩实现是“假通过”；GREEN 后做了变异：去掉 `replace` 里清空重做栈的一行，该测试与差分测试都失败，证明测试有效。
- 差分测试把 20% 的操作改为 redo，三种块大小 × 三个种子 × 600 步，与 FlatBuffer 逐步对比。
- 基准在独立 worktree 里跑，数据集用符号链接共享（含 `.stamp-*`，否则会触发重新生成）；注意不要把被跟踪的 `README.md` 也换成链接，否则提交会被标成 dirty。
