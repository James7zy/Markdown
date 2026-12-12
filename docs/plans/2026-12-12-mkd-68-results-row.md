# MKD-68 F8 结果行字段补全 实施计划

**目标：** 结果行由一个带校验的格式化函数产出，表头新增 Windows 内存预留列，已有结果迁移到 27 列。

**规格：** [docs/specs/mkd-68-results-row.md](../specs/mkd-68-results-row.md)

**执行方式：** 主会话自实现（executing-plans），关卡② 派独立测试专家。

## 全局约束

- C++23、零第三方依赖；`benchmarks/buffer/result_row.*` 属于 L2 中立代码，不含 OS 头文件（`check-neutrality.sh` 覆盖 `benchmarks/buffer`）。
- 提交顺序：RED（仅失败测试与桩）→ GREEN（实现）→ 迁移与文档。

## 任务

### 任务 1：RED

- 新建 `tests/unit/test_result_row.cpp`：规格 C1–C4 的六个单测，以及 C5 `memory_stats_posix`。
- 新建 `benchmarks/buffer/result_row.hpp/.cpp`：`kResultColumns`、`result_header()`、`format_result_row()` 声明，桩实现返回空串 / `std::unexpected("unimplemented")`。
- `src/platform/platform.hpp` 增加 `MemoryStats` 与 `memory_stats()`；posix 桩返回空结构。
- 新建 `tests/scripts/check_results_tsv.sh HEADER_CMD TSV`：比对表头（C6）与列数（C7）；CMake 加 `results_header_matches`、`results_rows_have_all_columns`、`cli_run_row_complete`（C8）。
- 运行 `scripts/test.sh`，预期上述测试失败，其余通过。提交 `test(mkd-68): RED ...`。

### 任务 2：GREEN

- 实现 `format_result_row`、`result_header`、posix `memory_stats()`（`getrusage`），删除 `peak_rss_kib()`。
- `main.cpp` 增加 `header` 子命令；`run` 改为组装 map → 格式化 → 一次 `std::fputs` 写出；失败 exit 2。
- 运行 `scripts/test.sh`：除 C6、C7 外全部通过（表头尚未迁移）。提交 `feat(bench): ...`。

### 任务 3：迁移

- awk 在 `research/results.tsv` 每行 `peak_rss_kib` 列之后插入两列（表头为列名，数据行为 `na`）。
- 运行 `scripts/test.sh` 全部通过；`scripts/check-memory-gate.sh research/results.tsv` 行为不变（flat 豁免，无候选行仍判 FAIL: no candidate rows）。提交 `chore(research): ...`。

## 评审重点

1. `run` 在格式化失败时 stdout 为空（结构上只有一次写出）。
2. 尾部 `note` 为空的行列数仍正确。
3. 迁移只插列，不改原值（迁移前后去掉新两列后逐字节一致）。
