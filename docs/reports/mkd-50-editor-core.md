# MKD-50 切片报告（第 1 部分）：中立编辑器核心 `src/editor/`

- Jira：MKD-50（MD-015 编辑集成，第 1 部分）；MKD-56（MD-009 编辑器层撤销 / 重做）
- 规格 [docs/specs/mkd-50-editor-core.md](../specs/mkd-50-editor-core.md) · devlog [docs/devlog/mkd-50-editor-core.md](../devlog/mkd-50-editor-core.md)
- 提交：RED `2e54920` → GREEN `aa11f8e` → 关卡② RED `df17aa5` → 修复 `7aafc7e` → 文档（本提交）

## 结果

- `Editor`（L3，OS 中立）：光标与选区（字节偏移，始终在 UTF-8 字符边界、不落在 `\r\n` 中间）、字符 / 单词 / 行 / 文档移动与首选列、输入（换行按文档风格归一，非法 UTF-8 与 > 64 MiB 拒绝）、退格 / 删除（`\r\n` 一步）、剪切、撤销 / 重做（经 `TextBuffer`）、查找（字节精确、可选 ASCII 不区分大小写、回绕一次、64 KiB 分块）、跳到行、换行风格检测、按版本号的脏标记。
- `LineText`：一行 UTF-8 ↔ UTF-16 的显示映射，非法字节逐字节显示为 U+FFFD，代理对两半共享起始字节。
- `check-neutrality.sh` 与 ctest 覆盖 `src/editor`。
- 测试：`test_editor.cpp` 19 个、`test_line_text.cpp` 3 个。

## 门禁

`scripts/test.sh` 43/43、中立检查 PASS；`scripts/test-windows.sh` 单测 110/110、Wine 冒烟 PASS。

## 关卡②（独立测试专家）

第一轮 FAIL（1 Major），修复后复验 PASS。

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| 1 | Major | 查找可命中 `\r\n` 中间，选区端点落在两字节之间，之后的编辑写出混合换行 | RED `df17aa5`；修复：跳过起点或终点在 `\r\n` 中间的匹配 |
| 2 | Minor | 查找不校验针串 UTF-8，可在多字节字符中间命中 | 非法针串直接返回未找到 |
| 3 | Minor | 混合换行文档中，编辑把 `\r` 与 `\n` 拼成一对后光标落在两者之间 | 编辑 / 撤销 / 重做后的光标落在这一对之前 |
| 4 | Minor | `std::search` 最坏二次复杂度（10 MiB 全 `a` 找 `a`×1000+`b` 约 6.7 s） | 记录：可取消的后台查找属于 MD-010 |

复验：模型驱动模糊测试（含拆 CRLF 的针串与混合换行文档）2 万种子 × 400 步与 5000 种子非法针串变体，0 失败；ASan/UBSan 无报告。性能：100 MiB 文档找不到时 0.07–0.18 s；粘贴 64 MiB 0.17 s。

## 已知缺口

- 撤销按每次编辑计，连续输入不合并。
- 查找在 UI 线程同步执行，不可取消（MD-010）。
