# MKD-54 · 从 Markdown 原文找到结构与位置

[工单](https://hackers7corsair.atlassian.net/browse/MKD-54) · [语法和边界](../specs/mkd-54-parser.md) · [设计](../adr/0013-markdown-source-spans.md) · [验收](../reports/mkd-54-parser.md)

## 从一行文字开始

以 `# 甲🙂` 为例，标题节点的源码范围为 [0,9)，内容范围为 [2,9)。标记和空格占两个字节，“甲”占三个，表情占四个。若文件开头有 UTF-8 BOM，两段位置整体右移三字节。原件不会被转换为 UTF-16 或统一换行。一个标题出现多次时，大纲可用各自的源码起点定位。

```cpp
#include "markdown/parser.hpp"

auto source = markdow::memory_source("# 甲🙂\r\n");
std::atomic_bool stop{false};
auto parsed = markdow::md::parse(*source, stop);
if (parsed && !parsed.document.nodes.empty()) {
  const auto& doc = parsed.document;
  const auto& heading = doc.nodes.front();
  auto title = doc.text(heading.content); // "甲🙂"
}
```

`Document` 自持原字节，离开快照后仍能读取。`text` 返回借用视图，不能在文档销毁后使用。从编号 0 开始遍历顶层节点，处理完节点 i 后跳至 `nodes[i].next`。其直接子节点从 i+1 开始，也按 next 递进，在父节点的 next 之前停止。强调整段的源码包含首尾星号，文字叶子的正文不含星号。多行容器应逐个处理子节点，避免把换行后的引用符打印到正文。

## 下游怎样使用

- 标题的 value 是级别，有序列表存起始序号，任务项存勾选状态。表格存列数，单元格存对齐方式。行内代码和代码行不递归解释 Markdown。
- 链接和图片的 content 指向标签区间，target 为原始目标区间，不包含尖括号和可选的标题。围栏节点的 target 是语言等信息。资源策略必须另行判定目标，不能把这些字节直接用于打开文件或访问网络。
- 对不可变内存文本或其他 ByteSource 可直接调用 parse。编辑器把同一调用放进 `DocumentTasks::request(TaskKind::Parse, …)` 的工作函数。在结果收取前检查版本、取消和磁盘状态。测试入口为 tests/unit/test_document_tasks.cpp 中的 markdown_snapshot 用例。
- 默认允许表格、任务项和删除线。传入 `Limits{.extensions=false}` 可同时关闭。8 MiB 上限针对整个源字节，不代表解析器总内存上限。行数组、节点、临时结构和编辑快照另占空间。超限、取消或解析失败时保持源码，不展示部分结果。

## 本地复跑

```sh
scripts/build.sh
build/markdow-unit markdown_
scripts/test.sh
scripts/test-windows.sh
```

本片提供中立解析库和快照集成验证。0.1.3 的可执行程序没有阅读模式按钮。Windows 阅读模式、着色和大纲分属 MKD-23、MKD-74、MKD-73。
