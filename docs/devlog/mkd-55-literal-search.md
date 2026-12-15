# MKD-55 · 让查找随时停下来

[验收记录](../reports/mkd-55-literal-search.md) · [接口约定](../specs/mkd-55-literal-search.md) · [线程模型](../adr/0010-document-tasks.md)

## 调用

已有 Editor::find 仍会同步查找。下例在未命名文档的编辑线程排队，队列的生命周期必须覆盖整个任务。

```cpp
std::optional<FindState> completed;
DocumentTasks tasks(editor, 16u << 20);
bool queued = tasks.request_find({}, "正文", true, true,
    [&](FindState state) noexcept { completed = state; });
// 每次空闲机会发出或取回一项任务。
auto event = tasks.pump(input_pending, {});
// 用户按取消时调用 tasks.cancel(TaskKind::Search)。
```

两个布尔参数依次为区分大小写和向前查找。快照预算按应用实际情况指定。已保存文件须分别提供绑定的磁盘版本和刚核对的当前版本。排队返回 false 表示请求无效，旧搜索也已取消。有效请求持有查询副本，后台上限 64 KiB。

发布在编辑线程完成。Found 时已选中命中范围，NotFound 保持原选区，ReadFailed 需报告读取错误。SelectionChanged 表示已保留用户的新光标。回调必须短小、不可抛异常或重入，弹窗等操作在 pump 返回后进行。取消、版本过期、快照不可用或工作异常时查看 TaskEvent，不能等候成功回调。当前窗口仍走同步入口。

## 为何以匹配起点划分范围

在 ababa 选中第一个 aba 后，再找下一处要能命中偏移 2。按选区末端继续会错过重叠匹配。搜索从选区起点后一个字节开始，再回绕一次。反向查找先处理起点之前的候选位置，反转查询与遍历方向，直接得到最近的上一处。

每次最多读 64 KiB，KMP 只带着已匹配的前缀长度进入下一块。若首字节无需大小写折叠且没有已匹配前缀，正向可直接找首字节。输入是已验证的 UTF-8，字节匹配不会落在字符内部。换行还要核对两侧，避免只选中 CRLF 的一半。读取失败与取消都会终止本次扫描。

**光标往返的边界**。若光标离开又回到相同位置且选区方向也相同，仅核对提交时的位置无法判断用户是否移动过。调用方应在移动发生时立即取消旧查询。
