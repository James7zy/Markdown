# Delivery Loop：功能交付协议

> 共同治理、专家职责、双关卡、必需门禁、护栏与分支规则见 [README.md](README.md)；项目治理与决策授权见 [CLAUDE.md](../../CLAUDE.md)。本协议不替代共同规则。

## superpowers 技能绑定

superpowers 插件仅在本工程启用（`.claude/settings.json`，不入库）。切片各阶段通过 Skill 工具加载对应技能。

| 阶段 | 技能 |
|---|---|
| 切片设计 / spec | `superpowers:brainstorming`（需求不清时；用户发起的盘问类交互可豁免） |
| 开工建分支 | `superpowers:using-git-worktrees`（feature 分支规程） |
| 写实施 plan | `superpowers:writing-plans`（精确路径、完整代码、验证步骤） |
| 实现 | `superpowers:executing-plans`（主会话自实现）或 `superpowers:subagent-driven-development` |
| 编码中 | `superpowers:test-driven-development`（RED → GREEN → REFACTOR） |
| 合并前 | `superpowers:requesting-code-review`（关卡②载体之一） |
| 收尾声明前 | `superpowers:verification-before-completion`（先跑验证再宣称完成） |
| 门禁失败 | `superpowers:systematic-debugging` |

`superpowers:finishing-a-development-branch` 不适用：合并目标固定为 `develop`，线性合并，不走该技能的 merge / PR 菜单。

## 分级 TDD

- **host 单测层（严格 RED → GREEN → REFACTOR）**：`tests/unit/` + `ctest`（`scripts/test.sh`），零依赖断言 runner。被测 L2 / L3 模块必须 OS 与 ISA 中立，host 与 Windows 编译同一份源文件。提交顺序：**RED 提交（仅失败测试与必要的空桩）→ GREEN 提交（最小实现）**，在 git 历史中可见。
- **差分正确性层**：候选实现与参考实现在同一编辑轨迹上逐步对照；门禁自检必须证明故障注入（悄悄丢一次编辑、错算行索引，见 `markdow-bench check --fault`）会让门禁失败。
- **Windows 层**：`scripts/test-windows.sh` 交叉构建并在 Wine 下运行同一套单元测试。涉及 `src/platform/win32/` 的行为，Wine 结果只作功能冒烟，最终以 Windows 11 虚拟机为准。
- **GUI 层**：动到 `src/app/win32/` 时，先在 `scripts/gui-selftest.txt` 或 `scripts/check-gui-*.sh` 加入失败步骤（RED 在旧程序上以明确诊断失败），再实现；`scripts/test-gui.sh` 截图存 `build-win/gui-shots/`。
- **虚拟机层**：`scripts/test-windows-vm.sh` 在 Windows 11 中原生运行同一套单元测试与 GUI 自检，结果在 `build-win/vm/`。只在 Windows 上出现的缺陷，RED 须在虚拟机中失败；能在 Wine 中重现的，两边都要失败。规则见[必需门禁](README.md#必需门禁)。
- **打包层**：动到 `packaging/` 或打内测包时跑 `scripts/package-windows.sh`，规则见下文“内测包切片”。
- **性能层**：只在性能切片或 Experiment issue 中要求，验收归 [Quality](quality.md)。

提交粒度：每片 spec 文档 1 个、测试 1 个、实现 ≥1 个、报告与 devlog 1 个；中间修正 squash 进对应提交。关卡②发现的问题以独立 fix 提交修复，便于报告逐轮引用。

## 切片生命周期

```mermaid
sequenceDiagram
    participant U as 用户 / Jira
    participant A as 架构师
    participant D as 高级研发工程师
    participant T as 测试专家（新 subagent）
    U->>A: Jira 中的下一个切片
    A->>A: spec / plan，关卡① 批准
    A-->>D: 开工（feature/mkd-<单号>-<名称>）
    D->>D: RED（失败测试）→ GREEN（最小实现）
    D->>T: 待验 commit、复跑命令、预期观察
    T->>T: 独立工作树复跑必需门禁，变异检查，寻找反例
    T-->>A: 门禁结果与审查发现
    A->>A: 关卡② code review
    alt 全绿且 review 通过
        A-->>U: 线性合入 develop，推送，同步 Jira
    else 红或 review 不过
        A-->>D: 打回修复（计入 2-strike）
    end
```

## 增量执行规则

- 开工前在 spec 写明：目标、非目标、验收行为、可能的假阳性、必需门禁；不另造任务文件。
- 每片独立上下文；新切片从 CLAUDE.md、CONTEXT.md、Jira、相关 ADR / spec / plan 与上一份报告恢复，不继承全部聊天历史。
- 测试专家从待验 commit 独立取证，记录 commit、命令、环境（OS、CPU、GCC / MinGW / Wine / NSIS 版本）、结果、日志位置与未运行项。研发自测不能替代独立验收。
- 合入前确认验收与 review 对应最终提交；rebase 或代码变化后重新评审差异并复跑必需门禁，不得复用与最终版本不匹配的通过结论。
- 区分“切片可合入”与“能力可关闭”：Wine 与虚拟机门禁已通过、虚拟机不能证明的项待验时，切片可合入，Jira issue 保持进行中；本片必需证据缺失则不得合入。
- 当前切片内的失败由 Delivery 修复，遵守约 5 次派发与 2-strike 护栏；不得转入 Quality 以重置预算或绕开阻塞。

## 内测包切片

内测包（MKD-46 系列）是独立切片，只在 `develop` 上打。

- 版本号在 `CMakeLists.txt` 提升；`scripts/package-windows.sh` 只接受构建输入无未提交改动、程序标记的提交等于 HEAD 的构建，全部检查通过后才移入 `dist/`，且拒绝覆盖已交付版本（`MARKDOW_REPACK=1` 只用于从干净提交重打未交付的包）。
- 交付前在 Windows 11 虚拟机中安装、启动、升级、卸载各一次，报告附截图。
- 保留上一版安装包供回退；报告记录各交付文件的字节数与 SHA-256、升级与回退检查结果、新增的实机试用项。
- 说明文档的每条新增或修改须与代码一致，由测试专家逐条核对。

## 三类反馈的验收交接

1. **编码**：开工前，架构师在 spec 写明要观察到的行为，以及一种会被误判为成功的情形。高级研发工程师据此实现。
2. **外部反馈**：测试专家独立选择能区分两种情形的观察方法。例如验证后台打开可取消时，先确认首段已显示且后台仍在读取，再确认取消后旧候选不会晚到接管、文档内容与未修改状态不变。本片专用场景与必需门禁均须在合入前通过。
3. **开发者反馈**：在能力 issue 的 Jira 评论中，逐条对照验收条件，链接已有证据，写明尚缺的观察（通常是 Windows 实机项）。实现切片合入后能力仍缺证据时，issue 保持进行中；证据齐备后由架构师关闭。报告优先写决定下一步的结果，完整日志从报告链接。

切片收尾时，由独立测试专家只凭 spec 与 Jira 回答：“哪项观察足以关闭这个 issue？现在有什么证据？”能指出证据或准确说出缺哪项观察，即交接成功。若仍需研发口头解释，只补写引起歧义的那一处。

## Code Review 执行细则

关卡②由架构师审查最终提交与 `develop` 的差异，可用 `code-review` 技能或 `superpowers:requesting-code-review` 获取独立只读意见；不增加常驻专家或重试预算。审查维度：spec 符合度、核心中立与分层、零依赖、内存预算、UTF-8 与换行字节保真、并发与取消、错误路径、测试是否会因被测行为退化而失败。发现按“阻断 / 次要 / nit”分级写入报告。

**关卡②固定检查项**（试行，来自以往报告中多次打回的同类发现；适用的逐项写明结论，不适用的写“不适用”）：

1. **构建与提交一致**：交付或截图所用程序由已提交的最终 commit 构建，“关于”与诊断中的提交标记等于该 commit（MKD-46 0.1.5）。
2. **说明与代码一致**：说明、devlog 中的每个上限、快捷键与“不可用”清单都能在代码中找到对应值，并逐条核对（MKD-46 0.1.5）。
3. **路径与目录**：中文路径、相对路径、工作目录与临时父目录都隔离；测试不在含真实文件的位置写入或清理（MKD-44、MKD-81）。
4. **取消与过期结果**：取消、切换文档或版本变化后，旧的后台结果不会晚到被接管（MKD-56）。
5. **检查不是空跑**：新增的门禁或自检步骤经单项变异验证会失败。

目前没有远端 CI（Windows CI 归 MKD-47）；即使以后接入，CI 也不替代本协议的独立门禁与虚拟机验收。

## 与其他闭环的交接

当前切片内失败仍按本协议修复，不重置重试预算。跨切片缺陷、非阻塞验证缺口与性能假设交 [Quality](quality.md) 裁定；重复流程失败与 Harness 瓶颈交 [Evolution](evolution.md) 复盘。
