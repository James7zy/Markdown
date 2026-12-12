# MKD-50 规格（第 1 部分）：中立编辑器核心 `src/editor/`

- Jira：MKD-50（MD-015 编辑集成，本切片只交付 OS 中立的编辑逻辑）；MKD-56（MD-009 编辑器层撤销 / 重做）
- 依据：[ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md) §4–§6、[ADR-0005](../adr/0005-gui-win32-direct2d.md) §5

## 目标

窗口外壳只负责把 Win32 事件翻译成命令；光标、选区、输入、删除、撤销重做、查找、跳行、换行风格与脏标记全部在 `src/editor/` 中实现，并在 Linux host 上测试。

## 范围

- `Editor`（`src/editor/editor.*`）：持有 `TextBuffer`（首版为 `PieceTree`）。
  - 偏移一律为字节，且始终落在 UTF-8 字符边界；`\r\n` 作为一个字符移动与删除。
  - 移动：字符、单词（ASCII 字母、数字、下划线与非 ASCII 字符构成单词，其余为分隔符；向右停在下一个单词开头，向左停在单词开头）、行首 / 行尾、文首 / 文尾、上下行（保留首选列，按字符计）。
  - 输入替换选区；换行符按文档风格归一（`\r\n`、`\r`、`\n` → 文档风格）；单次输入 > 64 MiB 或含非法 UTF-8 时拒绝且不改动内容。
  - 退格 / 删除：有选区删选区；否则删一个字符；文首退格、文尾删除为 `NoChange`。
  - 撤销 / 重做走 `TextBuffer::undo/redo`；光标落在编辑位置；脏标记按版本号比较，撤销回保存点后不再脏。
  - 查找：字节精确，可选 ASCII 不区分大小写；从光标向前或向后，回绕一次；命中后选中匹配。
  - 跳到行：1 起计；越界返回 false。
  - 新建文档换行风格为 LF；打开时取第一个换行的风格，没有换行则 LF（ADR-0004 §6）。
- `LineText`（`src/editor/line_text.*`）：一行 UTF-8 与 UTF-16 的互相映射，供视图使用；非法字节显示为 U+FFFD。
- `check-neutrality.sh` 覆盖 `src/editor`。

## 不在范围

Win32 外壳、渲染与软换行（下一切片）；保存（平台层，下一切片）；连续输入合并为一步撤销（后续按体验反馈再定）。

## 验收

单元测试覆盖上述每条行为，含：中文与 emoji 的左右移动、CRLF 一步删除、跨行选区删除、粘贴 CRLF 到 LF 文档、64 MiB 上限、非法 UTF-8 拒绝、撤销后光标、保存点脏标记、查找回绕与大小写、跳行越界、LineText 的代理对与非法字节。门禁：`scripts/test.sh`、`scripts/test-windows.sh`。
