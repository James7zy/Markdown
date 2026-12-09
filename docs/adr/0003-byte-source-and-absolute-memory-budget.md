# ADR-0003：按需读取的字节源与绝对内存预算——让选型实验能检验“超过内存仍能打开”

- 状态：已接受（2026-12-09，用户与架构师在性能基线排期复盘中确认）
- 相关：[ADR-0002](0002-platform-arch-layering.md)、[S-001 规格](../specs/s001-buffer-harness.md)、[research/constraints.md](../../research/constraints.md)、[当前执行计划](../plans/execution-plan-windows-first.md)
- Jira：MKD-64（MD-001）收口；影响 MKD-58（MD-007）、MKD-59（MD-006）、MKD-60（MD-005）、MKD-55（MD-010）、MKD-44（MD-021）

## 背景

产品定义是“文件超过可用内存时仍能先打开、滚动、搜索和局部编辑”。S-001 的实验台存在两处问题，使 Experiment 001 无法检验这条底线：

1. `TextBuffer::load(std::string bytes)` 要求先把整个文件读入内存。任何候选只要遵守这个接口，就不可能打开超过内存的文件。
2. `constraints.md` 的内存预算是“候选峰值不超过参考实现的 1.5 倍”。参考实现 `FlatBuffer` 在 100 MiB 文档上的峰值约为文档大小的 2.2 倍，所以这条预算等于允许候选占用约 3.3 倍文档大小，并且随文件线性增长。

复盘的结论是：核心 Buffer 的无 GUI 基线本身并不过早，因为它是数据结构选型的依据；但这把尺子必须先能量到这条底线。目前还没有任何候选实现，正处在 constraints.md 允许修改评分口径的窗口。

## 决策

### 1. `ByteSource`：L2 定义，L1 实现

```mermaid
flowchart LR
    TB["L2 TextBuffer 候选<br/>FlatBuffer / PieceTree"] -->|"load(ByteSource&)"| BS["L2 ByteSource<br/>size() / read_at(offset, span)"]
    BS --> POSIX["platform/posix<br/>pread"]
    BS --> WIN["platform/win32<br/>ReadFile + OVERLAPPED 偏移（S-002）"]
    BS --> MEM["内存字节源<br/>单元测试与轨迹生成"]
```

- 在 L2 新增最小的抽象接口 `ByteSource`，只有两个操作：`size()` 和 `read_at(offset, span)`（按偏移读取）。它不包含任何 OS 头文件，符合 ADR-0002 的核心中立规则。
- `TextBuffer::load` 改为接收 `ByteSource`。`FlatBuffer` 作为正确性参考，内部仍然一次读完；候选可以只保存对原文件区间的引用，需要时再读取。
- L1 提供按路径打开的文件字节源：posix 用 `pread`，win32 用带偏移的 `ReadFile`（随 S-002 实现）。字节源在会话期间持有打开的句柄。
- 核心层自己维护一个小块缓存，缓存大小计入内存预算。
- **这一轮不用 mmap**。执行计划第 5 节要求不能把 POSIX mmap 语义直接套到 Windows 上；mmap 是否值得用，以后作为单独的性能假设实验。

### 2. 与文件大小无关的绝对内存预算

- 打开 `doc-1g` 并跑完 `typing` 和 `seek` 轨迹后，候选进程的峰值 RSS 不超过 **64 MiB**，行索引计入在内。这迫使候选只记录每个片段的换行数，不建全量行表。
- 打开时仍允许全量扫描一遍文件来统计换行；把扫描放到后台、做成可取消，属于 MD-008，不在本轮范围内。
- `FlatBuffer` 是参考实现，豁免这条上限。
- 64 MiB 是初始值，写入 constraints.md。调整它属于评分口径变更，只能在两轮实验之间进行，并由架构师记录理由。
- 门禁分两层：
  - **`test.sh`（日常门禁）**：加一个轻量单元测试，分别打开 64 KiB 和 4 MiB 的文档，断言内部元数据（片段数、缓存块数）不随文件大小增长。
  - **`benchmark.sh` 与 S-005 / MD-007 裁定**：检查 `doc-1g` 的 64 MiB 绝对上限。

### 3. 候选范围

- 只实现 Piece Tree（MD-006）。它的片段天然指向原文件的偏移，元数据随编辑次数增长，与文件大小无关。
- Rope（MD-005）改为条件任务：只有 Piece Tree 没过绝对内存门禁或延迟门禁时才启动。
- MD-007 的裁定改为“Piece Tree 对 FlatBuffer”，原有的停止条件与留出复核保留。

### 4. 选型平台

选型只在 Linux host 上测量相对差距；Windows 在选型阶段只做功能冒烟（S-002 / MD-018），实机性能复测放到 S-006 或 MD-016 之前。这与 research/program.md“不跨机器比较绝对耗时、不用 Wine 计时”的规定一致。

### 5. 明确的假设与转出的风险

- **假设：会话期间原文件不变。**Piece Tree 的片段直接引用原文件；原文件被外部改写，或被编辑器保存时覆盖，都会让片段读到错误的字节。本轮不实现变化检测。
- 这项风险转成验收条目：
  - **MD-010（MKD-55）**：保存时不能破坏被片段引用的原文件，必须先写临时文件再替换；替换后字节源要切换到新文件或继续持有旧句柄，并有测试覆盖。
  - **MD-021（MKD-44）**：在 Windows 上验证打开时带 `FILE_SHARE_DELETE`，以及 `ReplaceFileW` 或 `MoveFileExW` 在源文件被持有句柄时的替换语义；外部修改的检测策略也在这里定义。

## 切片顺序

1. **MD-001 收口**：本 ADR；新增 `ByteSource` 并修改 `TextBuffer::load`；`FlatBuffer` 改为从 `ByteSource` 读取；实现 posix 字节源；数据集加入 `doc-1g`；修改 constraints.md 的内存预算。
2. **S-002 Windows 工具链**：MinGW-w64 交叉构建、Wine 冒烟，同时实现 win32 字节源。
3. **S-003 Piece Tree（MD-006）**。

## 后果

- S-001 的轨迹、校验器与基准 runner 需要改用新的 `load`；轨迹格式与期望结果不变，黄金哈希应保持一致，以此验证改动没有引入语义变化。
- 平坦参考实现的峰值内存不再作为候选的预算基准，只作为对照数据保留。
- 选型实验的结论从此直接回答“超过内存能否打开”，不再只是比较延迟。
- 性能基础设施（MD-030、031、032、034、036、038）推迟到 MD-016 日用验收之后，不属于本 ADR 的接口变更，只在 Jira 上标注。
