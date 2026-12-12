# MKD-64 规格：MD-001 收口——按需读取的字节源与绝对内存门禁

- 里程碑：M1 · Jira：MKD-64（MD-001），含 MKD-65（F5）、MKD-66（F6）、MKD-67（F7）
- 关卡①：架构师批准（2026-12-12）
- 依据：[ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md)、[ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md)、[ADR-0002](../adr/0002-platform-arch-layering.md)、[S-001 规格](s001-buffer-harness.md)、[research/constraints.md](../../research/constraints.md)

## 目标

让 Experiment 001 的尺子能量到“超过内存仍能打开”：

1. 在 L2 定义 `ByteSource`，`TextBuffer::load` 改为从字节源加载。候选可以只引用原文件区间，按需读取。
2. L1 posix 提供文件字节源（`pread`），会话期间持有句柄。
3. 新增日常门禁：候选的内部内存不随文件大小增长（64 KiB 对 4 MiB）。
4. 新增基准门禁：`doc-1g` 上候选进程峰值 RSS ≤ 64 MiB。
5. 修复 S-001 推迟项 F5、F6、F7，让门禁自检不会被假阳性骗过。

## 非目标

Piece Tree（MKD-59）；win32 字节源与 Windows 内存采集（MKD-47、MD-057）；F8（MKD-68）；redo（MD-009）；BOM / 疑似二进制拒绝与只读视图合同（MD-001 剩余项，留在 MKD-64 内后续处理，本切片不关单）；mmap；后台可取消扫描（MD-008）。

## 接口

### `ByteSource`（`src/buffer/byte_source.hpp`，L2）

```cpp
class ByteSource {
 public:
  virtual ~ByteSource() = default;
  virtual uint64_t size() const = 0;
  // 读取 [offset, offset + out.size()) 到 out；越界或 I/O 失败返回 false，此时 out 内容未定义。
  virtual bool read_at(uint64_t offset, std::span<char> out) const = 0;
};
std::shared_ptr<const ByteSource> memory_source(std::string bytes);  // 内存字节源：单元测试与轨迹生成
```

- 不含任何 OS 头文件（ADR-0002）。
- 字节源在打开后**内容不变**（ADR-0003 §5 的假设）；本切片不做变化检测。
- 读取空区间（`out.size() == 0`）且 `offset <= size()` 时返回 true。

### `TextBuffer` 变化（`src/buffer/text_buffer.hpp`）

| 旧 | 新 | 语义 |
|---|---|---|
| `void load(std::string bytes)` | `bool load(std::shared_ptr<const ByteSource> src)` | 以字节源内容替换全部内容并清空撤销栈。缓冲区可以持有 `src` 直到下一次 `load` 或析构。读取失败返回 false，缓冲区变为空文档 |
| — | `uint64_t resident_bytes() const` | 缓冲区自身在内存中持有的字节数（内容副本、元数据、缓存、撤销记录），**不含**字节源里仍留在文件中的部分。用于“元数据不随文件增长”门禁 |

其余语义与 [S-001 规格](s001-buffer-harness.md#textbuffer-语义) 相同。

### posix 文件字节源（`src/platform/platform.hpp`，L1）

```cpp
// 打开文件并持有句柄直到对象销毁；失败返回 nullptr。
std::shared_ptr<const ByteSource> open_file_source(const std::string& path);
```

`read_at` 用 `pread` 循环读满，处理短读与 `EINTR`。`read_file` 不再被使用，删除。

## 门禁

### 元数据门禁（日常，`scripts/test.sh`）

对注册表中**除参考实现 `flat` 之外**的每个候选：分别加载 64 KiB 与 4 MiB 的生成文档，各调用一次 `line_count()` 与 `read(0, 4096)`，要求 `resident_bytes(4 MiB) <= resident_bytes(64 KiB) + 64 KiB`。

自检：同一测量用在 `flat` 上**必须**判为增长，证明门禁能失败。

### 绝对内存门禁（基准，`scripts/benchmark.sh`）

- 完整模式下，若 `IMPLS` 含 `flat` 以外的候选，生成 `doc-1g`（种子 1），对这些候选跑 `typing` 与 `seek`，再运行下面的检查脚本。
- `scripts/check-memory-gate.sh FILE [COMMIT]`：`results.tsv` 中 dataset 为 `doc-1g-*`、impl 不是 `flat`（给了 `COMMIT` 时还要求是该提交）的行，`peak_rss_kib` 不是正整数或超过 65536 即输出 `FAIL:` 并非零退出；一行都没有也判 `FAIL:`；否则输出 `PASS`。

### F5：故障自检断言退出码（MKD-65）

`tests/scripts/expect_exit.sh CODE REGEX CMD...`：运行命令，要求退出码等于 `CODE` **且**输出首行（标准输出与标准错误合并后）匹配 `REGEX`，满足时输出 `PASS`，否则输出 `FAIL: ...`。两条故障自检（`drop-edit`、`line-off`）改用它，要求退出码 1 且首行匹配 `^FAIL flat `。

### F6：`--fault` 未生效时报错（MKD-66）

- 未知故障名：用法错误，退出码 2（已有行为，补 ctest）。
- 故障在整条轨迹中从未触发：`check` 输出 `markdow-bench: --fault ... never fired` 到 stderr，退出码 2，不打印 PASS。
- `FaultyBuffer` 新增 `bool fired() const`。

### F7：轨迹语义校验（MKD-67）

`validate_trace(const Trace&, uint64_t doc_size)` 在不读文档内容的前提下，模拟文档大小与撤销栈深度，逐操作检查：

1. 期望为 `Ok` 的 `Replace` 满足 `a <= b <= 当前大小`；期望为 `OutOfRange` 的满足 `a > b || b > 当前大小`。
2. 期望状态值在 `EditStatus` 范围内。
3. 期望为 `Ok` 的 `Undo` 发生时撤销栈非空；期望为 `NothingToUndo` 时撤销栈为空。
4. 每个 `Checkpoint` 的期望大小等于模拟大小。
5. 轨迹以 `Checkpoint` 后接 `UndoAll` 结尾。

`check` 与 `run` 在回放前调用它，失败时以退出码 2 报告第一个违规操作。字符边界无法在不读内容时检查，由参考实现回放（`check --impl flat`）覆盖。

## 验收行为

| # | 观察 | 证据 |
|---|---|---|
| B1 | `ByteSource` 与内存字节源：`size()`、跨任意偏移读取、越界读返回 false、空读 | 单元测试 |
| B2 | posix 文件字节源：读取结果与文件字节一致；不存在的路径返回 nullptr；越界返回 false | 单元测试（临时文件） |
| B3 | `FlatBuffer::load(source)` 与原行为一致；读取失败的字节源使 `load` 返回 false 且缓冲区为空 | 单元测试 |
| B4 | **生成器指纹不变**：`markdow-bench fingerprint` 输出 `e6420e8688052183`；已有数据集不被重新生成 | 命令输出 |
| B5 | 元数据门禁存在且能失败：对 `flat` 判为增长 | 单元测试 |
| B6 | 内存门禁脚本：超限行 → `FAIL:`，未超限 → `PASS`，`flat` 行豁免 | ctest（夹具 tsv） |
| B7 | F5：`expect_exit.sh` 对“输出匹配但退出码 0”的命令输出 `FAIL:`；两条故障自检改用它并通过 | ctest |
| B8 | F6：未知故障名退出码 2；`drop-edit:1000000` 在 64 KiB 轨迹上报 `never fired`、退出码 2 | ctest |
| B9 | F7：每类违规各有一条手工坏轨迹被拒绝；四类生成轨迹全部通过校验 | 单元测试 |
| B10 | `benchmark.sh` 完整模式在 `IMPLS` 含非参考候选时生成 `doc-1g` 并执行内存门禁；只有 `flat` 时跳过；`--quick` 不受影响 | 脚本审读 + `--quick` 运行 |
| B12 | `doc-1g` 可生成，`check --impl flat` 在其 `seek` 轨迹上通过（证明数据集与文件字节源可用于 1 GiB） | 命令输出 |
| B11 | `scripts/test.sh` 全绿，核心中立检查覆盖新文件 | ctest 输出 |

## 可能的假阳性

- **候选少报 `resident_bytes()`**：元数据门禁靠自报。`doc-1g` 的进程峰值 RSS 门禁是独立的兜底。
- **没有候选时门禁空转**：元数据门禁对 `flat` 的反向自检、内存门禁脚本的夹具测试保证门禁本身可失败。
- **指纹不变但轨迹语义变了**：指纹覆盖 64 KiB 文档与四类轨迹的完整字节，加上各尺寸的轨迹计划。
- **校验器误放行坏轨迹**：B9 每类违规一条反例。
- **故障从未触发却显示 FAIL**：F6 让“未触发”走退出码 2，而 F5 要求故障自检必须是退出码 1。
