# 切片报告 · MKD-64 MD-001 收口：字节源与绝对内存门禁

- 里程碑 M1 · 标签 Feature · Jira：MKD-64（MD-001），MKD-65（F5）、MKD-66（F6）、MKD-67（F7）
- 分支 `feature/mkd-64-byte-source`，基于 `develop@c9845dc`
- 规格 [docs/specs/mkd-64-byte-source.md](../specs/mkd-64-byte-source.md) · 计划 [docs/plans/2026-12-12-mkd-64-byte-source.md](../plans/2026-12-12-mkd-64-byte-source.md) · Devlog [docs/devlog/mkd-64-byte-source.md](../devlog/mkd-64-byte-source.md) · 决策 [ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md)

## 结论先行

**尺子已经能量到“超过内存仍能打开”：候选可以只引用原文件，内存门禁与文件大小无关。**

- `TextBuffer::load` 改为从 `ByteSource` 加载；posix 文件字节源用 `pread` 按需读取。
- 两层内存门禁就位：日常的元数据门禁（64 KiB 对 4 MiB），基准的 `doc-1g` 峰值 RSS ≤ 64 MiB。两层都有反向自检，证明门禁能失败。
- F5–F7 修复：故障自检必须退出码 1；故障未生效时报错；轨迹回放前做语义校验。
- 生成器指纹改动前后都是 `e6420e8688052183`，轨迹与期望结果逐字节未变。
- `doc-1g` 已生成，参考实现在 1 GiB seek 轨迹上通过。

## 提交

| commit | 内容 |
|---|---|
| `c987e6e` | docs：规格与计划（关卡① 批准） |
| `b772b27` | test：RED，31/55 单元测试与 10 个 ctest 失败，空桩可编译 |
| `3a23306` | feat：`ByteSource`、内存字节源、`FlatBuffer::load(source)`、`resident_bytes()` |
| `8815792` | feat：posix 文件字节源；CLI 改用它加载文档 |
| `ab5f95c` | feat：元数据门禁 |
| `59e68f3` | feat：`doc-1g` 峰值 RSS 门禁接入 `benchmark.sh` |
| `c50d606` | fix：F5 故障自检断言退出码（MKD-65） |
| `d43bf8e` | fix：F6 未生效的故障报错（MKD-66） |
| `8e44fd4` | fix：F7 轨迹语义校验（MKD-67） |
| `291fb7d` | test：RED，关卡② 发现的 4 个 Minor |
| `f49ab1b` | fix：内存门禁不能空转通过 |

## 门禁结果（最终版本 `f49ab1b`）

```text
$ scripts/test.sh
100% tests passed, 0 tests failed out of 31
neutrality check: PASS
$ build/markdow-unit | tail -1
56 tests, 0 failed
$ build/markdow-bench fingerprint
e6420e8688052183
```

`doc-1g`（B12，`8e44fd4` 构建，`f49ab1b` 未改动生成与校验路径）：

```text
$ scripts/ensure-dataset.sh build/markdow-bench benchmarks/datasets 1g 1
Elapsed (wall clock) time: 9:30.66      Maximum resident set size: 3403300 KiB
$ build/markdow-bench check --impl flat --doc benchmarks/datasets/doc-1g-s1.md --trace benchmarks/datasets/1g-s1-seek.trace
PASS flat seek: all 2002 ops match
Elapsed (wall clock) time: 0:04.51      Maximum resident set size: 1314564 KiB
```

参考实现在 1 GiB 上峰值约 1.25 GiB（全文副本加行表），这正是它豁免门禁的原因；生成时约 3.2 GiB。环境：Linux 6.8.0-111-generic x86_64，i5-13400，GCC 13.3.0，`-O2 -DNDEBUG`。

## 关卡② 独立验收

全新 subagent 测试专家，只拿规格、待验 commit 与复跑命令，在独立 worktree 中验证。

- 第一轮（`8e44fd4`）：B1–B11 全部通过，没有 Blocker 或 Major。另做了 15 个对抗轨迹、文件截短、目录与 `/dev/null`、信号退出、CRLF 与列乱序等实测；种子 2/7/9001 × 64k/1m × 四类轨迹没有误拒。
- 发现 4 个 Minor，都属于门禁可能被骗过的情形：

| # | 发现 | 处理 |
|---|---|---|
| 1 | 内存门禁在空文件、只有表头、`peak_rss_kib` 为空或 0 时仍判 PASS | 修复：没有候选行或峰值不是正整数都判 FAIL |
| 2 | 内存门禁扫描整份累积的 `results.tsv`，历史超限行会让门禁永久失败 | 修复：`benchmark.sh` 传入本次 commit，只检查本次的行 |
| 3 | `load()` 恒失败的候选能通过元数据门禁 | 修复：加载失败或 `size()` 不对即判不通过 |
| 4 | `expect_exit.sh` 合并了 stdout 与 stderr，规格写的是标准输出 | 修订规格：F6 的 `never fired` 走 stderr，合并是有意的 |

- 复审（`8e44fd4..f49ab1b`）：4 项全部确认修复，没有新缺陷；31/31 通过。

## 架构师评审（关卡②）

- **ADR-0002**：`byte_source.hpp/.cpp` 只用标准库；`pread`、`fstat` 只在 `platform/posix`。中立检查通过。
- **ponytail**：没有引入块缓存、后台扫描或 mmap，它们分别属于候选实现、MD-008 和单独实验。`read_file` 已无调用方，删除。
- **接口取舍**：`load` 接收 `shared_ptr<const ByteSource>`，代价是一次引用计数，换来候选持有原文件区间时不会悬空。`resident_bytes()` 是自报数字，由进程峰值 RSS 门禁兜底。
- **评分口径**：本切片没有修改 constraints.md 的数值，只把 ADR-0003 已写入的门禁接进工具，因此不需要“两轮实验之间”的口径变更记录。

结论：通过，可以合入。

## 已知缺口

- 两层内存门禁目前只用反向自检证明“能失败”，还没有判过真实候选；第一个真实对象是 Piece Tree（MKD-59）。
- `validate_trace` 的 CLI 接线只有单元测试覆盖校验函数；`check`、`run` 中的两行调用没有专门的 CLI 测试。
- `validate_trace` 不做不依赖内容的 UTF-8 检查（如期望 `Ok` 但文本非法）；参考实现回放能兜住，规格未要求。
- 短读与 `EINTR` 只做了代码审读，没有故障注入。
- `scripts/test-windows.sh` 未运行：MinGW-w64 与 Wine 未安装，随 MKD-47。
- MKD-64 本身不关单：BOM / 疑似二进制的拒绝策略和只读视图合同仍未完成。

## 下一步

1. F8（MKD-68），然后 MKD-47 MD-018 Windows 工具链与 MD-057（需要用户安装 MinGW-w64 与 Wine）。
2. MKD-59 MD-006 Piece Tree：第一个要过两层内存门禁的候选。
3. Jira 整理的剩余步骤（28 张单的正文、依赖链接、状态与标签）。
