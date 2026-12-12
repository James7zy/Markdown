# MKD-56 规格：MD-009 TextBuffer 重做（redo）

- Jira：MKD-56（MD-009，本切片只做 redo 部分）· 依据：[ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md) §5“redo（MD-009）在 TextBuffer 扩展”
- 影响：`TextBuffer` 接口、`FlatBuffer`（参考实现）、`PieceTree`（候选）、差分测试

## 目标

`TextBuffer::redo()` 重新应用最近一次被撤销的编辑，使首版编辑器的 Ctrl+Y / Ctrl+Shift+Z 由缓冲区提供，不在编辑器层另存副本。

## 语义

- `EditStatus` 末尾追加 `NothingToRedo`（已有取值不变，轨迹格式不变：轨迹里出现它仍按非法状态拒绝）。
- `undo()` 成功时把该编辑压入重做栈；`redo()` 成功时把它压回撤销栈，可再次撤销。
- 重做栈为空时 `redo()` 返回 `NothingToRedo`，内容不变。
- 任何成功且被记录的 `replace`（即非空操作）清空重做栈；被拒绝的编辑与空操作不清空。`load` 清空两个栈。
- PieceTree：撤销时把被撤下的插入子树挂到重做记录上，重做时再挂回；不复制字节。`resident_bytes` 计入重做记录；节点计数包含重做记录持有的节点。
- FlatBuffer：重做记录保存被撤下的插入字节。

## 验收

- D1 两个实现：撤销后按相反顺序重做，内容逐字节一致；重做后的编辑可再撤销。
- D2 加载后、新编辑后、重新加载后 `redo()` 返回 `NothingToRedo`。
- D3 空操作与被拒绝的编辑不清空重做栈。
- D4 差分测试（PieceTree 对 FlatBuffer，多块大小、多种子）加入 redo 操作，每步比较内容、行查询与状态码。
- D5 PieceTree 撤销 + 重做 4 MiB 删除，常驻增长 ≤ 64 KiB（无字节复制）。
- 门禁：`scripts/test.sh`、`scripts/test-windows.sh`。

## 不在范围

编辑器层的合并撤销（连续输入合成一步）属于 MD-009 编辑器部分，随 `src/editor/` 切片交付；基准轨迹不加 redo。
