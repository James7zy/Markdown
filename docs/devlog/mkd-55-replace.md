# MKD-55 · 在同一版本上替换并一次撤销

[验收](../reports/mkd-55-replace.md) · [决策](../adr/0012-replace-transaction.md) · [查找](mkd-55-literal-search.md)

## 调用

拥有 Editor 的线程通过已有的 DocumentTasks 发出请求，下面将整篇中所有区分大小写的 cat 换成 猫。未命名文档的 saved 为空，有路径时传上次确认的文件版本。

```cpp
std::optional<ReplaceResult> result;
bool accepted = tasks.request_replace(saved, "cat", "猫", true, true,
    [&](ReplaceResult r) noexcept { result = r; });
```

回调捕获的对象须活到请求终止。第一个布尔参数为是否区分大小写，第二个为是否全部替换。改为单次时，从选区起点或光标位置开始，包括当前位置，未命中可回绕。全部替换从正文开头开始，匹配不重叠。例如把 aaaaa 中的 aa 换成 X 会得到 XXa。空替换串表示删除。原始 BOM 不参与，换行按文档策略写入。

- 返回 false 表示请求未排队。原查找或替换已撤销。调用方负责自身准备参数时的分配错误。
- 使用现有 pump 处理输入和核对最新磁盘版本。任务可用 cancel(TaskKind::Search) 取消。换文档、编辑、光标移动、输入法开始和关闭对话框时都要主动取消，包括光标移走后又移回的情况。
- Published 表示已有结果可供检查。只有 Replaced 表示内容变了，count 为命中数。Unchanged 保留原历史。NotFound、ReadFailed、BudgetExceeded、SelectionChanged 和 Failed 不产生编辑。任务被取消、过期、未能取得快照或工作失败时按 TaskEvent 判断，不会回调。
- 成功后刷新窗口并同步草稿。一次 undo 恢复全部原始字节，redo 恢复本次结果。新编辑会清掉原重做。

## 空间和时间

搜索和替换共享单个工作线程和快照。后台 KMP 扫描字节，把合法命中按顺序记下。准备新子树时按块读取所跨区间并计算换行，未改变的字节沿用原始偏移。活动树只接收完整结果。

单个输入字段至多 64 KiB，命中位置至多 1,048,576 个，候选节点默认限 32 MiB，展开后的替换串合计至多 64 MiB。各项独立计算，命中数小于上限也可能超过节点预算。保留的撤销历史、旧追加区和快照另占空间。相距很远的两个匹配可能需要读两遍文档，记草稿也可能重建底本。规模过大时拒绝整次操作，用户可缩小操作量或按单次替换。

本片仅接入内核。Windows 菜单、快捷键与对话框另行验收。
