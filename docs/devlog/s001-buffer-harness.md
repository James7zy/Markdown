# Devlog · S-001 Experiment 001 实验台

切片报告：[docs/reports/s001-buffer-harness.md](../reports/s001-buffer-harness.md) · 规格：[docs/specs/s001-buffer-harness.md](../specs/s001-buffer-harness.md)

## 它解决什么问题

Experiment 001 要比较 Piece Tree 与 Rope。比较之前必须先回答两个问题：**候选算错了能不能被发现？**同一测量重复几次，数字会抖多少？S-001 只交付回答这两个问题的工具，以及平坦数组参考实现的基线；还没有候选数据结构。

## 用法

```bash
scripts/test.sh                 # 构建 + ctest（单元测试 + CLI 门禁自检）+ 核心中立检查
scripts/benchmark.sh --quick    # 1 MiB，typing/random/seek，各 5 个独立进程
scripts/benchmark.sh            # 另加 1 MiB 冷缓存、100 MiB typing/seek 热缓存、100 MiB seek 冷缓存
IMPLS="flat piece-tree" scripts/benchmark.sh   # S-003 起比较多个候选

build/markdow-bench gen   --out DIR --size 64k|1m|100m|1g --seed N
build/markdow-bench check --impl flat --doc F --trace T [--fault drop-edit:N|line-off:N]
build/markdow-bench run   --impl flat --doc F --trace T --rep N --experiment ID --commit SHA [--cold]
```

退出码：0 通过，1 校验失败，2 用法错误或输入不可读。

## 工作原理

```mermaid
flowchart LR
    G["docgen<br/>种子 → 文档"] --> R["FlatBuffer 参考实现<br/>逐操作执行"]
    R --> T["轨迹文件 MDTR v1<br/>操作 + 期望结果"]
    T --> V["replay()<br/>逐操作比对"]
    C["候选实现<br/>flat / piece-tree / rope"] --> V
    F["FaultyBuffer<br/>故障注入"] -.包装.-> C
    V --> O["PASS / FAIL op N<br/>期望值 vs 实际值"]
    V --> B["run：计时 + results.tsv"]
```

1. **期望结果在生成时就写进轨迹。**生成器驱动 `FlatBuffer` 执行每个操作，把返回的状态码、行号、偏移、读取内容的哈希记在操作里。回放时不再需要参考实现在旁边陪跑，100 MiB 轨迹回放就只花候选自己的时间。
2. **三层比对。**每个操作比对返回值；检查点比对大小、行数、全文哈希（≤1 MiB 的轨迹每 64 个操作一次，64 KiB 的每 16 个操作一次，更大的只在结尾）；最后 `UndoAll` 撤销全部编辑，必须逐字节回到原文档。
3. **故障注入证明门禁能失败。**`FaultyBuffer` 会悄悄吞掉第 N 次编辑（先应用、再撤销，仍返回 `Ok`），或让第 N 次 `line_start` 多 1。ctest 要求这两种情况输出 `FAIL flat ...`。只要求“退出码非零”不够：用法错误同样非零，会让坏掉的门禁看起来仍在工作。
4. **边界探测。**random 与 seek 轨迹拿出 2% 的步数，专门查询规格的边界语义：`line_of(size)`、越界行号与偏移、越界或反向 `read`、非法 UTF-8 插入、校验顺序（越界与非字符边界优先于 UTF-8 错误）、文末换行后的空行归属。编辑类轨迹以“空栈撤销”开头。9 个违反语义的变异体缓冲区（见 `tests/unit/test_verify.cpp`）必须全部被抓住，这一条由关卡②测试专家的反例推动加入。
5. **数据集不会过期。**`markdow-bench fingerprint` 对当前构建生成的 64 KiB 夹具与轨迹计划取哈希；`scripts/ensure-dataset.sh` 发现指纹变化就重新生成。结果行记录 `trace_hash`，同一 `dataset_hash` 下也能区分轨迹版本。
6. **轨迹逐字节可复现。**同一个调用的多个实参不能都消耗随机数：C++ 不规定实参的求值顺序，GCC 与 Clang 会生成不同轨迹。黄金哈希测试锁定 64 KiB 种子 1 的夹具。
7. **计时只包住缓冲区调用。**结果比对、检查点哈希和 `UndoAll` 都不计入延迟样本。打开耗时从读文件开始，到读出前 64 行字节为止。这是无 GUI 的源码窗口耗时，不是首屏渲染。

## 关键语义（候选必须遵守）

字节偏移；只有 `\n` 是行终止符（CRLF 的 `\r` 属于前一行）；`line_count = '\n' 数 + 1`；编辑偏移必须在 UTF-8 字符边界，插入内容必须是合法 UTF-8；被拒绝的编辑和 no-op 都不进撤销栈。完整定义见规格。

## 验证证据

见切片报告中的门禁输出、关卡②发现与修复、噪声基线表（最终版本 `5074ea8`）。
