# MKD-23 · 阅读视图的网页与锚点链接（4a）

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-23) · [本片规格](../specs/mkd-23-reading-links.md) · [计划](../plans/2026-12-21-mkd-23-reading-links.md) · [用法与原理](../devlog/mkd-23-reading-links.md) · [ADR-0014](../adr/0014-markdown-resources.md)

## 范围

基线 106a41d，关卡① 072b2ba（含 ADR-0014 的 2026-12-21 补充）。0e5d34f 先加入 `link_at`、`heading_for_anchor` 的空桩和会失败的单测与 GUI 用例。9ca73de 实现：阅读视图保留解析树，Ctrl+单击或回车触发，先核对版本，再用 `resolve_link` 解析；网页链接确认后交给系统浏览器，锚点跳到对应标题，其余情况只提示。5bc2f78/456153e 和 94356af/f4914ab 处理关卡②的发现。相对 Markdown 文档留到 4b。本片没有改动打包。

## 研发验证

环境：Ubuntu 24.04 x86-64，GCC 13.3，CMake 3.28，Ninja 1.11，MinGW-w64 GCC 13-posix，Wine 9.0，Xvfb。

RED（0e5d34f）：

```text
[FAIL] reading_heading_for_anchor_follows_github_slugs
[FAIL] reading_link_at_finds_the_innermost_link_under_an_offset
245 tests, 2 failed
FAIL: 645 steps, 26 failed
```

GREEN（f4914ab）：

```text
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
PASS: Windows smoke under Wine
PASS: 667 steps, 0 failed
```

## 独立复验

第一轮（9ca73de），由全新的测试专家 subagent 执行：三道门禁通过，验收 1–3 成立，没有阻塞问题，也没有安全漏洞。
- **GUI 探针**用精确像素点击和状态转储：
  - 普通单击、双击、Shift+单击都不会弹窗，也不会启动程序。
  - Ctrl+Shift+单击和 Ctrl+双击会弹窗，回答“是”之后才启动。
  - 光标在链接后面时按回车不触发；源码模式下的 Ctrl+单击和回车也不触发。
  - 锚点（含 `#%E4%BD%A0`）在 6000 行文档中能定位并滚动过去，已修改标记不变。
- **策略探针**：以下目标都被拒绝：
  - `file:`、`javascript:`、`mailto:`、`ms-settings:`、`shell:`；
  - UNC 路径、盘符路径、`//host`、`%2e%2e`；
  - 带空格、`%00`、`%5C`、用户信息或 0 端口的网址。

  代码中到达 `ShellExecuteW` 的路径只有一条：网页意图，并且回答“是”之后。

发现三个次要问题，以及锚点规则与 GitHub 的差异：
1. 保存之后，阅读视图被误判为过期，因为保存会让版本号加一。
2. Ctrl+单击按最近的光标间隙判断：点在链接前一个字的右半边会误触发，点在链接最后一个字的右半边反而不触发。
3. 网址中未转义的双向控制符会进入确认框，显示出来的网址与实际打开的不一致。
4. 锚点规则与 GitHub 有几处差异：表情和符号的处理、标题中图片替代文字的取舍、`x`/`x-1`/`x` 这种重复情况。架构师裁定保持现状（与 github.com 的计数方式一致），在 devlog 中注明。

处理：5bc2f78 先加入会失败的用例（`246 tests, 1 failed`、`FAIL: 660 steps, 7 failed`），456153e 修复：
- 保存前阅读视图有效时，保存后同步更新它对应的版本号；
- 点击位置落在光标间隙左侧时，取前一个字符；
- 策略拒绝未转义的双向控制符，并补充到 ADR-0014。

第二轮（456153e）：三道门禁通过，修复 1 和 3 成立。
- 保存后锚点能正常跳转。
- 测试专家没有找到任何能在阅读模式下改动正文的途径，所以“过期”分支只能靠阅读代码确认。
- 双向控制符在路径、查询串和片段中都被拒绝，转义后的形式仍可打开。
- 不换行时，按字符判断的边界点击全部正确。

但它从代码推断出两处遗漏：软换行时，点在行尾字符的右半边会误选下一行的第一个字（Wine 不支持精确排版，无法实测）；文档开头那个链接左侧的边距也会触发。94356af 先加入左边距的失败用例（`FAIL: 667 steps, 1 failed`）。f4914ab 新增 `TextView::char_at_point`：精确排版时直接取 DirectWrite `HitTestPoint` 的字符位置，点在文字之外就视为没有点中字符；估算排版时按字符格子判断。

第三轮（f4914ab）：三道门禁通过。在客户区内用 2414 次点击覆盖边界，全部正确，其中有中文、表情、相邻链接、行首行尾、边距和行尾之后的空白。从代码判断，软换行的情况也已处理，但仍待 Windows 实机确认。无新发现。

## 关卡②评审

- L3 只新增两个查询函数，基于现有解析树和可见区间。锚点去重用哈希表，不会随标题数量出现平方级开销。
- Ctrl+单击按 DirectWrite 返回的字符判断，不再靠光标间隙反推。
- 网页的启动只有一条路径：用户手势、版本核对、策略返回网页意图、确认框回答“是”。自检里只记录网址，不调用 Shell。
- 拒绝提示按错误种类给出原因；本片不访问任何本地文档。

结论：通过。

## 已知缺口

- 真实浏览器的启动和 `ShellExecuteW` 失败时的提示，只能在 Windows 11 实机上验证。
- DirectWrite 精确命中测试（含软换行）只能在 Windows 实机上验证，Wine 只覆盖了估算排版的路径。
- 解析器原有的问题：跨行的链接文字不会被识别为链接；嵌套链接时外层生效，与 CommonMark 相反。这些归 MKD-54 跟进。
- 下一片 4b：相对 Markdown 文档。
