# MKD-56 · 在旧文档关闭后读取当时的内容

[验收报告](../reports/mkd-56-snapshot-bytes.md) · [字节规格](../specs/mkd-56-snapshot-bytes.md)

快照供后续后台任务使用。编辑线程捕获一份视图后，原文档可以继续输入、撤销、重做或关闭。任务读取的是捕获瞬间的字节。它只存在于当前进程，进程崩溃后要找回草稿还需要 MKD-17 的本地持久记录。

```cpp
auto result = tree.snapshot(1u << 20);
if (!result) return false;
std::string head(std::min<uint64_t>(result->source->size(), 128), ' ');
if (!result->source->read_at(0, head)) return false;
```

这里的 1 MiB 是示例调用的预算。捕获按活跃片段建立索引，原件区间仍指向稳定底本，新插入的正文只复制当前可见部分。读取首段后可按字节偏移继续，跨块或跨字符的范围保持原始字节。按文本解码时需自行处理不完整的末尾字符。

- 超过载荷上限返回 `BudgetExceeded`，无法分配返回 `AllocationFailed`。失败时编辑历史不变。
- `index_bytes` 加 `added_bytes` 是载荷大小。另有固定对象和共享引用。旧快照可能延长底本临时文件的占用，任务完成或取消后应释放全部引用。
- 文件需经过 `open_document_source`，确保外部改写不会影响当前文档。原始可变文件句柄不具备该保证。
- 后台只读快照。原树只允许在编辑线程访问。快照是否可用于当前文档，仍需核对编辑版本和底本身份。
