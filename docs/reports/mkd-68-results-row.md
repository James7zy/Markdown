# MKD-68 切片报告：F8 结果行字段补全

- Jira：MKD-68（F8，S-001 推迟项 Q-004）· 规格 [docs/specs/mkd-68-results-row.md](../specs/mkd-68-results-row.md) · 计划 [docs/plans/2026-12-12-mkd-68-results-row.md](../plans/2026-12-12-mkd-68-results-row.md) · devlog [docs/devlog/mkd-68-results-row.md](../devlog/mkd-68-results-row.md)
- 提交：RED `5d06bee` → GREEN `7fd15cb` → 迁移 `f59450f` → 关卡② RED `c4cca47` → 修复 `f643f83` → 去耦合与文档（本提交）

## 结果

- `markdow-bench run` 的结果行由 `format_result_row` 统一产出：必填列为空、含制表符或换行、缺列、未知列、内存列不是正整数或 `na`、或者一列内存都没量到，都以退出码 2 失败，stdout 不写任何内容；写 stdout 失败（如磁盘满）同样退出码 2。
- 表头 27 列：`peak_rss_kib` 后新增 `peak_working_set_kib`、`private_usage_kib`（Windows，MD-057 / MKD-69 填值）；posix 写 `na`。
- `platform::memory_stats()` 取代 `peak_rss_kib()`。
- `research/results.tsv` 已迁移：只插入两列 `na`，去掉新列后与迁移前逐字节一致。
- `scripts/benchmark.sh` 追加前先跑 `scripts/check-results-header.sh`：表头不一致就拒绝追加，文件不存在就写表头。
- 生成器指纹仍为 `e6420e8688052183`。

## 门禁

`scripts/test.sh`：`100% tests passed, 0 tests failed out of 38`，`neutrality check: PASS`；单测 `66 tests, 0 failed`。

## 关卡②（独立测试专家）

首轮：C1–C9 全部 PASS，发现 1 个 Major、2 个 Minor：

| # | 级别 | 发现 | 处理 |
|---|---|---|---|
| M1 | Major | `cli_run_row_complete` 里对内存门禁的检查永远不会失败：`pipefail` 下 `grep -q` 判断恒假；且前面已打印 PASS，ctest 只匹配首行 | 先写 RED（改名 `commit` 列的假 bench 必须 FAIL），再改为最后才打印 PASS，并要求门禁接受改标为 doc-1g 候选的行 |
| m1 | Minor | `benchmark.sh` 追加前不检查文件表头 | 新增 `check-results-header.sh`，两条 ctest |
| m2 | Minor | `fputs` / `fflush` 结果未检查 | 检查并退出 2；ctest `cli_run_write_failure`（stdout 重定向到 `/dev/full`） |

复验：三项均修复，无新 Blocker / Major。复验提出 1 个 Minor：格式检查与 64 MiB 门禁耦合（64 KiB 运行内存偏大时会误报）。已在改标行中把 `peak_rss_kib` 置为 1，只验证“门禁能读这一行”。

## 架构师评审

通过。`result_row` 位于 `benchmarks/buffer`（中立检查覆盖）；平台差异只在 `MemoryStats` 的字段取值。

## 已知缺口与下一步

- Windows 两列的真实取值属于 MKD-69（MD-057），随 MKD-47 切片实现。
- 下一切片：MKD-47 MD-018 Windows 工具链 + MKD-69。
