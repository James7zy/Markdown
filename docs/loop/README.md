# Loop Engineering 设计（markdow）

项目治理见 [CLAUDE.md](../../CLAUDE.md)。里程碑、切片顺序与进度以 Linear 为准（团队与项目见 [CONTEXT.md](../../CONTEXT.md)）。本协议由 Hypervisor 项目的三环协议迁移而来，按 [Markdown 工程闭环案例](../../research/program.md) 强化了性能实验。

## 目标与结束条件

以 Delivery、Quality、Evolution 三个不同频率的工程闭环分别优化功能交付、产品质量（含性能）和研发系统本身。复用三专家与三类反馈机制，不增加常驻 agent。切片满足合入条件后同步对应 Linear issue；里程碑收尾时复核能力缺口。

## 宪法（优先级高于 loop 一切偏好）

1. 遵守 CLAUDE.md：ponytail 最小完整改动、Benchmark First、中文文档与 Mermaid 架构图、`.claude/` 不入库。
2. 已接受 ADR 与架构边界优先，不能以精简为由削弱；尤其是 [ADR-0002](../adr/0002-platform-arch-layering.md) 的核心中立规则。
3. 架构师按授权裁定 issue 关闭、范围与优先级，并负责**新增需求**：新需求先写入 Linear（附动机、验收行为、所属里程碑），再进入切片。范围变更须在执行前写入 ADR、spec 或报告。
4. 正确性门禁不可为性能让步；候选目标不是实测结果。

## 协议入口

| 协议 | 何时读取 |
|---|---|
| [Delivery Loop](delivery.md) | 功能切片、分级 TDD、独立验收与交付 |
| [Quality Loop](quality.md) | 跨切片缺陷、性能实验验收（AutoResearch）、验证盲区与里程碑复核 |
| [Evolution Loop](evolution.md) | 重复失败、Agent Eval 与 Harness 改进 |

## 三个工程闭环

| 闭环 | 优化对象 | 触发 | 结束 |
|---|---|---|---|
| Delivery | 编辑器功能交付 | Linear 中下一个已批准切片 | 必需门禁与 review 通过、合入并交接，或触发护栏停止 |
| Quality | 正确性、性能与验证可信度 | 回归、缺陷、验证盲区、性能实验、里程碑复核 | 反例消失且回归保护建立；性能候选保留或回退有证据 |
| Evolution | Agent、Skills、规则与 Harness | 同类失败重复两次，或每 5 个切片复盘 | 对照评估有证据且用户批准采用或拒绝 |

```mermaid
flowchart TD
    U["用户与 Linear：目标、授权、优先级"] --> DL["Delivery：功能交付"]
    DL -->|"缺陷、验证盲区、性能假设"| QL["Quality：正确性与性能"]
    DL -->|"重复失败与成本"| EV["Evolution：研发系统"]
    QL -->|"流程缺陷与证据"| EV
    QL -->|"回归测试、性能门禁"| DL
    EV -->|"经用户批准的改进"| DL
    EV -->|"经用户批准的改进"| QL
    DL --> X["共享执行层：三专家"]
    QL --> X
    EV --> X
    X --> F["共享反馈：编码、独立验证、开发者决策"]
```

### 三类反馈（保留）

- **Agentic coding loop**：高级研发工程师在切片内按 RED → GREEN → 门禁迭代。
- **Developer feedback loop**：主会话通过切片报告与 devlog 向用户交接原理、取舍与证据，架构师依据证据裁定下一步。
- **External feedback loop**：测试专家用 host 测试、Windows 门禁、差分正确性门禁与基准独立验证。真实 Windows 机器上的性能验收按里程碑执行。

## 三专家

| 角色 | 职责 | 强制关卡 |
|---|---|---|
| 架构师 | ponytail 执法；spec/plan 评审；code review；ADR 把关；核心中立执法；**新增需求并同步 Linear**；项目有利型技术决策径行裁定并记录 | ① 切片开工前 spec 批准 ② 合入前 review 阻塞 |
| 高级研发工程师 | 按批准的 plan 实现切片，提交可复验的改动与自测证据 | 关卡①通过后开工 |
| 测试专家 | 独立验收：边界、UTF-8 / CRLF / EOF、撤销、并发、性能噪声 | 必需门禁失败或缺本片证据时阻塞合入 |

**执行方式**：架构师与高级研发工程师由主会话担任；测试专家在关卡②由**一个全新 subagent** 担任，只拿 spec、待验 commit 与复跑命令，不继承实现过程的对话。

### 架构师参照系

| 参照 | 用在哪 |
|---|---|
| VS Code Piece Tree / Zed Rope（SumTree）/ xi-editor | 文本缓冲区、增量计算、行索引 |
| Klogg | 大文件访问、稀疏索引、后台扫描 |
| Alacritty | 事件驱动、可见区优先、脏区更新、字形缓存（不照搬固定网格） |
| MD4C / Tachyon | Markdown 块解析与增量重算 |

借鉴前过 ponytail“这值得吗”检验。方向守护：每一步都应缩短“Windows 首发、多平台多架构可融合的超大文档 Markdown 编辑器”的距离。

### 高级研发工程师

1. 从 spec 承诺的行为追到入口与调用方，按 plan 完成最小改动，同步测试与接口。架构边界或范围变更交架构师裁定。
2. 按 [分级 TDD](delivery.md#分级-tdd) 验证：纯逻辑先让 host 测试暴露错误，再提交实现。
3. 交给测试专家：待验 commit、复跑命令、预期观察、已知缺口。收到反例后定位根因修复，连同原反例交回复验。

### 测试专家

1. 从 spec 的验收条件独立选择观察方法，并检查可能被误判为成功的情形（例如候选悄悄丢弃一次编辑却返回成功）。
2. 在待验 commit 上独立运行 `scripts/test.sh`、`scripts/test-windows.sh` 及本片专用场景；性能切片加跑约定的基准与噪声检查。
3. 逐项报告观察、命令、环境与日志位置；失败给出可复跑反例；缺证据时标出阻塞项。
4. 将验收条件与缺陷落成可复跑用例并接入 `ctest`，写测试同样先 RED 后 GREEN。

### 护栏

- 单切片 subagent 派发上限约 5 次。
- 连续 2 次修复仍未通过门禁，停止该切片，记录失败证据，交用户裁决。
- 切片完成并交接后，按 Linear 路线图继续开发。
- 协议修改由用户决定。

## 分支与产物

- 分支规则见 CLAUDE.md（`develop` 集成、`feature/<名称>` 线性合回、loop 不碰 `master`）。
- 切片报告（中文）写入 `docs/reports/`：commit、门禁结果原文摘录、架构师评审结论、已知缺口、下一步。
- 已实现特性的用法、原理与验证证据写入 `docs/devlog/`，与报告互链。
- 切片、合并或报告完成后，同步 Linear issue 状态，评论 commit、门禁结果与报告链接。同步失败时在报告中说明。

## Linear 约定

- 标签：`Feature`（功能）、`Quality`（质量任务）、`Verification Gap`（能力已实现但缺关闭证据）、`Experiment`（AutoResearch 性能实验）。不混用；质量任务与验证缺口不当作功能任务排期。
- 每个 issue 写明：动机、验收行为、可能的假阳性、必需门禁、所属里程碑。
- 架构师新增需求时直接在 Linear 创建 issue，并在相关 spec 或报告中链接。

## 调度与度量（试行）

| 闭环 | 节奏 | 资源占比 | 主要度量 |
|---|---|---:|---|
| Delivery | 每个批准切片 | 70% | 已验收能力、交付周期、首次门禁通过率 |
| Quality | 缺陷事件、性能实验、里程碑 | 25% | 缺陷逃逸、反例复现、性能回归、噪声 |
| Evolution | 低频复盘或重复失败 | 5% | 人工干预、重复失败、成本 |

比例是初始参考，不是配额；正确性阻塞优先。不为验证协议虚构缺陷。每片只记有证据支撑的度量，缺失记“未采集”。
