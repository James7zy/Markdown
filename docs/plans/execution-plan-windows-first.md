# Markdow · Windows 个人日用交付计划

2026-12-14 冻结。[ADR-0007](../adr/0007-windows-daily-scope.md) 记录范围、性能目标和取舍。[MKD-10](https://hackers7corsair.atlassian.net/browse/MKD-10) 为 Jira 计划入口，[MKD-49](https://hackers7corsair.atlassian.net/browse/MKD-49) 负责 Windows 11 x86-64 个人日用验收。Jira 跟踪实际状态。本页列出目标，不代表开发或测试已经完成。

## 1. 交付顺序

每版交付可运行的 Windows 包，记录版本、提交、产物校验值、已知限制、测试结果、本人实机反馈及复验。0.1.0 保留作回退基线。[0.1.1 源码内测](../reports/mkd-46-beta-011.md) 和 [0.1.2 本地恢复内测](../reports/mkd-46-beta-012.md) 已打包，待 Windows 实机试用，0.1.9 集中复验。范围冻结后只允许数据安全缺陷、严重性能问题和日用阻断插入当期。

| 目标版本 | 用户可验证的结果 | 主要 Jira 工作 |
| --- | --- | --- |
| 0.1.0 | 内测基线，打开、输入、撤销、查找、保存和重开 | MKD-46、50、52 的既有交付，仍待实机验证 |
| 0.1.1 | 拒绝异常输入不丢旧文，外部修改或文件消失时不静默覆盖 | MKD-13、40、64、16、44，MKD-55/50 的保存与打开保护 |
| 0.1.2 | 本地增量恢复，未命名草稿可找回，手动保存原件 | MKD-38、56、17、72，诊断日志与草稿分别验证 |
| 0.1.3 | 后台建索引、取消搜索、普通替换、一次撤销 | MKD-39、57、55、50，承接 MKD-19 基础部分 |
| 0.1.4 | 固定解析样例、源码位置和资源访问策略 | MKD-54、15，含 MKD-18 的语法子集 |
| 0.1.5 | 编辑未保存文档并切换只读阅读，表格、图片与链接可用 | MKD-23，承接 MKD-24 的基础呈现 |
| 0.1.6 | 紧凑窗口、源码着色与主题，保留标记 | MKD-73、74、78 |
| 0.1.7 | 大纲跳转、编辑辅助、截图与图片拖放 | MKD-23/73 的大纲集成、75、76，承接 MKD-20 基础部分 |
| 0.1.8 | 多窗口去重、位置记忆和统计 | MKD-79、80、77，承接 MKD-22/51 的首版部分 |
| 0.1.9 | Windows 11 虚拟机中发现的原生缺陷修复，[提前单独交付](../reports/mkd-46-beta-019.md) | MKD-85、86、87、88、89 |
| 0.1.10 | 很大的文档编辑与保存不卡住窗口，光标按字符移动，[提前单独交付](../specs/mkd-46-beta-0110.md) | MKD-27、90、92，复测 MKD-50 |
| 0.1.11 | 切回窗口的提示不再丢失键盘，原件改名后可跟随，[提前单独交付](../specs/mkd-46-beta-0111.md) | MKD-44 |
| 0.1.12 | 折行文本的上下键与行尾单击修复，按词撤销，不换行时横向移动，[提前单独交付](../specs/mkd-46-beta-0112.md) | MKD-52、MKD-56 |
| 0.1.13 | 保存保留文件的权限与属性，三击选行，按词拖选，[提前单独交付](../specs/mkd-46-beta-0113.md) | MKD-44、MKD-52 |
| 0.1.14 | 拖选与三击修复，取消保存总能生效，附加数据很大时有进度，查找提速，[提前单独交付](../specs/mkd-46-beta-0114.md) | MKD-44、MKD-52、MKD-83 |
| 0.1.15 | Windows 原生构建、安装回退、实机性能与可靠性复验 | MKD-46、47、52、70、71 |
| 0.2.0 | 使用本人真实文档完成个人日用验收 | MKD-49 |
| 0.3.x | 后续增强，按能力独立验收 | MKD-18、19、20、22、24、51，分屏、Tab 与语言高亮等 |
| 1.0.0 | 满足公开发布条件后再决定发布 | MKD-28 长稳测试与 ADR-0007 发布清单 |

## 2. 依赖和交付边界

目标版本表示当期应有的能力。跨版本工单逐段交付，关闭仍需完整证据。MKD-55 在 0.1.1 先提供保存和冲突处理，0.1.3 交付搜索。MKD-16/17 可以先验证文件保护和恢复，原有整票关闭依赖保持。MKD-23/73 在 0.1.7 联合验证弹出式大纲。MKD-49 按下表验收首版部分，无需提前关闭后续增强单。

```mermaid
flowchart TD
    A[文件保护和稳定版本] --> B[进程崩溃恢复]
    A --> C[源码编辑与普通替换]
    C --> D[阅读与大纲]
    E[解析和本地资源策略] --> D
    E --> F[源码样式和图片插入]
    B --> G[Windows 个人日用验收]
    D --> G
    F --> G
    H[原生构建和安装回退] --> G
    I[多窗口和视图记忆] --> G
    G --> J[后续增强与 Linux x86-64]
```

## 3. Windows 首版范围

| 场景 | 0.2.0 必验 | 后续 |
| --- | --- | --- |
| 编辑和可靠性 | 单窗口单文档、多窗口、同文件去重、中文 IME、撤销重做、普通查找替换、手动保存、冲突与草稿恢复 | Tab、会话批量重开、自动写回、正则 |
| 阅读 | [模式规格](../specs/mkd-23-source-reading-modes.md) 定义双向切换、表格、任务列表、删除线、链接和本地图片。只读且可复制 | 分屏、增量富文本、完整 GFM、局部预览、LaTeX、Mermaid |
| 交互 | 紧凑布局、源码样式、明暗主题、排版偏好、标题跳转、写作辅助、截图粘贴、统计、位置记忆 | 语言高亮、自定义键位、最近文件、命令面板、工作区 |
| 资源与隐私 | 离线免账号，无默认遥测、上传或远程请求。脚本禁用，资源限额，链接须主动打开 | 不承诺云服务、插件、AI 或 HTML 执行 |
| 大文件 | 后台任务可取消，超预算提示并保留源码编辑和保存，验证字节保真 | 10 GiB 压测、GPU 与 SIMD 评审 |
| 平台 | Windows 11 x86-64 | Linux x86-64 在日用后推进，ARM64、macOS 后续 |

## 4. 个人日用验收

1. 在 Windows 实机安装候选包，记录版本与 SHA。用真实技术文档完成上表场景，验证未保存编辑在源码、阅读和重开过程中的正确状态。
2. 注入保存失败、外部替换和删除、编码拒绝、日志损坏与进程终止。验证无路径草稿与已有文件可选择恢复，双方版本可保留，诊断日志独立。
3. 内存限制 512 MiB 下完成 2 GiB 文件打开、滚动、跳转、查找、编辑、保存、重开与字节对照。按 ADR-0007 的候选值取实机基线，正式验收前冻结预算。
4. 逐项记录操作、预期、实际、阻断、修复与复验。数据错误或主链失败即不通过，证据不足保持待验。1.0.0 前另验连续日用 30 天、长稳与兼容、升级回退、文档反馈、许可和隐私。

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
| MD-Experience | 后续增量渲染、分屏、Tab 等体验能力，提前部分按第 1 节验收 |
| MD-Linux-x64 | Windows 日用后交付 Linux x86-64 |
| MD-MultiArch | 后续 Linux ARM64 |
| MD-Extended | macOS、SIMD/GPU/WYSIWYG/插件条件评审与后续 Agent Eval |

批次是范围导航，不表示同批次内所有任务都是首版门禁；特别是 MD-030 的自动实验运行器独立推进。首版边界以 MD-024/016 和实际硬依赖为准。

## 8. 历史与当前资料

* 当前 AutoResearch 专题：[Markdown · AutoResearch 自主性能实验专题](<https://linear.app/jamestam/document/markdown-autoresearch-%E8%87%AA%E4%B8%BB%E6%80%A7%E8%83%BD%E5%AE%9E%E9%AA%8C%E4%B8%93%E9%A2%98-2dab54b5c040>)，保留原始总体架构图并补充 Windows 优先执行规则。
* 历史图集：[核心图集与需求映射](<https://linear.app/jamestam/document/markdown-%E6%A0%B8%E5%BF%83%E5%9B%BE%E9%9B%86%E4%B8%8E%E9%9C%80%E6%B1%82%E6%98%A0%E5%B0%84-13d90647022a>)。
* 历史审查：[需求审查与补全记录 · 2026-12-06](<https://linear.app/jamestam/document/markdown-%E9%9C%80%E6%B1%82%E5%AE%A1%E6%9F%A5%E4%B8%8E%E8%A1%A5%E5%85%A8%E8%AE%B0%E5%BD%95-2026-12-06-df532c6189f8>)。

本次修改为需求与交付计划调整，不表示实现、性能或实际体验已经通过。保持原任务状态，不添加未经确认的负责人、截止日期或实测收益。

## 9. 需求映射（MD-001 至 MD-065）

补充需求的任务分工如下。MKD-65 至 MKD-68 为独立质量修复，不占用 MD 编号。

| 需求 | Jira | 交付内容 |
| --- | --- | --- |
| MD-054 | MKD-70 | Windows 无 GUI 实机基线 |
| MD-055 | MKD-71 | Windows 原生构建复现 |
| MD-056 | MKD-72 | 本地崩溃诊断 |
| MD-057 | MKD-69 | Windows 内存采集 |
| MD-058 | [MKD-73](https://hackers7corsair.atlassian.net/browse/MKD-73) | 极简 Windows 界面与弹出式导航 |
| MD-059 | [MKD-74](https://hackers7corsair.atlassian.net/browse/MKD-74) | Markdown 源码视觉增强与行号 |
| MD-060 | [MKD-75](https://hackers7corsair.atlassian.net/browse/MKD-75) | 智能写作辅助与编辑事务 |
| MD-061 | [MKD-76](https://hackers7corsair.atlassian.net/browse/MKD-76) | 截图粘贴、图片拖放与相对路径插入 |
| MD-062 | [MKD-77](https://hackers7corsair.atlassian.net/browse/MKD-77) | 可取消的文档统计面板 |
| MD-063 | [MKD-78](https://hackers7corsair.atlassian.net/browse/MKD-78) | 应用主题、排版设置与本地偏好 |
| MD-064 | [MKD-79](https://hackers7corsair.atlassian.net/browse/MKD-79) | 多窗口、文件身份去重与多文件拖放 |
| MD-065 | [MKD-80](https://hackers7corsair.atlassian.net/browse/MKD-80) | 按文件记忆光标、滚动和阅读模式 |

### 原始 MD-001 至 MD-053 映射

下列 Linear 链接和批次为迁移历史。当前版本和提前范围见第 1 至 4 节。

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
