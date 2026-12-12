# devlog：结果行校验与 Windows 内存预留列（MKD-68）

报告：[docs/reports/mkd-68-results-row.md](../reports/mkd-68-results-row.md)

## 用法

```sh
build/markdow-bench header                      # 打印 research/results.tsv 的表头
scripts/check-results-header.sh build/markdow-bench research/results.tsv   # 追加前的表头守卫
tests/scripts/check_results_tsv.sh columns build/markdow-bench research/results.tsv
```

## 工作原理

`cmd_run` 把 27 列组装成 `std::map<std::string, std::string>`，交给 `format_result_row`（`benchmarks/buffer/result_row.cpp`）。函数按 `kResultColumns` 顺序逐列校验并拼接；任何一列不合格就返回 `"<列名>: <原因>"`，`run` 打印到 stderr 并退出 2。只有校验通过后才一次性写 stdout 并 `fflush`，所以 `>> results.tsv` 不会得到半行。

内存列：`platform::memory_stats()` 返回三个 `optional`。posix 只填 `peak_rss_kib`（`getrusage` 的 `ru_maxrss`，KiB）；win32 后端将填 `PeakWorkingSetSize`、`PrivateUsage`（MKD-69）。空值写 `na`，三列全是 `na` 视为没有量到内存，拒绝。

## 验证证据

- 单测 `test_result_row.cpp`：10 个用例覆盖规格 C1–C5。
- ctest：`results_header_matches`、`results_rows_have_all_columns`、`cli_run_row_complete`、`cli_run_row_rejects_unreadable_header`、`results_guard_rejects_old_header`、`results_guard_creates_missing`、`cli_run_write_failure`。
