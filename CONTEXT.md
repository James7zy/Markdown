# CONTEXT — 当前状态

更新：2026-12-09

## 定位

自研面向超大文档的高性能原生 Markdown 编辑器（项目代号 `markdow`，仓库 `James7zy/Markdown`）。**产品首发 Windows 11 x86-64**，用于本人日常编辑和预览 Markdown；随后交付 Linux x86-64；Linux ARM64、macOS 后续以“加后端”方式融合（[ADR-0002](docs/adr/0002-platform-arch-layering.md)）。首版不做完整 WYSIWYG、知识库、同步、AI、插件生态。

## Jira

- 站点 `hackers7corsair.atlassian.net`，项目 **`MKD`（Markdown）**。Jira 是 backlog 与进度的唯一来源；2026-12-09 起不再使用 Linear。
- 里程碑 M0–M7 对应 Epic MKD-1 至 MKD-8；需求 MD-001 至 MD-053 对应 Task MKD-12 至 MKD-64，标题以 `MD-xxx` 开头，标签 `Linear-H-xxx` 保留迁移前的编号。
- 当前执行计划（平台顺序、首版范围、53 项需求映射）：仓库快照 [docs/plans/execution-plan-windows-first.md](docs/plans/execution-plan-windows-first.md)，Jira 中为 MKD-10。

## 北极星

**离“能在 Windows 上编辑自己的 Markdown”还有多远。**性能工作只保留两类：一是数据结构选型必需的，二是守住“打开超过内存的文件”这条底线的。其余性能基础设施（MD-030、031、032、034、036、038）推迟到 MD-016 日用验收之后；在此之前用 `scripts/benchmark.sh` 与 `research/results.tsv` 的人工流程。

## 切片与需求对应

| 切片 | 需求 | 状态 |
|---|---|---|
| S-001 实验台：TextBuffer 接口、平坦参考实现、确定性数据集与轨迹、差分正确性门禁与故障注入、基准 runner、host 噪声基线 | MD-001（接口部分）、MD-002、MD-003、MD-004（Linux host 部分） | 已合入 `develop`，报告 [docs/reports/s001-buffer-harness.md](docs/reports/s001-buffer-harness.md) |
| **MD-001 收口**：`ByteSource` 接口、按需读取、posix 字节源、`doc-1g`、绝对内存预算 | MD-001 | **下一切片**，依据 [ADR-0003](docs/adr/0003-byte-source-and-absolute-memory-budget.md) |
| S-002 Windows 工具链：MinGW-w64 交叉构建、Wine 冒烟、win32 后端（含字节源、PeakWorkingSetSize / PrivateUsage 采集） | MD-018、MD-035（最小部分） | 待开始；需用户安装 MinGW-w64 与 Wine |
| S-003 Piece Tree 候选 | MD-006 | 待开始 |
| S-005 Experiment 001 裁定：Piece Tree 对 FlatBuffer、留出复核、`doc-1g` 内存门禁 | MD-007 | 待开始 |
| S-006 真实 Windows 机器复测 | MD-004（Windows 部分） | MD-016 之前 |
| Rope 候选 | MD-005 | 条件任务：仅当 Piece Tree 未过门禁时启动 |

S-001 关卡② 推迟的 F5–F8（故障自检断言退出码、`--fault` 未生效时报错、轨迹语义校验、results 行字段补全）尚未在 Jira 建单。

## 当前切片

MD-001 收口（见 [ADR-0003](docs/adr/0003-byte-source-and-absolute-memory-budget.md) 的“切片顺序”）。顺序：MD-001 收口 → S-002 → S-003。环境：开发机 Linux x86-64，GCC 13.3、CMake 3.28、Ninja 1.11；MinGW-w64 与 Wine 未安装。

## 关键决策

- [ADR-0001](docs/adr/0001-core-cpp23-zero-deps.md)：C++23、CMake + Ninja、MinGW-w64 交叉编译 Windows、零第三方依赖。
- [ADR-0002](docs/adr/0002-platform-arch-layering.md)：L2/L3 OS 与 ISA 中立；平台与架构差异只进后端目录。
- [ADR-0003](docs/adr/0003-byte-source-and-absolute-memory-budget.md)：`ByteSource` 按需读取；与文件大小无关的 64 MiB 内存上限；只做 Piece Tree，Rope 作为备选；选型只在 Linux host 上测。
