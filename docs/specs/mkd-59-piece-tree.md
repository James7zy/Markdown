# MKD-59 规格：MD-006 Piece Tree 候选

- 里程碑：M2 · Jira：MKD-59（MD-006）
- 关卡①：架构师批准（2026-12-12）
- 依据：[ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md)、[MKD-64 规格](mkd-64-byte-source.md)、[S-001 规格](s001-buffer-harness.md#textbuffer-语义)

## 目标

实现第一个产品级 `TextBuffer` 候选 `piecetree`，注册进 harness，通过全部正确性门禁与两层内存门禁：

1. 原文件内容**不复制进内存**：片段引用 `ByteSource` 的区间，插入内容进只追加的 add 缓冲区。
2. 编辑、按偏移定位、按行定位都是 O(log n)（n 为片段数），与文件大小无关。
3. 元数据门禁：64 KiB 对 4 MiB 加载后常驻增长 ≤ 64 KiB；`doc-1g` 峰值 RSS ≤ 64 MiB。

## 非目标

后台可取消建索引（MD-008，本切片 `load` 同步扫描一遍原文件统计换行）；redo（MD-009）；选型裁定（MD-007）；Rope（MD-005）。

## 设计

### 片段

```cpp
struct Piece { uint8_t source; /* 0 原文件, 1 add 缓冲区 */ uint64_t offset; uint64_t length; uint64_t newlines; };
```

### 树：带增量统计的隐式 treap

- 节点：片段 + 子树字节数 + 子树换行数 + 随机优先级（固定种子，结果确定）。
- `split(root, pos)`：按字节位置切成左右两棵树，必要时把一个片段切成两段（换行数按片段内容重算）。
- `merge(a, b)`：按优先级合并。
- 加载：原文件按 64 KiB 块切成初始片段，逐块读取并统计换行（1 GiB 约 16384 个节点，约 1 MiB 元数据）。
- `replace(start, end, bytes)`：`split` 出 `[start, end)` 的中间树，`bytes` 追加到 add 缓冲区成为一个新片段；撤销记录保存被移出的中间树与插入长度。`undo` 再切出插入段丢弃，把保存的中间树接回原处。**撤销不复制字节**。
- `line_start(l)`：沿换行数下降找到第 l 个换行所在片段，在片段内读取并定位；`line_of(off)`：沿字节数下降并累加左侧换行，片段内计数。
- `read(start, end)`：中序遍历覆盖区间的片段，逐段 `read_at`。

### 读缓存

原文件读取经过一个 64 KiB 单块缓存（按块对齐），避免字符边界检查与行内定位反复发起系统调用。缓存计入 `resident_bytes`。

### 字符边界与 UTF-8

与 FlatBuffer 相同：`start`、`end` 须为字符边界，`bytes` 须为严格 UTF-8，否则拒绝且不记录撤销。

### `resident_bytes`

节点数 × 节点大小 + add 缓冲区容量 + 撤销记录（含其持有的节点）+ 读缓存。不含原文件。

## 验收

| # | 条件 | 证据 |
|---|---|---|
| P1 | 与 FlatBuffer 的差分：四类轨迹 × 64 KiB 种子 1、2、7 全部 PASS | ctest `cli_check_piecetree_*`；单测随机差分 `piecetree_matches_flat_random` |
| P2 | 故障注入在 piecetree 上同样被抓到 | ctest `cli_check_piecetree_drop_edit` |
| P3 | 边界：空文件、只有 `\n`、CRLF 跨片段、多字节字符跨 64 KiB 块边界、在文件末尾编辑、撤销到初始状态后字节一致 | 单测 `piecetree_*` |
| P4 | 元数据门禁 `metadata_gate_candidates_do_not_grow` 对 piecetree 生效且通过 | 单测 |
| P5 | `doc-1g` 上 `check --impl piecetree` seek 与 typing PASS，峰值 RSS ≤ 64 MiB | `benchmark.sh` 全量模式 + `check-memory-gate.sh` |
| P6 | 撤销不复制原文件字节：对 4 MiB 文件删除全部内容再撤销，`resident_bytes` 增长 ≤ 64 KiB | 单测 `piecetree_undo_keeps_no_copy` |
| P7 | host 门禁与中立检查通过 | `scripts/test.sh` |

## 可能的假阳性

- **差分只在小文件上做**：64 KiB 只有一个块，跨块逻辑测不到。P1 的随机差分必须用小块大小（测试可配置块大小，如 16 字节）让片段数足够多。
- **元数据门禁被读缓存掩盖**：缓存大小固定，不随文件增长，但要计入 `resident_bytes`，否则门禁比的是错的数字。
- **1 GiB 上 PASS 但其实全读进了内存**：P5 用峰值 RSS 判定，不用 `resident_bytes` 自报。
