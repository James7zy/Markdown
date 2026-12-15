# MKD-55 · 可取消普通查找验收

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-55) · [验收条件](../specs/mkd-55-literal-search.md) · [计划](../plans/2026-12-15-mkd-55-literal-search.md) · [用法](../devlog/mkd-55-literal-search.md) · [实验与原始记录](../../research/experiments/002/README.md)

2026-12-15，从 417a76d 分支，3b1f103 定义范围，418e81d 红灯，1705c82 实现扫描及发布，35709f5 固定实验，59ea4a3 加速正向查找。

## 门禁复跑

Ubuntu 24.04.3 x86-64，i5-13400，GCC 13.3，CMake 3.28.3，MinGW-w64 GCC 13-posix，Wine 9.0。独立复验使用另一份干净工作树。

```bash
scripts/test.sh
build/markdow-unit literal_search
build/markdow-unit editor_find
scripts/test-windows.sh
source scripts/windows-env.sh
"$WINE" build-win/markdow-unit.exe literal_search
scripts/test-gui.sh
```

```text
7 tests, 7 failed
7 tests, 0 failed
5 tests, 0 failed
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 201 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

前两行分别为新增专项在空桩和实现的结果，第三行为已有 editor_find 专项。Windows 交叉构建后在 Wine 的新增专项也是 7/7。

## 证据

- S1、S2 验证正文 U+FEFF 与原始 BOM 的区别、无效 UTF-8、ASCII 折叠、跨 64 KiB 的多字节字符和 CRLF、超过单块的查询、重叠、反向与回绕。模拟 5 GiB 加一字节的源，靠近结尾查找在两种方向都只用一次读取。随机种子 55039 将全部合法命中位置排序取参考值，100,000 例含 21,603 次命中，差异为零。ASan 与 UBSan 重跑该对照通过。
- S3 在首次读之前及首次读期间发出取消，分别观测到 0 次及 1 次读取。中途读取失败直接报告 ReadFailed。有效匹配不能越过 CRLF 中点，必要的单字节邻读也遵守取消和错误检查。
- S4 在实际 PieceTree 快照上验证查询副本、编辑线程回调、选区移动、撤销、编辑、换词、显式取消、过长查询、磁盘身份变化及读错。检查实际选区、历史和脏标记。投递成功与查找成功分别由 TaskState 和 FindState 表示。
- S5 在固定 100 MiB 文档上各做五个独立进程重复。预留种子 9001 的正向无命中中位数从 233.245 ms 降至 28.147 ms。独立复测降幅 86.18%。详见实验 002，收益限定于相同查询条件。

## 1 GiB 末尾首次命中和取消

生成正好 1,073,741,824 字节的文件，前部为 ASCII x，最后 10 字节为 UTF-8 的“终点🙂”，无换行。SHA-256 为 f1b374c77e7e747d6a9a3d8ee6d27a39a711ca43861a29f21d76cecc92c8747d。按 open_document_source 创建临时稳定底本，Editor 打开后在热缓存上测量。打开、校验和建树在计时区间之外。

同一进程三轮，任务预算 16 MiB。每轮光标归零，区分大小写，从 request_find 前计到 pump 返回并选中最后 10 字节。随后查找 absent，在第 8 次底本读取完成后请求取消，从调用 cancel 前计到取回 Cancelled，核对未发布且无选区。按 25 微秒间隔检查就绪，含检查间隔及文件版本核对。以下单位为微秒，读取次数仅计算快照对底本的访问。

| 提交 | 命中三轮 | 每轮命中读数 | 取消三轮 | 取消读数 | 进程最大 RSS KiB |
|---|---|---|---|---|---|
| 1705c82 | 2253206 / 2258591 / 2252378 | 16384 | 160 / 158 / 161 | 8 / 8 / 8 | 5696 |
| 59ea4a3 | 189756 / 175693 / 182901 | 16384 | 88 / 82 / 82 | 9 / 8 / 8 | 5424 |

本机场景证据位于 ~/.cache/mkd55-search-1797328639311，含 sample.cpp、run、search.tsv、optimized.tsv、diff.cpp、sanitize.log 及 independent 目录。未测冷缓存、原生 Windows、输入至结果可见耗时、反向或大小写折叠时的最坏耗时。上述 1 GiB 三轮仅为场景观测，实验判定依据独立进程记录。

## 独立关卡②与架构评审

独立验收通过。宿主 44/44，Wine 201/201，两端新增专项各 7/7。种子 2026121555 独立比对 202,800 例，命中 170,482、未命中 32,318，全部一致。额外覆盖邻字节读错、取消、原文和新增片段跨界、选区方向翻转与重做。独立 1 GiB 热文件采用十份种子 1 文档加填充和末尾唯一命中，直接调用 find_literal，五进程中位 275.959 ms，第 8 MiB 置停到函数返回中位 13.827 微秒。底本、调用入口和计时区间与上表不同。

自测另跑旧窗口同步入口，未接后台。原文摘录如下。

```text
PASS: 217 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI self-test under Wine
```

两个边界影响后续工作。

- 若用户移动后回到完全相同的锚点和光标，发布检查无法区分往返。按 ADR-0010 由 MKD-50 在移动时取消，并覆盖往返测试。
- 100 MiB 反复 ab，精确正向查找 a终点🙂，独立五次中位数由 290.798 增至 309.261 ms，回退 6.35%。固定实验 002 四组达标，保留候选。额外反例列入 [MKD-83](https://hackers7corsair.atlassian.net/browse/MKD-83)，跟踪首字节密集时的耗时。

架构师批准合入。命令仅在编辑线程更新状态，扫描器读稳定来源，按起点区间独立回绕。MKD-55 保持进行中，下一步接入 Win32。结果分批、替换事务、实机文件保护和性能仍待验证。
