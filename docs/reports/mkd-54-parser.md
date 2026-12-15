# MKD-54 · 全量语法解析与原文位置

[任务](https://hackers7corsair.atlassian.net/browse/MKD-54) · [语法矩阵](../specs/mkd-54-parser.md) · [架构决定](../adr/0013-markdown-source-spans.md) · [计划](../plans/2026-12-15-mkd-54-parser.md) · [用法](../devlog/mkd-54-parser.md)

## 验收范围

0.1.4 的中立解析库，解析整个输入，固定语法版本 1。按 [CommonMark 0.31.2](https://spec.commonmark.org/0.31.2/) 选取 46 个样例，表格按 [GFM 0.29-gfm](https://github.github.com/gfm/#tables-extension-) 198、199 定位。另测复选框和删除线、相对图片及中文链接。输入为不可变 ByteSource，输出保存源字节、先序节点、子树边界和左闭右开的原文范围。

## 研发与复验路径

以 acee00d 为基线，26e2dba 通过关卡①。a8e17e5 的空桩在 9 组行为测试上失败，969a0c9 通过。追加反例 877db16 在 11 组测试中有 1 组失败。仅含转义竖线的标题被误判为单列表格，粗体与斜体共用结尾三个星号时没有识别嵌套。08ee646 按实际分列结果识别表格，并核对内层开符，11 组全过。

环境为 Ubuntu 24.04 x86-64、i5-13400、GCC 13.3、MinGW 13-posix、Wine 9.0。证据根目录为 ~/.cache/mkd54-parser-1797334196147。red、red2、green、green3 为开发阶段对照。运行下列命令可重跑仓库内的测试。

```sh
scripts/build.sh
build/markdow-unit markdown_
scripts/test.sh
scripts/test-windows.sh
```

- 固定种子 54014，用 800 组含 Markdown 标点、多字节内容和混合换行的短文档比较两次解析与原件，检查 UTF-8 边界、父子包含、同层顺序和子树终点。独立失败分支覆盖读第二块失败、读取时取消、非法 UTF-8、NUL、源长度、列数、深度、行数、节点和工作量上限。任务槽用未保存文本，先取消，再插入字符使旧结果失效，最后正常提交并撤销。
- oracle.sh 仅用于测试，读取 CommonMark 的 [spec.json](https://spec.commonmark.org/0.31.2/spec.json)，从节点递归重建这些示例的预期 HTML。46 例逐字节一致。程序没有通用 HTML 渲染入口。仓库测试直接核对节点与源区间，无需联网。
- san.sh 在断言、AddressSanitizer 与 UndefinedBehaviorSanitizer 下执行 100000 组额外输入。另将 11 种字符分别重复至 8 MiB。普通字母可解析，连续引用符、未闭合方括号及大量转义符触发预算，返回空结果。这些是健壮性观察，未测量实机时延。
- alloc.sh 在 Linux 及 Wine 下分别让同一文档的 20 个分配点各失败一次，所有失败均为 NoMemory，无残缺节点或源字节，之后重试一致。corpus.sh 核对仓库跟踪的 Markdown 文档，检查源字节完全保留及结构不变量。此项不判断文档排版效果。

## 限制

仅声明矩阵中的子集。复杂分隔符组合、自动链接、实体解码、跨行行内配对、引用式链接及其他语法差异见规格。输入超过预算时由后续界面提示并回到源码。只记录资源目标位置，不读取图片或启动链接。Windows 阅读模式和用户可见的样式仍需后续版本验证。MKD-47 尚无已验证的远端 Windows CI，本地两道命令均已接入这些测试。

## 关卡②首次退回

08ee646 的独立环境在 46 个 CommonMark 和 2 个 GFM 官方示例上各验证 12 种变体，覆盖有无 BOM、LF、CRLF、CR 和末行有无换行，576 次均与参考输出一致。首次独立审查指出 P4 的常驻回归不足。虽然内存失败已通过外部探针，仓库单测还不能发现将其误报成读取失败的改动。

b7282df 补充计划。mutation.sh 在临时编译副本中仅将 NoMemory 改为 ReadFailed。新用例在第二个块抛出 std::bad_alloc，错误分类变体失败，未变的正式实现通过。03dc88a19a67e17a21396654c349bf5d848c5b62 将该断言、无源字节与无节点、后续可正常解析接入公共测试。用 git diff 核对自首次候选以来 src、CMakeLists.txt 和 scripts 无差异。

## 最终复验

原文摘自 red3、green4 以及 v2- 前缀的 host、wine、oracle、corpus、alloc 和 san 日志。

```text
1 tests, 1 failed
12 tests, 0 failed
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 229 tests, 0 failed
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
46 official examples, 0 mismatches
174 docs, 608049 bytes, 20680 nodes, 0 failures
PASS: 20 allocation failures, no partial document, recovered on retry
PASS: 20 allocation failures, no partial document, recovered on retry
PASS: seed 54, 100000 inputs
```

独立复验日志与脚本在 independent2 下。rerun.sh 复跑主机 45 项、中立检查、Wine 229 项、解析专项 12 组、576 种样例组合、65532 至 65538 七组边界和 13 例额外输入。probe.log 验证了精确预算边界、读取失败、内存不足、编辑往返、磁盘版本变化、运行中取消及撤销重做。种子 541985 的 30000 组输入各跑两次，22262 组成功，7738 组按预算拒绝，结果一致。mutations.sh 在独立编译副本上分别注入错误码、残留源字节、残留节点三个错误，新增常驻测试均能检出，正式实现通过。

独立测试专家和架构师复核 acee00d 至 03dc88a，P1 至 P4 通过。首轮反馈已形成回归。模块只依赖中立核心，位置从原始字节产生，未复刻文件接口或调度器。层间依赖、扫描和结构上限及失败路径通过本片评审，允许线性合入。下一步按 MKD-15 约束目标与本地资源。
