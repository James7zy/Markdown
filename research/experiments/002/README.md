# Experiment 002 · MKD-55 正向普通查找

## 固定基线

已有 results.tsv 只含缓冲区轨迹，首次建立本项。1705c82 流式 KMP 在 1 GiB 热文件末尾精确命中约 2.25 s，另以现有生成器生成三份 100 MiB 文档。查询为不存在的“终点🙂”，正向、区分大小写、从零开始。生成时用标准串查找确认无命中，每进程先读全文件计算 FNV-1a 64 预热，单次计时只包围 find_literal 调用。文档和查询分别记为 dataset_hash 和 trace_hash。每种子独立进程五次，每次一个操作，P50 与 P99 相同。未测冷缓存。

种子 1、2、3 的基线中位数依次为 233.66、232.58、233.47 ms，样本标准差除以平均值为 0.83%、0.65%、0.95%。

## 假设与约束

当正向查找尚未匹配前缀且首字节不需要折叠时，在当前读块中用标准库查找首字节，跳过明显不可能匹配的位置。保持后续前缀转移、取消点和内存预算。预期降低上述扫描时间，首字节密集的查询可能没有收益。只有正确性通过，各组中位数改善超过两倍基线 CV 且至少 5%，峰值 RSS 不超过 64 MiB，留出种子 9001 同样通过时保留。1 GiB 文件只作产品场景复核。Wine 不作性能证据。

## 复跑

在各待测版本运行 scripts/build.sh。用同一份 [探针](probe.cpp) 编译，目录从仓库根开始。先跑种子 1、2、3，候选冻结后再换成 9001。每行依次为文档哈希、查询哈希、耗时 ns 与峰值 RSS KiB。

```bash
E=research/experiments/002
mkdir -p "$E/raw"
g++ -std=c++23 -O2 -DNDEBUG -Isrc -Ibenchmarks "$E/probe.cpp" -Lbuild -lmarkdow_harness -lmarkdow_editor -lmarkdow_platform -lmarkdow_core -pthread -o "$E/raw/probe"
for seed in 1 2 3; do
  "$E/raw/probe" "$E/raw/$seed.md" "$seed"
  for i in {1..5}; do "$E/raw/probe" "$E/raw/$seed.md" run; done
done
```
