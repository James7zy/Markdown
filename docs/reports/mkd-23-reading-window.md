# MKD-23 · Windows 窗口的阅读模式切换

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-23) · [本片规格](../specs/mkd-23-reading-window.md) · [计划](../plans/2026-12-20-mkd-23-reading-window.md) · [用法与原理](../devlog/mkd-23-reading-window.md) · [完整验收](../specs/mkd-23-source-reading-modes.md)

## 范围

基线 7eaecf7，关卡① ff1de12。dbf8bc1 先加入会失败的样式区间、按类查询和 GUI 自检用例。2214cbd 实现窗口切换：Ctrl+/ 或“视图 → 阅读模式”在 Parse 槽里从未保存快照生成阅读正文和行内样式区间，交给独立的只读编辑器显示；源码编辑器不参与切换。a8a5cb7、a293a25 处理关卡②首轮的两个次要发现和一项裁定；a64f037、d1721fa 处理复验发现的一个主要问题。

本片没有改动打包，0.1.4 的安装版和便携版不变。链接激活、图片像素、列表和引用缩进、段间距、跨模式滚动锚点留到后续切片。

## 研发验证

环境：Ubuntu 24.04 x86-64，GCC 13.3，CMake 3.28，Ninja 1.11，MinGW-w64 GCC 13-posix，Wine 9.0，Xvfb。

RED（dbf8bc1）：

```text
[FAIL] document_tasks_busy_reports_each_kind_until_its_event_is_collected
[FAIL] reading_style_runs_split_at_line_breaks_with_outer_first
[FAIL] reading_style_runs_split_nested_quotes_per_line
240 tests, 3 failed
FAIL: 561 steps, 44 failed
```

GREEN（d1721fa）：

```text
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
PASS: Windows smoke under Wine
note imprecise layout: heading checked at body size
PASS: 589 steps, 0 failed
PASS: GUI self-test under Wine
```

GUI 自检的 MKD-23 段落逐项覆盖规格验收第 1–4 条：
- 切换、标题、状态栏；
- 输入、删除、粘贴、剪切、撤销、重做和查找都被拦截，源码字节和已修改状态不变；
- 复制当前行和全选复制；
- 从 DirectWrite 布局读回粗体、斜体、删除线、等宽、下划线和灰色；
- 生成期间编辑后按新文本重新生成；
- Esc 取消不弹提示，取消后再开始也能生成；
- 磁盘改写后停止并提示；
- 新建前先退回源码，后台打开期间不能进入阅读模式；
- 9 MiB 文档提示超限，源码仍可编辑。

## 独立复验

测试专家（全新 subagent，只拿规格、待验提交和复跑命令）在 2214cbd 的独立工作树、复制的 Wine 前缀和 Xvfb :96 上执行三道门禁，全部通过：

```text
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
PASS: Windows smoke under Wine
PASS: 561 steps, 0 failed
PASS: GUI self-test under Wine
```

它另外写了以下探针，都没有发现失败：
- 同一段撤销、重做和选区脚本跑两遍，一遍不切换，一遍中途四次进出阅读模式，并在阅读模式里尝试输入、IME 字符、回车、Tab、各种删除、粘贴、剪切、撤销、重做、查找、替换、转到行、缩放和换行。两遍记录的 11 个源码状态（正文、锚点、光标、已修改、滚动位置）逐字节一致，阅读模式期间版本号不变。
- 进入阅读前留着打开的查找或替换对话框，在阅读模式里点“查找下一个”、“替换”和“全部替换”都不排队，正文不变。
- 阅读模式下保存写入的是源码。新建、恢复草稿、`open_path` 和真实的拖放都先退回源码。
- 嵌套样式按设计的属性组合读回，例如标题里的行内代码、引用里的链接、链接里的代码、链接里的图片。
- 查找和阅读同时排队时，两边的结束事件都被处理，计时器和状态标志最终都空闲。
- 样式区间超过上限（20 层引用，120 万条）时提示“结构上限”；快照超过预算（两次粘贴 37 MiB）时提示“内存预算”。两种情况都保持源码模式，可以继续编辑并另存。
- 宿主机上用独立实现的对照程序比对 `style_runs`，跑 20,000 个模糊输入，并检查排序、不跨行、同起点外层在前、上限恰好和少一条、取消。

日志和探针位于 `/tmp/claude-1000/s/366126453875/scratchpad/independent/`（本机临时目录）。

发现与处理：
1. 次要：Wine 下 `large` 没有真正检查就报了通过。a293a25 改为精确排版时必须放大、估算排版时必须保持正文字号，两种情况都真正检查。
2. 次要：开始、取消、再开始时，如果被取消的任务还没收回，第三次 Ctrl+/ 会被静默忽略。a8a5cb7 先加入会失败的用例（`FAIL: 569 steps, 4 failed`），a293a25 改为重新排队；只有 Parse 槽完全空闲时才算阅读任务结束，旧任务的取消事件不再吞掉新请求。
3. 架构师裁定：原实现只放大一至三级标题。改为一至四级依次放大（1.6、1.4、1.25、1.1 倍），五、六级与正文同大但加粗，规格同步更新。

第二轮复验（a293a25）：三道门禁通过，两项修复都成立。但发现一个主要问题，2214cbd 已经存在，首轮漏掉：
4. 主要：阅读请求还在排队时被取消（排在被取消的旧任务或正在进行的查找后面），`DocumentTasks::cancel` 直接删掉队列中的请求，不产生事件。窗口一直等不到 Parse 事件，等待标志不清，15 ms 计时器永远运行；在 2214cbd 上阅读模式从此无法再进入。a64f037 把测试专家的两个反例加入 GUI 自检，并新增 `expect-idle` 检查（`FAIL: 589 steps, 4 failed`）。d1721fa 改为与查找相同的判定：Parse 槽既无排队也无运行时，阅读任务即结束，没有事件时按取消处理。

第三轮复验（d1721fa）：三道门禁通过（`PASS: 589 steps, 0 failed`），没有新发现。
- 两个反例都恢复为空闲、源码模式、无提示。
- 新建、`open_path`、拖放三条退出路径，分别在请求排在查找后、排在已取消任务后、正在运行三种状态下执行，共 9 种组合。每种组合在退出后立即检查、800 ms 后再检查一次，都处于空闲、源码模式、无提示，正文正确。
- 代码审查确认没有其他途径能丢掉 Parse 事件，也不会在没有等待标志时收到 Parse 事件。
- 剩下一个理论情况：重启时 `SetTimer` 本身失败，此时不会有轮询，直到下一次请求。这属于操作系统失败路径，未能触发。

## 关卡②评审

评审 7eaecf7..a293a25 的改动：
- L3 新增的 `style_runs` 只在每个节点自己的范围内找换行，长行不会被反复扫描。区间总数设有上限，取消和分配失败时不交付结果。
- `DocumentTasks::busy` 只读现有状态，没有改变调度。
- 窗口沿用只读预览的 `displayed()` 做法，阅读正文是独立的编辑器，源码编辑器在切换中不被调用。编辑类命令、查找对话框通知、按键和字符输入在阅读模式下都被拦截。改变文档的三个入口（`load`、`cmd_new`、`check_drafts`）先退回源码。
- 计时器先更新状态、按需停止，再调用处理函数，避免弹窗期间重入。查找和阅读都以“本类任务不再排队或运行”为结束条件，不依赖一定会收到事件。
- 没有新增依赖、I/O 或框架，L2/L3 中立检查通过。

结论：通过。

## 已知缺口与下一步

- Wine 的 DirectWrite 不支持命中测试，窗口走估算排版，所以标题放大和比例字体只能在 Windows 上验证。
- Windows 11 实机的渲染、输入法和手动操作尚未验证。
- 无效文字的提示只在宿主机单测覆盖，因为编辑器在输入时已经拒绝无效 UTF-8。
- 通过模态“打开”对话框切换文档只覆盖到 `open_path` 和拖放。
- MKD-23 保持进行中。下一步是链接点击（经 MKD-15 策略）、图片像素、列表和引用缩进、段间距，然后打 0.1.5 包，在 Windows 实机试用。
