# devlog：Piece Tree 候选（MKD-59 MD-006）

报告：[docs/reports/mkd-59-piece-tree.md](../reports/mkd-59-piece-tree.md) · 规格：[docs/specs/mkd-59-piece-tree.md](../specs/mkd-59-piece-tree.md)

## 用法

```sh
build/markdow-bench check --impl piecetree --doc benchmarks/datasets/doc-1g-s1.md --trace benchmarks/datasets/1g-s1-seek.trace
IMPLS="flat piecetree" scripts/benchmark.sh      # 全量模式含 doc-1g 与 64 MiB 门禁
```

代码中：`#include "buffer/piece_tree.hpp"`，`PieceTree t; t.load(platform::open_file_source(path));`。

## 工作原理

```mermaid
flowchart LR
    SRC["ByteSource（原文件，pread/ReadFile）"] -->|"64 KiB 块缓存"| P1["片段 source"]
    ADD["add 缓冲区（只追加）"] --> P2["片段 added"]
    P1 --> T["隐式 treap：子树字节数 + 换行数"]
    P2 --> T
    T --> Q["line_start / line_of / read：O(log n) 下降"]
    T --> E["replace：两次 split + 两次 merge"]
    E --> U["撤销记录：被移出的子树（不复制字节）"]
```

- **加载**：按 64 KiB 逐块读原文件统计换行，每块一个片段，按顺序 `merge` 进树。1 GiB 约 16384 个节点；读用的临时块在加载结束后释放。
- **编辑**：`split(start)`、`split(end - start)` 切出中间子树；插入内容追加到 add 缓冲区，成为一个新片段；左、新、右三段 `merge`。中间子树原样放进撤销记录。
- **撤销**：切出插入段丢弃（add 缓冲区里的字节保留），把撤销记录里的子树接回。全程只移动节点指针。
- **按行定位**：沿子树换行数下降找到第 k 个换行所在的片段，再在片段内扫描；片段永远不跨 64 KiB 块，所以一次块缓存读取就够。
- **优先级**：xorshift 固定种子，相同编辑序列得到相同的树，结果可复现。

## 验证证据

- 单测：与 FlatBuffer 逐操作差分（块大小 16 / 1000 / 65536 × 种子 1、2、7 × 600 步，随机偏移含非字符边界）、CRLF 与多字节字符跨片段、空文件、文件末尾编辑、加载失败、撤销不复制。
- ctest：四类轨迹 `cli_check_piecetree_*`、植入故障 `cli_check_piecetree_drop_edit`、元数据门禁。
- `doc-1g`：`check --impl piecetree` seek / typing / random 全部 PASS，峰值 RSS 约 6.3 MiB（FlatBuffer 为 1.31 GB）。
