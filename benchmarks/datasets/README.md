# 数据集（生成物，不入库）

本目录下的文档与轨迹由 `markdow-bench gen` 按固定种子确定性生成，`scripts/benchmark.sh` 在缺失时自动生成。只有本说明入库。

| 文件 | 含义 |
|---|---|
| `doc-<size>-s<seed>.md` | 生成的文档，FNV-1a 64 哈希随每行结果记录在 `results.tsv` 的 `dataset_hash` 列 |
| `<size>-s<seed>-<kind>.trace` | 编辑轨迹（MDTR v1），含每个操作的期望结果 |

大小、种子与轨迹组成见 [research/constraints.md](../../research/constraints.md)。
