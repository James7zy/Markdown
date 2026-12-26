# Quality Loop：正确性与性能协议

> 共同治理、专家职责、双关卡、必需门禁、护栏与分支规则见 [README.md](README.md)；项目治理与决策授权见 [CLAUDE.md](../../CLAUDE.md)。本协议不替代共同规则。

Delivery 验证本次功能能不能交付；Quality 研究整个系统还有哪些正确性、性能与验证可信度问题。

## 产品质量

**触发**：回归、独立验收发现的跨切片缺陷、测试误判、里程碑能力复核、Windows 实机反馈。非阻塞发现进入 Jira（`Quality` 或 `Verification Gap`），不自动扩大当前切片范围。

| 类型 | 例子 | 处理 |
|---|---|---|
| 当前切片失败 | 新增替换命令撤销后字节不一致 | Delivery 内修复，不另起任务 |
| 历史回归 | 新的后台读取破坏草稿恢复 | Quality，或阻塞当前切片 |
| 并发缺陷 | 取消后旧结果晚到被接管 | 建立可重复的交错场景 |
| 架构违规 | `src/editor/` 包含 Windows 头文件 | 修复并强化 `check-neutrality.sh` |
| 测试假阳性 | 并行单测共用临时目录而偶然通过 | 强化验证方法（见 MKD-81） |
| 实机缺口 | 多显示器、物理机性能，或虚拟机中也未操作过的行为 | `Verification Gap`，按实机验收矩阵跟踪 |

**执行**：

1. 测试专家记录可复现反例：受影响 commit、数据集与种子、环境、预期与实际行为，先区分真实缺陷与环境失败（例如 Wine 行为差异、Xvfb 显示号被占用）。
2. 架构师按正确性、数据完整性、回归影响与路线图裁定是否阻塞当前工作；影响必需门禁或用户文档字节的缺陷不得延期。
3. 研发工程师按批准范围修复，先补能捕获原反例的回归测试；产品代码改动沿用 [Delivery](delivery.md) 的双关卡与分支规程。
4. 测试专家独立复验原反例与必需门禁，架构师依据证据关闭或保留 issue。两次修复仍未通过则停止并交用户裁决。

主动测试聚焦当前能力边界：跨分块 UTF-8、BOM、CRLF 被编辑拆开、EOF 附近编辑、超长单行、空文档、撤销恢复字节一致、外部改写与保存冲突、草稿恢复、取消与过期结果、Windows 路径与中文 TEMP、安装升级回退。避免无范围的 gap sweep。Wine 不能证明的行为明确标为实机待验，不把 Wine 下耗时当作性能证据。

**产物**：复用 Jira issue、回归用例、切片报告及必要 ADR；不建第二套 backlog。验收记录说明原反例是否消失、保护是否可复跑、仍缺什么证据。

## 性能实验（AutoResearch）

性能实验的主要验收归本闭环。规则细节见 [research/program.md](../../research/program.md) 与 [research/constraints.md](../../research/constraints.md)；结果追加到 `research/results.tsv`，说明放在 `research/experiments/<编号>/`。

```mermaid
flowchart TD
    A[读取基线与噪声] --> B[提出一个假设]
    B --> C[修改候选]
    C --> D{正确性门禁}
    D -->|失败| H[回退]
    D -->|通过| E[重复测量]
    E --> F{收益 > 噪声 且 未超内存预算}
    F -->|否| H
    F -->|是| G{留出轨迹复现?}
    G -->|否| H
    G -->|是| I[保留候选 commit]
    H --> J[记录 results.tsv 与原因]
    I --> J
```

- 每轮只改一个变量；同一轮不同时改候选与评分口径（修改 constraints.md 属于评分口径变更）。
- 正确性全过、收益超过多轮基线噪声、未超 64 MiB 内存预算、留出种子 `9001` 也能复现，才保留候选；否则记录原因并回退。
- 保存候选 commit、基准程序版本、种子、文件哈希、CPU、OS、编译器与参数，以及每次重复的原始值。
- Linux host 数字只用于开发期比较；Windows 首发的性能结论须来自 Windows x86-64 物理机，虚拟机数字只作参考，缺失时记 `Verification Gap`。

## 与其他闭环的交接

本片失败仍按 [Delivery](delivery.md) 护栏处理；研发系统缺陷或重复流程失败交 [Evolution](evolution.md)。

## 审查漏检反馈

真实缺陷逃逸关卡②时，记录原审查版本、漏检原因与反例，优先补确定性回归测试；可作为 Reviewer Eval 样本的，按 `tests/agent-eval/` 的格式保存。重复审查漏检或误报交 Evolution 评估，不另建 backlog。
