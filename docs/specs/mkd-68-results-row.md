# MKD-68 规格：F8 结果行字段补全

- 里程碑：M1 · Jira：MKD-68（F8，S-001 关卡② 推迟项 Q-004）
- 关卡①：架构师批准（2026-12-12）
- 依据：[ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md) §1、[执行计划](../plans/execution-plan-windows-first.md) §6“Windows 内存”、[S-001 规格](s001-buffer-harness.md)

## 目标

跨平台复测之前，让 `research/results.tsv` 的每一行都能单独追溯：

1. 结果行由一个格式化函数统一产出。必填字段为空、含制表符或换行时，`markdow-bench run` 报错退出（退出码 2），**标准输出不写任何内容**，不追加半行。
2. 内存字段按平台区分：Linux 填 `peak_rss_kib`；Windows 的 `peak_working_set_kib` 与 `private_usage_kib` 两列现在预留，posix 填 `na`，由 MD-057 在 win32 后端填值。
3. 代码中的表头与仓库里 `research/results.tsv` 的首行一致；文件中每一行的列数与表头一致。

## 非目标

win32 后端与 Windows 内存采集（MKD-47、MD-057）；更换编译器字段的取值方式；结果分析工具。

## 接口

### 列（`benchmarks/buffer/result_row.hpp`，L2 中立）

在原 25 列的 `peak_rss_kib` 之后插入两列，共 27 列：

```
date experiment commit impl dataset dataset_hash trace trace_hash seed rep os isa cpu compiler flags cache
open_ms ops p50_ns p95_ns p99_ns max_ns peak_rss_kib peak_working_set_kib private_usage_kib correct note
```

```cpp
inline constexpr std::array<std::string_view, 27> kResultColumns = {...};
std::string result_header();  // 列名以 '\t' 连接，无换行
// values 必须恰好包含 kResultColumns 的每一列。成功返回以 '\t' 连接、无换行的行；失败返回出错的列名与原因。
std::expected<std::string, std::string> format_result_row(const std::map<std::string, std::string>& values);
```

规则：

- 除 `note` 外每列非空；任何值不含 `\t`、`\n`、`\r`。
- 缺列或多出未知列都是错误。
- 三个内存列的取值为正整数或 `na`，且至少一列是正整数（本平台确实量到了内存）。

### 平台（`src/platform/platform.hpp`，L1）

```cpp
struct MemoryStats {
  std::optional<uint64_t> peak_rss_kib;          // Linux
  std::optional<uint64_t> peak_working_set_kib;  // Windows，MD-057
  std::optional<uint64_t> private_usage_kib;     // Windows，MD-057
};
MemoryStats memory_stats();
```

取代 `peak_rss_kib()`。`nullopt` 写成 `na`；量到 0 时写成 `0`，由格式化函数拒绝。

### CLI

- `markdow-bench header`：打印表头一行。
- `markdow-bench run`：组装 map 后调用 `format_result_row`。失败时 stderr 输出 `markdow-bench: result row incomplete: <原因>`，退出码 2。

### 迁移

已有 35 行在 `peak_rss_kib` 之后补两列 `na`，表头同步。`scripts/check-memory-gate.sh` 按列名读取，不受影响。

## 验收

| # | 条件 | 证据 |
|---|---|---|
| C1 | 某一必填列为空时，格式化失败并指出列名 | 单测 `result_row_rejects_empty_required` |
| C2 | `note` 为空时可以格式化 | 单测 `result_row_allows_empty_note` |
| C3 | 缺列、未知列、值含制表符或换行都失败 | 单测 `result_row_rejects_missing_column`、`result_row_rejects_unknown_column`、`result_row_rejects_tab_or_newline` |
| C4 | 内存列只接受正整数或 `na`，全部为 `na` 时失败 | 单测 `result_row_memory_number_or_na`、`result_row_needs_one_memory_measurement` |
| C5 | posix 上 `memory_stats()` 给出正的 `peak_rss_kib`，两个 Windows 字段为空 | 单测 `memory_stats_posix` |
| C6 | `markdow-bench header` 与 `research/results.tsv` 首行一致 | ctest `results_header_matches` |
| C7 | `research/results.tsv` 每行列数等于表头列数 | ctest `results_rows_have_all_columns` |
| C8 | 一次真实 `run` 产出的行有 27 列、Windows 两列为 `na`，并能被 `check-memory-gate.sh` 读取 | ctest `cli_run_row_complete`（64 KiB 夹具） |
| C9 | 已有门禁不退化 | `scripts/test.sh` 全部通过；中立检查通过 |

## 可能的假阳性

- **表头比对只比自身**：`results_header_matches` 必须读取仓库中的 `research/results.tsv`，不能与另一份代码生成的表头比较。
- **列数比对跳过空 note**：行尾 `note` 为空时，按 `\t` 切分要保留空字段（awk `-F'\t'` 的 `NF` 会计入尾部空字段，前提是行尾有制表符）。
- **`run` 失败仍写出半行**：C1 在单测层验证；CLI 层通过“先格式化、后一次写出”的结构保证，评审时确认 stdout 只有一次写入。
