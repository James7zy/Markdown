# Markdown · 当前执行计划：Windows 11 首发与 Linux x86-64 后续交付

> 同步自 Linear 文档 [Markdown · 当前执行计划：Windows 11 首发与 Linux x86-64 后续交付](<https://linear.app/jamestam/document/markdown-%E5%BD%93%E5%89%8D%E6%89%A7%E8%A1%8C%E8%AE%A1%E5%88%92windows-11-%E9%A6%96%E5%8F%91%E4%B8%8E-linux-x86-64-%E5%90%8E%E7%BB%AD%E4%BA%A4%E4%BB%98-de60b860c259>)（Linear 最后更新 2026-12-08T07:14:50Z，同步于 2026-12-09）。2026-12-09 起项目改用 Jira，该文档已迁移为 Jira `MKD-10`，以 Jira 为准；本文件为仓库内快照，正文中的 Linear 链接保留作历史追溯，`H-xxx` 编号对应 Jira 任务上的 `Linear-H-xxx` 标签。
>
> 2026-12-09 复盘的调整见 [ADR-0003](../adr/0003-byte-source-and-absolute-memory-budget.md)：选型改为只做 Piece Tree，Rope（MD-005）作为备选；性能基础设施 MD-030、031、032、034、036、038 推迟到 MD-016 之后。第 1 节“MD-005—010”已按 ADR-0003 改为“MD-006—010”（MD-005 为条件任务）。首版需求补全与验收口径见 [ADR-0004](../adr/0004-first-release-requirements-and-acceptance.md)。

# 当前目标：先让自己用起来

更新：2026-12-07。依据项目发起者的最新确认，先交付 **Windows 11 x86-64**，用于本人实际编辑和预览 Markdown；随后交付 **Linux x86-64**。当前 x86 统一指 x86-64，不承诺 32 位版本。

本页是当前平台顺序、交付范围与需求导航的入口。已有 MD-001—053 保留原编号和历史证据。MD-044 收窄为首版基础预览，MD-037 承接 Linux x86-64 交付；原分屏增强移至 MD-014，SIMD/架构优化评审移至 MD-023。旧图集与旧审查记录保留历史追溯；其中的 Linux 优先顺序不再作为当前执行依据。

## 1. 交付顺序与出口

| 阶段 | 用户可获得的结果 | 主要任务 | 出口证据 |
| -- | -- | -- | -- |
| 早期验证 | Windows 可编译工程、正确性门禁、原生窗口及中文输入探针 | MD-024/025/026/029、MD-001—004、MD-013/018/021/039 | 实际构建、探针录屏/操作记录、固定样例与失败证据 |
| Windows 源码内测切片 | 可运行的单文档源码编辑包，可新建、打开、输入、粘贴、撤销、查找、保存、另存为和重开 | MD-006—010、MD-015/019 及其基础依赖 | 版本化运行包、SHA、安装/启动/回退与数据保护结果 |
| Windows 个人日用版 | 源码编辑加基础 Markdown 预览，用本人实际文档完成日常工作并修复阻断问题 | MD-011/052/044/016 | 包含预览的准确 SHA、Windows 11 实机体验、基线/预算、反馈与复验 |
| Linux x86-64 | 同一产品核心在首个明确的 Linux 环境可编辑、预览并日用 | MD-037 | Linux 构建/CI、可运行包、平台基线、主链及真实使用记录 |
| 后续平台与增强 | Linux ARM64、macOS，以及有证据支持的体验/性能增强 | MD-017/022 与 MD-Experience / MD-Extended | 各任务独立支持矩阵与验证结果 |

Windows 日用出口是 [MD-016](<https://linear.app/jamestam/issue/H-309>)。MD-019 先形成源码编辑内测包；MD-044 集成后使用同一打包流程重建，MD-016 必须验收确实包含基础预览的版本。打包流程不反向等待日用验收。

## 2. 当前交付关系图

![Windows 11 优先交付：源码内测、基础预览、个人日用与后续 Linux](assets/execution-plan-delivery-graph.png)

图中箭头表示能力推进与证据反馈，虚线表示实验反馈；**硬前置以各任务的 Blocks / Blocked by 为准**。完整 AutoResearch 执行器在独立分支推进，不能成为 Windows 日用版的隐含前置。旧任务内的原始图保留，不据此恢复旧平台顺序。

### 可编辑关系图

```mermaid
flowchart TD
    A["范围、接口与 Windows 平台契约"] --> B["最小 Harness 与早期 CI"]
    A --> C["Windows GUI 与中文输入探针"]
    B --> D["Buffer 基线、文档核心与安全保存"]
    C --> E["源码编辑内测包"]
    D --> E
    D --> F["受控性能实验"]
    F -. "候选与证据" .-> D
    E --> G["基础 Markdown 预览"]
    G --> H["Windows 11 x86-64 个人日用验收"]
    E --> H
    H --> I["Linux x86-64"]
    I --> J["Linux ARM64 与 macOS"]
    H --> K["后续体验与性能增强"]
```

## 3. Windows 首版范围

| 能力 | 首版要求 | 后续增强 |
| -- | -- | -- |
| 文档工作流 | 单文档、新建/打开、保存/另存为、重开、未保存退出保护 | Tab、会话管理、多文档 |
| 编辑 | 中文 IME、光标/选区、复制/剪切/粘贴、插删、撤销/重做、普通查找、必要快捷键 | 完整命令系统、正则替换、Outline |
| 预览 | 标题、段落、列表、引用、强调、链接、代码块；源码与预览共享版本及未保存内容 | 完整 GFM、复杂图片/表格、高亮、分屏、增量富文本 |
| 刷新与取消 | 可先手动或有预算的防抖刷新；后台任务可取消、过期结果不能覆盖新版本 | 更细粒度增量与局部重绘 |
| 数据保护 | 保存失败不损坏原文件、外部修改不静默覆盖、拒绝不支持编码不破坏数据、关闭保护 | 完整自动保存、编辑日志、崩溃恢复 |
| 大文件 | 明确读取/源码编辑/预览边界；超预算回到源码，保持编辑保存可用 | 10 GiB 独立压力验证和复杂富文本优化 |
| 平台 | Windows 11 x86-64 实机，中文输入、剪贴板、文件对话框、缩放与保存语义 | Linux x86-64，其后 ARM64/macOS |

图片、表格和语法高亮逐项标注支持、占位/源码回退或延期；不把有限基础预览宣称为完整 GFM。远程资源默认不加载，原始 HTML 禁用或按文本显示，不执行脚本，外部链接按声明策略由用户操作打开。

MD-052 先用独立策略测试/夹具完成首版策略，不等待真实预览 UI；MD-044 接入并验证真实链路。后续开启本地图片、网络资源或复杂解码时，由 MD-042/014 等实现任务补充路径、符号链接、资源量和取消验证。

## 4. 个人日用验收

1. 从版本化 Windows 运行包启动，使用自己的实际 Markdown 文档完成新建/打开、中文输入、粘贴、查找、撤销、保存/另存为与重开。
2. 在未保存编辑下切换源码和预览，验证内容、版本和撤销语义一致；记录解析失败、取消和大文件回退行为。
3. 重放最低数据保护集合：未保存退出、保存失败、外部修改、编码拒绝、超长行/超预算与关闭。
4. 记录首次可交互呈现、输入到呈现、预览更新、滚动、搜索、保存及平台内存，并按预先冻结的边界判定。
5. 用版本/SHA、实际场景、是否阻断、复现步骤、修复与复验形成反馈。自动测试与本人体验分开记录，尚未实际使用时保持待验证。

源码内测切片用于尽早体验；日用出口必须包括基础预览。出现数据正确性缺陷或主链无法完成时，不声明日用通过。完整增量渲染、分屏、Tab、完整崩溃恢复、自动实验执行器和其他平台均不作为此出口的前置。

## 5. 早期工程与平台约束

* **CI 提前**：MD-018 只等待最小 Harness 与核心正确性门禁，能在完整 GUI/打包前关闭；后续模块负责扩展相关 job。Windows runner 的实际 OS/版本必须留证，不能把服务端 runner 成功当作 Windows 11 GUI 验证。
* **探针提前**：MD-013 使用小型内存夹具验证 Windows 窗口、IME、剪贴板、文件对话框和缩放，不等待完整 Buffer/I/O/解析。MD-039 验证文本显示和源码位置映射，MD-015 做真实编辑集成。
* **Windows 文件契约提前**：MD-021 用临时文件/独立夹具验证路径、共享/占用、映射或分块读取、外部修改和保存/替换。MD-008/010 再做产品集成；不将 POSIX mmap 或 Linux 文件锁语义直接套用到 Windows。
* **首轮选型有停止条件**：MD-007 用统一正确性和性能规则比较 Buffer 候选；投入有上限，差异不显著时可按事先声明的维护成本等规则暂用有效基线，保留集成后复核条件。
* **构建可复跑**：Windows 原生命令、工具链、依赖版本、运行包、输入夹具与结果均可追溯；不把 WSL/Linux 脚本作为唯一首发验证方式。

## 6. 性能实验规则

| 项目 | 当前要求 |
| -- | -- |
| 责任顺序 | MD-024 定义范围、schema、测量边界与冻结责任即可关闭；MD-004 测基线噪声并在比较候选前冻结核心实验规则；MD-015/044 建立编辑 GUI/预览基线；MD-016 正式验收前冻结 GUI/预览预算 |
| 采纳规则 | 预先确定主要场景/指标、不可退化条件、内存约束、复跑次数、噪声方法及采纳/拒绝/证据不足判据，不看完结果后挑指标 |
| 留出终验 | 候选和规则冻结后使用独立留出集；若针对终验继续调优，将旧终验移入回归并换独立版本 |
| 指标边界 | 无 GUI 的源码窗口读取不标为 UI 首屏；加载、编辑、读取、哈希/诊断分别计量 |
| Windows 内存 | 分别记录 WorkingSetSize / PeakWorkingSetSize 与 PrivateUsage（私有提交量），保留单位、采样方法、进程边界；提交量不当作驻留内存 |
| Linux 内存 | Linux 阶段单独记录 RSS 等指标，按 OS/版本、架构、机器和构建分别建立基线；Windows 与 Linux 原始值不直接混比 |
| 数据规模 | 个人实际文档与 1 MiB/100 MiB 常规核心轨迹分开；1 GiB 为压测，10 GiB 为后续明确机器/预算的压力场景 |
| 证据 | 原始样本、P50/P95/P99、样本数、环境/缓存/种子、数据哈希、baseline/candidate SHA、evaluator 版本和完整失败结果 |
| 实验运行器 | 固定 evaluator、评估器权限分离、隔离分支、时间/成本/失败预算、自动回滚；可靠人工流程可先行，MD-030 不阻塞首版 |

Windows 字段定义参考 [Microsoft PROCESS_MEMORY_COUNTERS_EX](<https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex>)。具体可采集能力由工具链和平台探针证明；诊断工具在 MD-035 中选用 Windows 可用方案，Linux perf/FlameGraph 留到相应平台阶段。

## 7. 批次与里程碑用法

M0—M7 保留原 ID 和模块分组；编号表示能力分类，**不要求 M0 全部完成后才进入 M1，也不要求所有里程碑清零才交首版**。具体先后以硬依赖和以下批次为准：

| 批次 | 用途 |
| -- | -- |
| MD-Foundation | 范围、接口、工程、早期 CI、Windows GUI/文本探针 |
| MD-Experiment | 首轮 Buffer 实验与独立推进的实验工程能力 |
| MD-Core | 文档/读取/保存/解析及 Windows 文件契约 |
| MD-Windows-MVP | Windows 主链、基础预览策略/实现、内测打包与个人日用出口 |
| MD-Experience | 后续增量渲染、分屏、Tab、完整恢复等体验能力 |
| MD-Linux-x64 | Windows 日用后交付 Linux x86-64 |
| MD-MultiArch | 后续 Linux ARM64 |
| MD-Extended | macOS、SIMD/GPU/WYSIWYG/插件条件评审与后续 Agent Eval |

批次是范围导航，不表示同批次内所有任务都是首版门禁；特别是 MD-030 的自动实验运行器独立推进。首版边界以 MD-024/016 和实际硬依赖为准。

## 8. 历史与当前资料

* 当前 AutoResearch 专题：[Markdown · AutoResearch 自主性能实验专题](<https://linear.app/jamestam/document/markdown-autoresearch-%E8%87%AA%E4%B8%BB%E6%80%A7%E8%83%BD%E5%AE%9E%E9%AA%8C%E4%B8%93%E9%A2%98-2dab54b5c040>)，保留原始总体架构图并补充 Windows 优先执行规则。
* 历史图集：[核心图集与需求映射](<https://linear.app/jamestam/document/markdown-%E6%A0%B8%E5%BF%83%E5%9B%BE%E9%9B%86%E4%B8%8E%E9%9C%80%E6%B1%82%E6%98%A0%E5%B0%84-13d90647022a>)。
* 历史审查：[需求审查与补全记录 · 2026-12-06](<https://linear.app/jamestam/document/markdown-%E9%9C%80%E6%B1%82%E5%AE%A1%E6%9F%A5%E4%B8%8E%E8%A1%A5%E5%85%A8%E8%AE%B0%E5%BD%95-2026-12-06-df532c6189f8>)。

本次修改为需求与交付计划调整，不表示实现、性能或实际体验已经通过。保持原任务状态，不添加未经确认的负责人、截止日期或实测收益。

## 9. 完整需求映射（53 项）

保留全部原任务 ID。MD-018 已归入早期 CI 所在的 M1；MD-037 转入 M6 负责 Linux x86-64，MD-044 仍在 M5 负责首版基础预览。

### M0 · 产品定位与系统架构

| 需求 | 批次 | 主责环 |
| -- | -- | -- |
| [MD-024 产品范围与验收矩阵：Windows 11 个人日用优先](<https://linear.app/jamestam/issue/H-341>) | MD-Foundation | MD-Delivery |
| [MD-025 Rust / C++ 技术选型与实验 ADR](<https://linear.app/jamestam/issue/H-342>) | MD-Foundation | MD-Delivery |
| [MD-026 编辑器整体分层架构与模块依赖设计](<https://linear.app/jamestam/issue/H-343>) | MD-Foundation | MD-Delivery |
| [MD-027 Event Loop、线程模型与后台任务调度](<https://linear.app/jamestam/issue/H-344>) | MD-Foundation | MD-Delivery |
| [MD-028 内存预算、资源生命周期与缓存管理](<https://linear.app/jamestam/issue/H-345>) | MD-Foundation | MD-Delivery |

### M1 · 性能基线、早期 CI 与三环治理

| 需求 | 批次 | 主责环 |
| -- | -- | -- |
| [MD-001 冻结 Text Buffer 接口、坐标和实验边界](<https://linear.app/jamestam/issue/H-294>) | MD-Experiment | MD-Delivery |
| [MD-002 建立确定性编辑轨迹与参考缓冲区](<https://linear.app/jamestam/issue/H-296>) | MD-Experiment | MD-Quality |
| [MD-003 建立独立正确性门禁并验证它能抓到丢字](<https://linear.app/jamestam/issue/H-299>) | MD-Experiment | MD-Quality |
| [MD-004 建立无 GUI 性能基线和原始数据格式](<https://linear.app/jamestam/issue/H-300>) | MD-Experiment | MD-Quality |
| [MD-007 收口 Experiment 001：复跑、留出验证与选型 ADR](<https://linear.app/jamestam/issue/H-301>) | MD-Experiment | MD-Evolution |
| [MD-018 Windows x86-64 早期 CI 与核心正确性门禁](<https://linear.app/jamestam/issue/H-311>) | MD-Foundation | MD-Quality |
| [MD-020 建立三环协作协议与失败样本改进闭环](<https://linear.app/jamestam/issue/H-313>) | MD-Experiment | MD-Evolution |
| [MD-029 仓库初始化、AGENTS.md 与工程 Harness](<https://linear.app/jamestam/issue/H-346>) | MD-Foundation | MD-Delivery |
| [MD-030 实现 AutoResearch 自主实验执行器](<https://linear.app/jamestam/issue/H-347>) | MD-Experiment | MD-Delivery |
| [MD-031 实验分支隔离、预算控制与自动回滚](<https://linear.app/jamestam/issue/H-348>) | MD-Experiment | MD-Delivery |
| [MD-032 实验历史、假设管理与结果追踪](<https://linear.app/jamestam/issue/H-349>) | MD-Experiment | MD-Delivery |
| [MD-033 建立 Agent Eval 与失败样本回归体系](<https://linear.app/jamestam/issue/H-350>) | MD-Extended | MD-Evolution |
| [MD-034 建立竞品性能对比与统一测试数据集](<https://linear.app/jamestam/issue/H-351>) | MD-Experiment | MD-Quality |
| [MD-035 平台性能剖析与内存诊断（Windows 优先）](<https://linear.app/jamestam/issue/H-352>) | MD-Core | MD-Quality |
| [MD-036 性能预算和历史趋势分析体系](<https://linear.app/jamestam/issue/H-353>) | MD-Core | MD-Quality |
| [MD-038 长时间编辑、内存增长与资源释放测试](<https://linear.app/jamestam/issue/H-355>) | MD-Experience | MD-Quality |

### M2 · 文档核心与大文件 I/O

| 需求 | 批次 | 主责环 |
| -- | -- | -- |
| [MD-005 实现 Rope 候选并接入统一 Harness](<https://linear.app/jamestam/issue/H-295>) | MD-Experiment | MD-Delivery |
| [MD-006 实现 Piece Tree 候选并接入统一 Harness](<https://linear.app/jamestam/issue/H-298>) | MD-Experiment | MD-Delivery |
| [MD-008 按需打开大文件并构建可取消的稀疏行索引](<https://linear.app/jamestam/issue/H-303>) | MD-Core | MD-Delivery |
| [MD-009 完善文档快照、版本与撤销／重做](<https://linear.app/jamestam/issue/H-302>) | MD-Core | MD-Delivery |
| [MD-010 实现可取消搜索与字节无损保存](<https://linear.app/jamestam/issue/H-306>) | MD-Core | MD-Delivery |
| [MD-051 文件编码、换行符与异常输入兼容](<https://linear.app/jamestam/issue/H-368>) | MD-Core | MD-Delivery |

### M3 · Markdown 解析与语义

| 需求 | 批次 | 主责环 |
| -- | -- | -- |
| [MD-011 建立 CommonMark 全量解析与源码位置基线](<https://linear.app/jamestam/issue/H-297>) | MD-Core | MD-Delivery |
| [MD-012 实现增量块解析、跨块失效和过期任务取消](<https://linear.app/jamestam/issue/H-305>) | MD-Experience | MD-Delivery |
| [MD-049 GFM 扩展、语法高亮与主题系统](<https://linear.app/jamestam/issue/H-366>) | MD-Experience | MD-Delivery |

### M4 · Windows 交互与后续渲染优化

| 需求 | 批次 | 主责环 |
| -- | -- | -- |
| [MD-013 Windows 11 x86-64 GUI、中文输入探针与最小窗口](<https://linear.app/jamestam/issue/H-304>) | MD-Foundation | MD-Delivery |
| [MD-014 增量富文本、局部重绘与后续分屏优化](<https://linear.app/jamestam/issue/H-307>) | MD-Experience | MD-Delivery |
| [MD-015 Windows 源码编辑主链、剪贴板与数据保护](<https://linear.app/jamestam/issue/H-308>) | MD-Windows-MVP | MD-Delivery |
| [MD-039 Windows 文本显示、中文输入与源码位置映射](<https://linear.app/jamestam/issue/H-356>) | MD-Foundation | MD-Delivery |
| [MD-040 Glyph Cache 与渲染资源管理](<https://linear.app/jamestam/issue/H-357>) | MD-Experience | MD-Delivery |
| [MD-041 Dirty Region 局部刷新机制](<https://linear.app/jamestam/issue/H-358>) | MD-Experience | MD-Delivery |
| [MD-042 图片、代码块、表格的异步渲染](<https://linear.app/jamestam/issue/H-359>) | MD-Experience | MD-Delivery |
| [MD-043 超长行、复杂文档的渲染降级机制](<https://linear.app/jamestam/issue/H-360>) | MD-Experience | MD-Delivery |

### M5 · Windows 日用出口与产品可靠性

| 需求 | 批次 | 主责环 |
| -- | -- | -- |
| [MD-016 Windows 11 x86-64 个人日用验收与反馈闭环](<https://linear.app/jamestam/issue/H-309>) | MD-Windows-MVP | MD-Quality |
| [MD-044 Windows 首版基础 Markdown 预览与源码切换](<https://linear.app/jamestam/issue/H-361>) | MD-Windows-MVP | MD-Delivery |
| [MD-045 多文档、Tab 与会话管理](<https://linear.app/jamestam/issue/H-362>) | MD-Experience | MD-Delivery |
| [MD-046 Command Palette、快捷键与命令系统](<https://linear.app/jamestam/issue/H-363>) | MD-Experience | MD-Delivery |
| [MD-047 文档目录 Outline 与标题快速跳转](<https://linear.app/jamestam/issue/H-364>) | MD-Experience | MD-Delivery |
| [MD-048 查找替换、正则搜索与匹配高亮](<https://linear.app/jamestam/issue/H-365>) | MD-Experience | MD-Delivery |
| [MD-050 崩溃恢复、自动保存与编辑日志](<https://linear.app/jamestam/issue/H-367>) | MD-Experience | MD-Delivery |
| [MD-052 Markdown HTML、外部链接及资源加载安全](<https://linear.app/jamestam/issue/H-369>) | MD-Windows-MVP | MD-Delivery |
| [MD-053 错误诊断、异常报告与故障注入](<https://linear.app/jamestam/issue/H-370>) | MD-Experience | MD-Quality |

### M6 · Windows 打包与后续平台交付

| 需求 | 批次 | 主责环 |
| -- | -- | -- |
| [MD-017 Linux ARM64 后续适配、产物与核心验证](<https://linear.app/jamestam/issue/H-310>) | MD-MultiArch | MD-Quality |
| [MD-019 Windows 11 x86-64 内测包、安装与回退验证](<https://linear.app/jamestam/issue/H-312>) | MD-Windows-MVP | MD-Delivery |
| [MD-021 Windows 11 平台文件服务与保存行为契约](<https://linear.app/jamestam/issue/H-314>) | MD-Core | MD-Delivery |
| [MD-022 macOS 后续适配与验证](<https://linear.app/jamestam/issue/H-316>) | MD-Extended | MD-Delivery |
| [MD-037 Linux x86-64 第二阶段适配、日用验收与打包](<https://linear.app/jamestam/issue/H-354>) | MD-Linux-x64 | MD-Delivery |

### M7 · 后续优化与能力评审

| 需求 | 批次 | 主责环 |
| -- | -- | -- |
| [MD-023 评审 SIMD、GPU、WYSIWYG 与插件的引入条件](<https://linear.app/jamestam/issue/H-315>) | MD-Extended | MD-Evolution |
