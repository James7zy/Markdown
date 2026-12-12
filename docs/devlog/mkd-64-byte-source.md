# Devlog · MKD-64 字节源与绝对内存门禁

切片报告：[docs/reports/mkd-64-byte-source.md](../reports/mkd-64-byte-source.md) · 规格：[docs/specs/mkd-64-byte-source.md](../specs/mkd-64-byte-source.md) · 决策：[ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md)

## 它解决什么问题

S-001 的实验台量不到产品底线“超过内存仍能打开”：`load(std::string)` 要求先把整个文件读进内存，内存预算又按参考实现的倍数算，会随文件线性增长。本切片把尺子改成能量到这条底线的形状，同时堵上三个会让门禁“看起来在工作”的漏洞（F5–F7）。

## 用法

```bash
scripts/test.sh                                   # 构建 + ctest + 核心中立检查（含元数据门禁、F5–F7 自检）
IMPLS="flat piece-tree" scripts/benchmark.sh      # 有非参考候选时，另跑 doc-1g typing/seek 并检查 64 MiB
scripts/check-memory-gate.sh research/results.tsv # 单独检查已有结果
tests/scripts/expect_exit.sh CODE REGEX CMD...    # 同时断言退出码与首行输出
```

候选实现接入时要做的事：

1. 在 `benchmarks/buffer/registry.cpp` 的 `make_buffer` 与 `buffer_names()` 里注册名字。
2. 实现 `load(std::shared_ptr<const ByteSource>)`：可以只保存字节源，按需 `read_at`。
3. 如实实现 `resident_bytes()`：缓冲区自己持有的内存（元数据、缓存、追加内容、撤销记录），不含仍留在文件里的字节。

注册后，元数据门禁自动覆盖新候选。

## 工作原理

```mermaid
flowchart LR
    F["文件"] -->|"open + fstat"| PS["platform/posix<br/>PosixFileSource（pread）"]
    M["std::string"] --> MS["memory_source()"]
    PS --> BS["L2 ByteSource<br/>size() / read_at()"]
    MS --> BS
    BS -->|"load(shared_ptr)"| TB["TextBuffer 候选"]
    TB --> G1["元数据门禁<br/>64 KiB 对 4 MiB 的 resident_bytes"]
    TB --> G2["doc-1g 峰值 RSS ≤ 64 MiB<br/>check-memory-gate.sh"]
```

- **`ByteSource` 在 L2，文件实现在 L1。**核心只认 `size()` 和 `read_at()`，不含 OS 头文件；`platform::open_file_source` 打开文件并在对象存活期间持有描述符。`pread` 可能短读，所以循环读满并处理 `EINTR`。
- **`load` 接收 `shared_ptr`。**候选可以一直引用原文件区间；调用方提前释放自己的指针也不会悬空。
- **两层内存门禁。**单元测试里的 `resident_bytes()` 是候选自报的数字，便宜但可被少报；`doc-1g` 上的进程峰值 RSS 是独立的兜底。两层都有反向自检：参考实现 `flat` 必须被元数据门禁判为增长；夹具 tsv 中 65 537 KiB 的行必须被判失败。
- **F5：退出码。**原先故障自检只匹配输出 `FAIL flat`。`expect_exit.sh` 要求退出码也等于 1；它本身有两条自检：“输出对、退出码 0”和“退出码对、输出不对”都必须判 `FAIL:`。
- **F6：故障必须真的发生。**`FaultyBuffer::fired()` 记录故障是否已注入。请求了故障却从未触发时，`check` 以退出码 2 报 `never fired`，不再打印 PASS 或 FAIL。
- **F7：轨迹语义校验。**`validate_trace` 不读文档内容，只模拟文档大小与撤销栈深度：期望 `Ok` 的编辑必须在范围内，期望 `OutOfRange` 的必须真的越界，撤销不超过已有历史，检查点大小与模拟一致，轨迹以检查点加全部撤销结尾。字符边界要读内容才能判断，仍由参考实现回放覆盖。

## 验证证据

- 生成器指纹改动前后都是 `e6420e8688052183`：轨迹与期望结果逐字节未变，`load` 的改动没有引入语义变化。
- 门禁结果与 `doc-1g` 运行记录见切片报告。

## 已知限制

- 本切片没有候选，两层内存门禁目前只靠反向自检证明“能失败”，还没有判过真实候选（Piece Tree 在 MKD-59）。
- `validate_trace` 的 CLI 接线（`check`、`run` 在回放前调用）只有单元测试覆盖校验函数本身。
- 字节源假设文件在会话期间不变（ADR-0003 §5）；文件被截短时 `read_at` 返回 false，但没有变化检测。
- win32 字节源随 MKD-47 实现。
