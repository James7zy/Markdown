# Delivery Loop：功能交付协议

> 共同治理、专家职责、双关卡、护栏与分支规则见 [README.md](README.md)；本协议不替代共同规则。

## superpowers 技能绑定

superpowers 插件仅在本工程启用（`.claude/settings.json`，不入库）。

| 阶段 | 技能 |
|---|---|
| 切片设计 / spec | `superpowers:brainstorming`（需求不清时） |
| 开工建分支 | `superpowers:using-git-worktrees`（feature 分支规程） |
| 写实施 plan | `superpowers:writing-plans`（精确路径、完整代码、验证步骤） |
| 实现 | `superpowers:executing-plans`（主会话自实现）或 `superpowers:subagent-driven-development` |
| 编码中 | `superpowers:test-driven-development`（RED → GREEN → REFACTOR） |
| 合并前 | `superpowers:requesting-code-review`（关卡②载体之一） |
| 收尾声明前 | `superpowers:verification-before-completion` |
| 门禁失败 | `superpowers:systematic-debugging` |

`superpowers:finishing-a-development-branch` 不适用：合并目标固定为 `develop`，线性合并。

## 分级 TDD

- **host 单测层（严格 RED → GREEN → REFACTOR）**：`tests/unit/` + `ctest`，零依赖断言 runner。被测 L2 / L3 模块必须 OS 与 ISA 中立，host 与 Windows 编译同一份源文件。提交顺序：**RED 提交（仅失败测试与必要的空桩）→ GREEN 提交（最小实现）**，在 git 历史中可见。
- **差分正确性层**：候选实现与参考实现在同一编辑轨迹上逐步对照；门禁自检必须证明故障注入（悄悄丢一次编辑、错算行索引）会让门禁失败。
- **Windows 层**：`scripts/test-windows.sh` 交叉构建并在 Wine 下运行同一套单元测试。涉及 `src/platform/win32/` 的改动，以真实 Windows 环境的结果为准。
- **性能层**：只在性能切片或 Experiment issue 中要求，验收归 [Quality](quality.md)。

提交粒度：每片 spec 文档 1 个、测试 1 个、实现 ≥1 个、报告与 devlog 1 个；中间修正 squash 进对应提交。

## 切片生命周期

```mermaid
sequenceDiagram
    participant U as 用户 / Linear
    participant A as 架构师
    participant D as 高级研发工程师
    participant T as 测试专家（新 subagent）
    U->>A: Linear 中的下一个切片
    A->>A: spec / plan，关卡① 批准
    A-->>D: 开工（feature/<名称>）
    D->>D: RED（失败测试）→ GREEN（最小实现）
    D->>T: 待验 commit、复跑命令、预期观察
    T->>T: 独立复跑必需门禁，寻找反例
    T-->>A: 门禁结果与审查发现
    A->>A: 关卡② code review
    alt 全绿且 review 通过
        A-->>U: 线性合入 develop，推送，同步 Linear
    else 红或 review 不过
        A-->>D: 打回修复（计入 2-strike）
    end
```

## 增量执行规则

- 开工前在 spec 写明：目标、非目标、验收行为、可能的假阳性、必需门禁。
- 每片独立上下文；新切片从 CLAUDE.md、CONTEXT.md、Linear、相关 ADR / spec / plan 与上一份报告恢复。
- 测试专家从待验 commit 独立取证，记录 commit、命令、环境（编译器版本、OS、CPU）、结果、日志位置与未运行项。研发自测不能替代独立验收。
- 合入前确认验收与 review 对应最终提交；rebase 或代码变化后重新评审差异并复跑必需门禁。
- 区分“切片可合入”与“能力可关闭”：上层能力缺证据则 Linear issue 保持进行中。
- 当前切片内的失败由 Delivery 修复，不得转入 Quality 以重置预算。

## 与其他闭环的交接

跨切片缺陷、非阻塞验证缺口与性能假设交 [Quality](quality.md)；重复流程失败与 Harness 瓶颈交 [Evolution](evolution.md)。
