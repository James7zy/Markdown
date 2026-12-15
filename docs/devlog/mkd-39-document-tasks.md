# MKD-39 · 让后台读者交回结果

[设计](../adr/0010-document-tasks.md) · [验收与原始数据](../reports/mkd-39-document-tasks.md)

搜索一个很长的文件时，用户可能已经改了查询、撤销了编辑，甚至打开了另一个文件。仅检查返回的偏移是否落在文件内，可能把光标移到无关段落。现在由编辑线程决定何时接受后台结果。

## 最小用法

以下例子统计未命名 PieceTree 文档的总字节数，包含可能存在的 BOM。示例用常数时间读取大小演示交接。真实扫描应在每次分块读前后检查停止标志。

```cpp
uint64_t visible_size = 0;
DocumentTasks tasks(editor, 1u << 20);
tasks.request(TaskKind::Index, {}, [&visible_size](const ByteSource& src,
                                                   const std::atomic_bool& stop) -> DocumentTasks::Publish {
  if (stop.load()) return {};
  return [&visible_size, n = src.size()]() noexcept { visible_size = n; };
});
// 编辑线程在每个空闲机会调用一次，检查返回状态。
auto event = tasks.pump(input_pending, {});
```

- 将队列和结果容器保留到任务结束，编辑器地址固定，先销毁队列。有路径的文件在 request 时传入已保存版本，在 pump 时传入刚核对的版本。查不到时拒收。
- 有输入先处理输入。Started 后继续在后续空闲机会取回，只有 Published 执行过发布命令。SnapshotFailed 可检查具体错误。不要在编辑线程循环等待。
- 更换查询时再次 request 同一类型。仅移动光标不会推进编辑代次，如需从新位置开始则取消并重发。取消和关闭后仍需收回工作者的引用。工作线程不得等待界面，也不能保留借来的字节源。
- 搜索、索引、解析各保留一个待发请求，依次取用。不同类型之间不抢占运行中的读者。参数和结果大小由调用者限制。

本次仅交付无窗口接口。现有 Windows 窗口仍同步打开和查找，0.1.2 安装包不变。
