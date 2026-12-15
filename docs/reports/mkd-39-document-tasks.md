# MKD-39 · 单文档后台调度验收

[需求](https://hackers7corsair.atlassian.net/browse/MKD-39) · [验收条件](../specs/mkd-39-document-tasks.md) · [计划](../plans/2026-12-15-mkd-39-document-tasks.md) · [ADR-0010](../adr/0010-document-tasks.md) · [调用示例](../devlog/mkd-39-document-tasks.md)

2026-12-15，在 495371a 上按 adb92cb 设计、58c33e7 失败用例和 26eff45 实现评审。架构师批准无窗口模型合入。保留 Jira 进行中，待真实消费方接入和原生 Windows 复测后决定预算与关闭。

## 复跑

Ubuntu 24.04.3 x86-64，i5-13400，GCC 13.3，CMake 3.28.3，Ninja 1.11，MinGW-w64 GCC 13-posix，Wine 9.0。自测与独立验收在不同工作树运行，均通过。

```bash
scripts/test.sh
build/markdow-unit document_tasks
scripts/test-windows.sh
source scripts/windows-env.sh
"$WINE" build-win/markdow-unit.exe document_tasks
for i in {1..12}; do build/markdow-unit document_tasks || exit 1; done
```

```text
7 tests, 7 failed
7 tests, 0 failed
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 194 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

前两行分别为专项 RED 和 GREEN。独立验收在宿主核对 180 项单测，两端专项各 7 项。另跑 ASan + UBSan 专项通过。GCC TSan 首次及随后三次启动遇到内存映射冲突，第四次重试完成 7 项，无竞态报告。消毒器只覆盖本次宿主专项。

## 逐项证据

- T1 至 T2 观测排队、输入延后、三种优先级、实际字节与线程身份。快照占用、预算不足和后端不支持均返回对应原因。独立探针读取超过 1 MiB 的真实文件，编辑、撤销、覆盖并重开后逐字节核对旧快照，含 UTF-8、CRLF 与 EOF。
- T3 至 T5 两端自测各 20,000 次交接，3,980 次提交、15,920 次拒收、100 次活动期间关闭。外部截短原件后旧快照仍满足 2,097,166 字节比对，历史可用，旧读者释放。独立测试在空桩上失败，正式实现每端另做 5,000 次交接，各发布 1,000 次。宿主 5,000 次、Wine 500 次析构竞争通过。宿主还验证运行中仅换查询时只发布新查询，活动任务曾在空闲检查时无法确认磁盘版本，随后恢复相同版本也拒收。
- T6 见下表。临时压力探针与独立脚本在本机 ~/.cache/mkd39-1797328064 和其 independent 目录，持续回归依赖仓库内 tests/unit/test_document_tasks.cpp。

## 取消与编辑线程开销

[288 行原始记录](mkd-39-document-tasks.tsv) 来自宿主 Release，12 轮，每轮交替发出 24 个请求。对 1 MiB 内存 PieceTree 的只读快照循环读 64 KiB，主线程见首块完成即取消。每种 144 行，排队均为 1，实际完成均为 2 块。单位 ns，各列为升序最近秩 p50 / p95 / 最大值。确认时间从编辑线程开始调用取消到工作者观察到停止。

| 任务 | 提交 | 发出含捕获 | 取消调用 | 取消确认 | 取回 |
|---|---|---|---|---|---|
| Index | 231 / 586 / 2851 | 1518 / 4355 / 5107 | 183 / 246 / 327 | 5080 / 13398 / 25331 | 865 / 1263 / 1530 |
| Search | 213 / 300 / 336 | 1622 / 4080 / 10688 | 181 / 202 / 218 | 5057 / 5685 / 12023 | 851 / 1047 / 1381 |

独立重放各端 24 行，取消确认 p95 和最大值分别为宿主 5120 / 14195 ns，Wine 1300 / 1800 ns。按 [MKD-13](../specs/mkd-13-product-acceptance.md) 候选值，任一次超过 100 ms 报警。本场景未触发。相同环境下发出或取回 p95 超过对应基线先复测噪声，排队超过三条或同时持有多份活动快照直接判错。上述分块读没有执行真实搜索或建索引，不能外推到大文件或界面延迟。

## 关卡②结论与交接

工作者通过原子状态交还结果，关闭与就绪竞争时不会覆盖关闭状态。取回时先释放快照，再按当前文档和磁盘核对结果决定是否调用短发布命令。未发现阻塞。保持文件元数据相同的外部改写和最终检查之后的变化仍有检测盲区。连续输入可能推迟工作，阻塞 I/O 会延长退出。

MKD-55 接 Search，MKD-57 接 Index，首次打开的候选文档另行管理。MKD-53 用 Parse，MKD-51 仅绘制已接收的结果。未验证真实 Win32 输入、窗口唤醒、实机内存及延迟，本片没有改 GUI 或打包。
