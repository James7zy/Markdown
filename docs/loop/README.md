# Loop Engineering 设计（markdow）

项目治理与决策授权见 [CLAUDE.md](../../CLAUDE.md)。当前里程碑、切片顺序与进度以 Jira 为准（项目 `MKD`，见 [CONTEXT.md](../../CONTEXT.md)）。本协议由 Hypervisor 项目的三环协议迁移而来，按 [AutoResearch 程序](../../research/program.md) 强化了性能实验，按 MKD-23 / MKD-46 等切片的实际做法补齐了 Windows 与 GUI 门禁。

## 目标与结束条件

以 Delivery、Quality、Evolution 三个不同频率的工程闭环分别优化功能交付、产品质量（含性能）和研发系统本身。复用三专家与三类反馈机制，不增加常驻 agent。切片满足合入条件后，将结果同步到对应 Jira issue；里程碑收尾时复核能力缺口，记录仍待验证或实现的部分。

## 宪法（优先级高于 loop 一切偏好）

1. 遵守 CLAUDE.md 的项目治理规则：ponytail 最小完整改动、Benchmark First、正确性门禁、中文文档与 Mermaid 架构图、`.claude/` 不入库。
2. 已接受 ADR 与架构边界优先，不能以精简为由削弱；尤其是 [ADR-0002](../adr/0002-platform-arch-layering.md) 的核心中立、[ADR-0001](../adr/0001-core-cpp23-zero-deps.md) 的核心与测试零第三方依赖、[ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md) 的 64 MiB 绝对内存预算。
3. 架构师按授权裁定 issue 关闭、范围与优先级，并负责**新增需求**：新需求先写入 Jira（动机、验收行为、所属里程碑），再进入切片。范围变更须在执行前写入 ADR、spec 或报告，并遵守范围锁。
4. 正确性门禁不可为性能让步；候选目标不是实测结果；Wine 中的通过不等于 Windows 通过，验收以 Windows 11 虚拟机为准。

## 协议入口

本文件维护三个工程闭环的共同治理、专家职责、反馈模型、门禁、分支规则与调度护栏。执行具体任务前，先读本文件，再按任务类型加载对应协议；三个协议均受本文件及 CLAUDE.md 约束，不能独立放宽共同门禁。

| 协议 | 何时读取 |
|---|---|
| [Delivery Loop](delivery.md) | 功能切片、内测包切片、分级 TDD、独立验收与交付 |
| [Quality Loop](quality.md) | 跨切片缺陷、性能实验（AutoResearch）、验证盲区与里程碑复核 |
| [Evolution Loop](evolution.md) | 重复失败、Agent Eval、Reviewer Eval 与 Harness 改进 |

## 三个工程闭环与反馈机制

工程闭环回答“优化什么、何时启动、何时结束”，三专家回答“由谁执行”，三类反馈回答“如何取得反馈并据此迭代”。三者不是一一对应关系，不另建六个执行器。

| 闭环 | 优化对象 | 触发 | 结束 |
|---|---|---|---|
| Delivery | 编辑器功能与内测包交付 | Jira 中下一个已批准切片 | 本片必需门禁与 review 通过、合入并交接，或触发护栏停止 |
| Quality | 正确性、性能与验证可信度 | 回归、缺陷、验证盲区、性能实验、里程碑复核 | 反例消失且回归保护建立；性能候选保留或回退有证据；或记录缺口并裁定后续安排 |
| Evolution | Agent、Skills、规则与 Harness | 同类失败重复两次，或每 5 个切片复盘 | 对照评估有证据，且用户批准采用或明确拒绝；无收益则保留原方案 |

```mermaid
flowchart TD
    U["用户与 Jira：目标、授权、优先级"] --> DL["Delivery：功能交付"]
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

- **Agentic coding loop**：高级研发工程师在切片内按 RED → GREEN → 门禁迭代，直到满足 spec。
- **Developer feedback loop**：主会话通过切片报告与 devlog 向用户交接用法、原理、取舍与证据，不只报告“已完成”；架构师依据证据裁定下一步。
- **External feedback loop**：测试专家用 host 单测、Wine 门禁、GUI 自检、Windows 11 虚拟机门禁、差分正确性门禁与基准独立验证。真实文档试用、物理机性能与虚拟机不能覆盖的项按里程碑由用户执行，结果按 [实机验收矩阵](../specs/mkd-13-product-acceptance.md) 记录。

## 必需门禁

| 改动范围 | 必需门禁 |
|---|---|
| 任何代码改动 | `scripts/test.sh`（host 构建、`ctest`、核心中立检查）与 `scripts/test-windows.sh`（MinGW 交叉构建 + Wine 下同一套单测） |
| 任何进入 Windows 程序或其测试的代码改动 | 加 `scripts/test-windows-vm.sh`（SSH 主机 `D` 上的 Windows 11 虚拟机，原生运行全部单元测试与 GUI 自检） |
| `src/app/win32/`、GUI 自检脚本 | 加 `scripts/test-gui.sh`（Wine + Xvfb 下的 `--self-test` 与 `scripts/check-gui-*.sh`） |
| `packaging/`、版本号、内测包 | 加 `scripts/package-windows.sh`（全新 Wine 前缀中安装 / 试用 / 升级 / 卸载检查），并在 Windows 11 虚拟机中安装、启动、升级、卸载各一次 |
| 性能切片、Experiment issue | 加 `scripts/benchmark.sh` 与 [constraints.md](../../research/constraints.md) 规定的重复与留出复核 |
| 纯文档 | 不跑门禁；链接与引用路径须存在 |

工具链用 `scripts/bootstrap-toolchain.sh` 解包到 `~/.local/opt/markdow-toolchain`，无需 sudo。

**Windows 11 虚拟机是验收准则**（用户决定，2026-12-26，[MKD-86](../specs/mkd-86-vm-gate.md)）：

- 按上表需要此门禁的改动，合入 `develop` 前，待验 commit 必须在虚拟机中得到 `PASS`，并由测试专家在关卡②独立运行。Wine 通过而虚拟机失败，以虚拟机为准，不得合入。
- `NOT RUN`（虚拟机关机、锁屏、被占用、主机连不上）不是通过：切片停在合入前，报告写“虚拟机未运行”和原因，不得以 Wine 结果代替。
- 脚本之外的界面行为（真实启动、资源管理器操作、输入法、安装包），切片涉及时在虚拟机中手动操作并留截图；内测包须在虚拟机中安装、启动、升级、卸载各一次，结束后卸载。
- 虚拟机是用户的机器：脚本只在共享目录的 `markdow-gate/`、自己的临时目录和注册表键 `HKCU\Software\markdow-self-test` 中写入，结束后删除；会占用剪贴板，只还原其中的文字。不动用户的文件、窗口与账号；改过的系统设置须还原；一次只跑一个。
- 虚拟机不能证明的项记 `Verification Gap`：物理机性能与内存预算、多显示器、真实显卡、未安装的输入法（如微软拼音）。

Wine 与 Xvfb 仍先跑，用于快速反馈和虚拟机尚未覆盖的启动路径检查。

## 三专家

| 角色 | 职责 | 强制关卡 |
|---|---|---|
| 架构师 | ponytail 执法；spec / plan 评审；切片 code review；ADR 把关；核心中立执法；设计模式检查；**新增需求并同步 Jira**；项目有利型技术决策径行裁定并记录 | ① 切片开工前 spec 批准 ② 合入前 review 阻塞 |
| 高级研发工程师 | 按批准的 plan 实现切片，提交可复验的改动与自测证据 | 关卡①通过后开工，由测试专家独立验收 |
| 测试专家 | 独立验收：边界、UTF-8 / BOM / CRLF / EOF、撤销与恢复、并发与取消、窗口消息、安装与回退、性能噪声 | 必需门禁失败或缺少本片验收证据时阻塞合入 |

**执行方式**：架构师与高级研发工程师由主会话担任；测试专家在关卡②由**一个全新 subagent** 担任，只拿 spec、待验 commit 与复跑命令，不继承实现过程的对话。backlog 主轴是 Jira 路线图（[执行计划](../plans/execution-plan-windows-first.md)）；参考项目只作实现查阅。

### 架构师职责细则

**定位**：熟悉大文件编辑器与 Windows 原生 GUI 的资深架构师，守护项目朝“Windows 首发、多平台多架构可融合的超大文档 Markdown 编辑器”演进。

1. **两道阻塞关卡**：① 切片开工前 spec / plan 批准（不过不开工）；② 合入 `develop` 前 code review（不过不合并，打回计入 2-strike 护栏）。
2. **执法**：落实 CLAUDE.md 的治理规则；触及排序或架构边界的新决策必须先落 ADR；L2 / L3 不含 OS 或 ISA 头文件（`scripts/check-neutrality.sh`）；编辑逻辑留在 `src/editor/`，Win32 外壳只在 `src/app/win32/`（ADR-0005）。按 CLAUDE.md 先检查可复用的设计模式，选用与放弃的模式写进 spec / ADR。
3. **选型参照系**：

   | 参照 | 用在哪 |
   |---|---|
   | VS Code Piece Tree / Zed Rope（SumTree）/ xi-editor | 文本缓冲区、增量计算、行索引 |
   | Klogg | 大文件访问、稀疏索引、后台扫描 |
   | Alacritty | 事件驱动、可见区优先、脏区更新、字形缓存（不照搬固定网格） |
   | MD4C / Tachyon | Markdown 块解析与增量重算 |

   借鉴前过 ponytail“这值得吗”检验；与零依赖核心、64 MiB 绝对内存预算或核心中立冲突即弃。
4. **方向守护**：gap sweep 产物的里程碑归属裁决与“评估后不做”守门（判定基准：是否违背已接受 ADR、内存预算或首版范围 [ADR-0007](../adr/0007-windows-daily-scope.md)）；每一步都应缩短而不是偏离产品目标的距离。

### 高级研发工程师职责细则

1. **实现切片**：从 spec 承诺的行为追到生产入口与调用方（编辑器核心、Win32 消息、打包脚本），按批准的 plan 完成最小改动，同步受影响的测试、fixture、自检脚本与说明。架构边界或范围变更交架构师裁定。
2. **验证改动**：按 [分级 TDD](delivery.md#分级-tdd) 验证。纯逻辑先让 host 单测暴露错误，再提交使其通过的实现；涉及窗口时运行 `scripts/test-gui.sh` 并核对截图与日志。
3. **交给测试专家**：提供待验 commit、复跑命令、预期观察与已知缺口。收到失败反例后定位根因并提交修复，把原反例与修复版本一起交回复验。

### 测试专家职责细则

1. **独立取证**：从 spec 的验收条件选择观察方法，检查可能被误判为成功的情形，例如候选悄悄丢弃一次编辑却返回成功、取消后旧结果晚到仍被接管、打包检查用了未提交源码构建的程序。
2. **执行关卡②的测试**：在待验 commit 的**独立工作树**上运行本片必需门禁；使用空闲的 Xvfb 显示号（`GUI_DISPLAY`、`PKG_DISPLAY`），不与主检出共用 `build-win/` 或 `dist/`。`test-gui.sh` 默认在各自检出的 `build-win/wineprefix-gui` 中运行（`GUI_WINEPREFIX` 可覆盖），`test-windows.sh` 需另设 `WINEPREFIX`。虚拟机只有一台，`scripts/test-windows-vm.sh` 不与其他运行重叠。按改动检查边界、并发交错与取消。
3. **证明检查不是空跑**：对新增的门禁或自检做单项变异（改错期望、去掉一步），每一项都必须让检查失败。
4. **向架构师报告结论**：逐项给出观察、命令、环境与日志位置。失败时列出可复跑的反例，修复后复验。缺少合入所需证据时标出阻塞项；属于上层能力的待验项，交架构师在对应 Jira issue 跟踪。
5. **编写单元测试与回归用例**：把验收条件和发现的缺陷落成可复跑用例：纯逻辑进 `tests/unit/` 并接入 `ctest`，脚本行为进 `tests/scripts/`，窗口行为进 `scripts/gui-selftest.txt` 与 `scripts/check-gui-*.sh`。不留在一次性脚本里，不引第三方框架（ADR-0001）。写测试同样先 RED 后 GREEN。

### 护栏

- 单切片 subagent 派发上限约 5 次。
- 连续 2 次修复仍未通过门禁，停止该切片，在报告中记录失败证据，交用户裁决。
- 切片完成并交接后，按 Jira 路线图继续开发。
- 架构师将选型、范围归属与开放问题的裁定记录在对应 spec、ADR 或切片报告中。协议修改由用户决定。

## 分支与产物

- **`develop`** 是 loop 的集成分支，跟踪并推送到 `origin/develop`。
- **切片分支 `feature/mkd-<单号>-<名称>`**：从 `develop` 拉出，关卡①批准开工，关卡②通过后线性合回（`git rebase develop` 后 `git merge --ff-only`，不产生合并提交），并删除切片分支。纯文档提交可直接落在 `develop`。
- **`master`** 是用户所有的 release 线，只接收用户发起的 release / hotfix 合并；**loop 任何情况下不合并、不 rebase、不 push master**。master 若前进，develop 不主动跟随。
- **`release/*`、`hotfix/*`** 由用户发起，loop 不自行创建。内测包版本只在 `develop` 上打，交付文件在 `dist/`，不入库。
- 暂存只用显式路径，不用 `git add -u` / `-A`；用户未提交的 CLAUDE.md 等改动保持原样。
- 切片以 Jira 单号为准，不再单独编 S 号（ADR-0004）；报告标题写 MKD 单号。
- 切片报告（中文）写入 [`docs/reports/`](../reports/)，随切片交付：commit、门禁结果原文摘录、关卡②各轮发现与修复、架构师评审结论、已知缺口与下一步。报告标题下第一行固定为度量行：`度量：关卡② N 轮 · fix 提交 N 个 · 未运行项 … · 实机待验 …`，没有的写“无”。
- 已实现特性的用法、原理与验证证据写入 [`docs/devlog/`](../devlog/)，与报告互链；CONTEXT.md 的“当前切片”随之更新。
- 切片、合并或报告完成后，同步 Jira issue 状态，评论 commit、门禁结果与报告链接。同步失败时在报告中说明。

## Jira 约定

- 标签：`Feature`（功能）、`Quality`（质量任务）、`Verification Gap`（能力已实现但缺关闭证据，含 Windows 实机待验）、`Experiment`（AutoResearch 性能实验）。不混用；质量任务与验证缺口不当作功能任务排期。
- 每个 issue 写明：动机、验收行为、可能的假阳性、必需门禁、所属里程碑。
- 架构师新增需求时直接在 Jira 创建 issue，并在相关 spec 或报告中链接。

## 调度与度量（试行）

| 闭环 | 节奏 | 资源占比 | 主要度量 |
|---|---|---:|---|
| Delivery | 每个批准切片 | 70% | 已验收能力、交付周期、首次门禁通过率、关卡②轮数 |
| Quality | 缺陷事件、性能实验、里程碑 | 25% | 缺陷逃逸、反例复现、性能回归、噪声、实机待验项 |
| Evolution | 低频复盘或重复失败 | 5% | 人工干预、重复失败、成本 |

比例是非阻塞工作的初始参考，不是固定配额；正确性与数据完整性阻塞优先。主会话按 Jira 路线图调度，不因 Quality / Evolution 自行增加里程碑前置阶段，不启用独立后台循环。每片只记已有证据可支持的简要度量，缺失记“未采集”；不为统计新增重复报告。

试行以正常切片为载体：先执行三类反馈交接，再按发现的实际问题触发 Quality / Evolution。不为验证协议虚构缺陷或执行无关任务。实际跑若干切片后由用户评估是否调整频率、预算或自动化程度。
