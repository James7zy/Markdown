# 切片报告 · S-001 Experiment 001 实验台

- 里程碑 M0 · 标签 Feature · Linear：待同步（Linear MCP 已注册，等待用户授权）
- 分支 `feature/s001-buffer-harness`，基于 `develop@10f6f13`
- 规格 [docs/specs/s001-buffer-harness.md](../specs/s001-buffer-harness.md) · 计划 [docs/plans/2026-12-06-s001-buffer-harness.md](../plans/2026-12-06-s001-buffer-harness.md) · Devlog [docs/devlog/s001-buffer-harness.md](../devlog/s001-buffer-harness.md)

## 结论先行

**实验台可用，门禁能抓住“悄悄丢字”，也能抓住违反接口语义边界的候选。**

- **基线**：平坦数组参考实现在 100 MiB 文档中部连续输入，P50 是 **2.94 ms/次**，因为每次插入都要搬移约一半文档。这是 S-003 / S-004 候选要打败的数字。
- **噪声**：各组合每操作 P50 的 CV ≤ 1.5%，P99 ≤ 4.9%。
- **打开耗时**：1 MiB 上噪声大（热缓存 typing 14.5%，冷缓存 130%），不用来区分候选；100 MiB 热缓存的 CV ≤ 2.9%，可以使用。
- **关卡②**：独立测试专家判 ACCEPT WITH FINDINGS。4 项 Important 已按 RED → GREEN 修复，最终版本 `5074ea8` 的门禁与基线均已重跑。

## 提交

| commit | 内容 |
|---|---|
| `7c12f0b` | docs：规格与计划（关卡①） |
| `53af774` | test：RED，全部单元测试与 CLI 门禁自检 + 编译通过的空桩（28 个测试中 26 个失败） |
| `284e0a0` | feat：FlatBuffer 参考实现 |
| `02b1104` | feat：确定性文档生成器 |
| `1b3b196` | feat：带期望结果的编辑轨迹 |
| `dae2618` | feat：轨迹校验器与故障注入自检 |
| `d2aa661` | feat：posix 平台后端与基准 runner（关卡②验收版本） |
| `e003e1a` | fix：轨迹覆盖 EOF / 越界语义；UndoAll 加上界（F1 及顺带发现的挂死） |
| `8fe8e6a` | fix：轨迹字节不再依赖实参求值顺序（F3） |
| `15d3912` | fix：中立检查覆盖 intrinsics、引号与空格 include、平台宏条件编译（F2） |
| `5074ea8` | fix：过期数据集自动重新生成；结果行记录 trace_hash（F4）——**最终版本** |

## 门禁结果（最终版本 `5074ea8`）

```text
$ scripts/test.sh
unit（32 个单元测试，含 9 个接口语义变异体与黄金哈希）、gen_64k、cli_check_flat_{typing,random,seek,mixed}、
cli_check_drop_edit / cli_check_line_off（须输出 "FAIL flat ..."）、neutrality_core / neutrality_allowed、
neutrality_rejects_*（11 种禁用写法须输出 "FAIL: ..."）、dataset_staleness
100% tests passed, 0 tests failed out of 22
neutrality check: PASS

$ markdow-bench check --impl flat ... --trace 64k-s1-random.trace --fault drop-edit:10
FAIL flat random: op 16 (checkpoint a=0 b=0): size expected 65322, got 65319
$ markdow-bench check --impl flat ... --trace 64k-s1-seek.trace --fault line-off:1
FAIL flat seek: op 4 (line_start a=875 b=0): value expected 41848, got 41849
```

## 噪声基线（`flat`，`5074ea8`，每组 5 个独立进程）

环境：Linux 6.8.0-111，x86_64，13th Gen Intel Core i5-13400，gcc 13.3.0，`-O2 -DNDEBUG`。复现：`scripts/benchmark.sh`；原始行见 `research/results.tsv`。

| 数据集 | 轨迹 | 缓存 | 采样数 | 打开 ms（CV%） | P50 ns（CV%） | P99 ns（CV%） | 峰值 RSS KiB |
|---|---|---|---:|---:|---:|---:|---:|
| doc-1m-s1 | typing | 热 | 20401 | 0.77（14.5） | 6 797（0.1） | 9 286（1.3） | 9 188 |
| doc-1m-s1 | random | 热 | 20118 | 0.74（4.0） | 5 816（0.5） | 226 774（4.9） | 8 984 |
| doc-1m-s1 | seek | 热 | 20000 | 0.71（2.3） | 85（1.5） | 277（1.6） | 7 536 |
| doc-1m-s1 | typing | 冷 | 20401 | 7.07（129.8） | 6 814（0.4） | 9 182（2.1） | 9 168 |
| doc-100m-s1 | typing | 热 | 5101 | 91.00（2.1） | 2 942 729（0.3） | 3 360 466（1.9） | 229 636 |
| doc-100m-s1 | seek | 热 | 5000 | 91.20（2.9） | 234（2.0） | 823（3.1） | 139 120 |
| doc-100m-s1 | seek | 冷 | 5000 | 739.23（14.0） | 231（0.8） | 810（0.8） | 139 148 |

读法：

- **typing 的 P50 随文档大小线性增长**（1 MiB 6.8 µs → 100 MiB 2.9 ms）：平坦数组在中部插入要搬移后半段。这正是 Piece Tree / Rope 要解决的问题。
- **random 的 P99 达 227 µs**：编辑之后的第一次行查询会重建整个行索引。候选需要增量维护行信息，才能压低这条尾部。
- **100 MiB 的峰值 RSS 约 224 MiB，是文档的 2.2 倍**：`std::string` 扩容时会复制一份。这项也作为候选的内存对照（constraints.md 规定候选不得超过参考值的 1.5 倍）。
- **按 constraints.md 的收益门槛（> 2 × CV 且 ≥ 5%）**，每操作 P50 已足够稳定，可以判定收益。1 MiB 打开耗时的噪声（冷缓存 130%，测试专家复跑时为 96%，均由单次离群值造成）太大，不作为判定指标。冷缓存打开只看 100 MiB。
- **seek 的 P50（85 / 234 ns）接近 `steady_clock` 自身开销**：候选在 seek 上的改进很难与计时误差区分。这一点由测试专家指出，S-005 裁定时需注意。
- **与 `d2aa661` 首轮基线一致**：typing 与 seek 的 P50 差异在 2% 以内。random 的采样数从 20000 变为 20118，因为 F1 加入了边界探测；这组数字以本表为准。

## 关卡② 独立验收

测试专家是一个全新的 subagent，只拿到规格、计划、待验 commit `d2aa661` 和复跑命令。它在独立 git worktree 中复跑全部门禁与完整基线，并针对接口语义做了变异测试。

- **结论：ACCEPT WITH FINDINGS。**两个必需门禁通过，A1–A7 按规格字面全部通过。
- **数据集可复现**：它独立生成的数据集与研发生成的逐字节一致（sha256）。
- **故障注入**：逐一丢弃 64 KiB 三类轨迹中的每一次编辑（共 4 363 次），并在 1 MiB / 100 MiB 上抽样，**没有一次漏过**。
- **它指出的问题**：门禁对“丢字”可靠，但对接口语义的边界条件存在假阳性。

| # | 级别（重新定级后） | 发现 | 处理 |
|---|---|---|---|
| F1 | Important | 轨迹从不查询 `line_of(size)`、越界行号与偏移、越界或反向 `read`、非法 UTF-8、校验顺序。7 个违反规格的变异体在所有轨迹上都能通过 | `e003e1a`：random / seek 拿出 2% 的步数做边界探测，编辑类轨迹以“空栈撤销”开头；9 个变异体单元测试 RED → GREEN |
| — | Important（修复 F1 时发现） | `UndoAll` 在 `undo()` 一直返回 `Ok` 时死循环，一个有 bug 的候选会让门禁挂死 | 同上：上界设为轨迹中的编辑数，超出即判失败 |
| F2 | Important | 中立检查漏掉 `<emmintrin.h>`、`<pthread.h>`、`"unistd.h"`、`# include`、`#ifdef _WIN32` 等 | `15d3912`：独立脚本加 11 个禁用写法夹具；修复前 8 个漏过（RED），修复后全部抓住 |
| F3 | Important | random 轨迹的一次调用中两个实参都消耗随机数，求值顺序未定义：GCC 从右到左，Clang 从左到右，跨编译器生成的轨迹会不同，违反 ADR-0002 第 2 条 | `8fe8e6a`：拆成独立语句；用 64 KiB 种子 1 夹具的黄金哈希锁定（去掉修复时 RED） |
| F4 | Important | 数据集只要文档文件存在就复用，旧轨迹配旧期望值会被静默重放；结果行没有轨迹身份 | `5074ea8`：生成器指纹 + 过期自动重新生成；结果行新增 `trace_hash`；`dataset_staleness` RED → GREEN |
| F5–F8 | Minor | 故障自检未断言退出码；`--fault` 可能悄悄不生效；轨迹只做结构校验；结果行部分字段不完整 | 推迟，作为 Q-001–Q-004 进入 Linear（Quality） |

已接受的边界（不修复）：编辑丢失但其撤销记录保留、并在中间无检查的情况下立即被撤销，这种情况观察不到。真实缺陷同样会出现在未被撤销的编辑上，届时会被抓住。

## 架构师评审（关卡②）

**通过，可以合入 `develop`。**

- **规格**：A1–A7 满足，规格的“可能的假阳性”四条都有对应防护，并已用变异体和故障注入实测。
- **ADR-0002**：L2 代码零 OS / ISA 头文件，现在有一道更严的门禁守着；平台代码只在 `src/platform/posix/`。
- **复跑**：修复改动了生成器与校验器，因此在最终版本 `5074ea8` 上重跑了全部必需门禁与完整基线（上表），没有沿用 `d2aa661` 的通过结论（delivery.md“合入前确认验收与 review 对应最终提交”）。
- **修复的复核方式**：F1–F4 都是先写失败测试再修。按 executing-plans 规程不再派第二个 reviewer，以测试结果作为复核依据。
- **研发代做的裁定**（详见下文“研发裁定”）：单一 RED 提交、`replay()` 拆分、文档哈希检查放在 CLI、mixed 留给留出种子、WILL_FAIL 改为匹配输出。测试专家逐条审阅后认为可以接受。

## 研发裁定（执行中代用户做出的决定）

1. 全部测试放进一个 RED 提交，不按任务分别提交：协议规定每片只能有 1 个测试提交，且协议优先于技能。代价：RED 历史粒度较粗。
2. 平台文件 I/O 提前到 Task 5 实现，`gen` / `check` 需要它。代价：无。
3. 增加 `replay(buf, trace, op_ns*)`，计时与校验共用一个回放循环。代价：多一个公开函数。
4. 文档哈希检查放在 CLI 而不是 `replay_and_verify`：手工构造的轨迹 `doc_hash=0`。代价：库调用方需要自己检查。
5. 故障自检用 `PASS_REGULAR_EXPRESSION "^FAIL flat "` 代替 `WILL_FAIL`：后者把用法错误也当作“预期失败”，已实测会漏判。代价：无（退出码断言见 Q-001）。
6. `benchmark.sh` 不跑 mixed：constraints.md 规定 mixed 只配留出种子 9001。代价：mixed 基线推迟到 S-005。
7. `results.tsv` 重置为表头：修复前的 35 行使用了已被替换的轨迹，旧数据保留在 git 历史中（`d2aa661` 时的报告草稿）。代价：无。

## 已知缺口

- **Windows x86-64 未覆盖**：MinGW-w64 与 Wine 未安装，`platform/win32` 属于 S-002。
- **cache miss 等硬件计数器未采集**：没有 perf，见 ADR-0001。
- **1 GiB 压测与留出种子 9001 的 `mixed` 轨迹**属于 S-005。
- **Linear 未同步**：MCP 服务器已注册，等待用户在 `/mcp` 中完成授权。授权后，架构师创建 S-001–S-008 与 Q-001–Q-004 并回填编号（见 CONTEXT.md）。
- **F5–F8**：Minor，见 Q-001–Q-004。

## 下一步

S-002（Windows 工具链与门禁）与 S-003 / S-004（候选实现）可以并行，按 Linear 排序进行。
