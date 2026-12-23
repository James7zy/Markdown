# MKD-74：源码视觉增强与行号的产品验收

- Jira：[MKD-74](https://hackers7corsair.atlassian.net/browse/MKD-74)（MD-059）。原计划随 0.1.6 交付，0.1.6 只含 MKD-73，本需求的版本号待用户确定。
- 依据：[ADR-0007](../adr/0007-windows-daily-scope.md)、[ADR-0010](../adr/0010-document-tasks.md)、[ADR-0013](../adr/0013-markdown-source-spans.md)、[MKD-54 解析器](mkd-54-parser.md)。

## 用户行为

1. 源码模式中，标题、粗体、斜体、引用、链接、行内代码和代码块可以一眼分辨，Markdown 标记变淡但仍然显示、可编辑。
2. 可以显示或关闭行号。空格与换行标记默认不显示。
3. 中文、表情、软换行、选区与输入法位置保持正确。
4. 文档过大或结构过于复杂时不着色，输入与保存不受影响。
5. 着色只改变显示，文件内容、修改标记与撤销记录不变。

## 切片

| 切片 | 内容 | 规格 |
|---|---|---|
| 74a | 中立函数：由解析结果得到源码的样式区间与标记区间 | [mkd-74-source-runs.md](mkd-74-source-runs.md) |
| 74b | 窗口着色：后台解析、编辑期间的过渡、取消与超预算退回 | [mkd-74-source-colours.md](mkd-74-source-colours.md) |
| 74c | 行号与开关，选区、命中与输入法位置 | [mkd-74-line-numbers.md](mkd-74-line-numbers.md) |
| 74d | 内测包（MKD-46） | 待写，版本号待用户确定 |

## 边界

- 代码块内不按编程语言着色，不隐藏语法标记。
- 不改变源码的字号与行高：标题只用字重与颜色区分，行高一致才能保持滚动与命中位置稳定。
- 增量解析归 MKD-20，本需求每次全量解析。

## 当前状态

[74a 源码样式区间](../reports/mkd-74-source-runs.md)、[74b 窗口着色](../reports/mkd-74-source-colours.md)与 [74c 行号](../reports/mkd-74-line-numbers.md)已通过关卡②，尚未打包。

## 可能的假阳性

- 截图有颜色不等于位置正确：须读回指定偏移处的样式。
- Wine 没有 DirectWrite 命中测试，软换行、选区与输入法位置需 Windows 11 实机记录。
- 只用小文档看不出着色对输入的影响，74b 须用接近上限的文档检查。
