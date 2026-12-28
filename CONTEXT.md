# CONTEXT — 当前状态

更新：2026-12-28

## 定位

自研面向超大文档的高性能原生 Markdown 编辑器（项目代号 `markdow`，仓库 `James7zy/Markdown`）。**产品首发 Windows 11 x86-64**，用于本人日常编辑和预览 Markdown；随后交付 Linux x86-64；Linux ARM64、macOS 后续以“加后端”方式融合（[ADR-0002](docs/adr/0002-platform-arch-layering.md)）。首版不做完整 WYSIWYG、知识库、同步、AI、插件生态。

## Jira

- 站点 `hackers7corsair.atlassian.net`，项目 **`MKD`（Markdown）**。Jira 是 backlog 与进度的唯一来源；2026-12-09 起不再使用 Linear。
- 里程碑 M0–M7 对应 Epic MKD-1 至 MKD-8；需求 MD-001 至 MD-053 对应 Task MKD-12 至 MKD-64，标题以 `MD-xxx` 开头，标签 `Linear-H-xxx` 保留迁移前的编号。
- 当前执行计划（平台顺序、首版范围、65 项需求映射）：仓库快照 [docs/plans/execution-plan-windows-first.md](docs/plans/execution-plan-windows-first.md)，Jira 中为 MKD-10。
- 2026-12-13 已按 `develop@519e222` 核对并同步 23 项，回读验证通过，详见 [Jira 同步报告](docs/reports/2026-12-13-jira-sync.md)。MKD-37/41/61/62/63 与三份文档入口已按 ADR-0004 关闭；5 个已开始的 Epic 改为进行中。
- **实现切片合入不等于能力关闭**：MKD-50、MKD-52、MKD-56 恢复进行中，分别保留完整源码编辑验收、Windows GUI 实机证据、可读快照与底层文件视图版本的关闭条件。下表“已合入”仅描述切片交付。
- MKD-23（MD-044）明确为**源码模式与阅读模式切换**：源码可编辑、阅读展示排版且正文只读，共用未保存文档与撤销历史；验收见 [模式规格](docs/specs/mkd-23-source-reading-modes.md)。Windows 窗口已能用 Ctrl+/ 切到只读阅读视图，含行内样式、段间距、缩进和表格对齐，Ctrl+单击或回车可打开网页、文内锚点和目录内的 Markdown 文档；已保存文档中的本地 PNG/JPEG 画在图片下方的预留行上。

## 2026-12-14 个人日用范围冻结

[同步核对报告](docs/reports/2026-12-14-daily-scope-sync.md) 记录 80 张工单回读、13 个版本和依赖检查。

- 按 [ADR-0007](docs/adr/0007-windows-daily-scope.md) 和 [执行计划](docs/plans/execution-plan-windows-first.md) 推进 0.1.1 至 0.1.14，每版打 Windows 包并记录实机反馈。0.2.0 由 MKD-49 验收，0.3.x 做后续增强，1.0.0 另验公开发布条件。只允许数据安全缺陷、严重性能问题和日用阻断进入冻结范围。
- MD-054 至 057 分别对应 MKD-70、71、72、69。MD-058 至 065 对应 MKD-73 至 80，涵盖紧凑 UI、源码样式、写作辅助、图片插入、统计、偏好、多窗口、位置记忆。先交付普通替换、基础大纲和语法子集，后续增强的整票依赖不阻塞首版。
- 当前为 [0.1.6 紧凑窗口内测](docs/reports/mkd-46-beta-016.md)。本地 dist 提供安装版、便携版和校验清单，详见[试用与回退](docs/devlog/mkd-46-beta-016.md)，保留 0.1.5 供回退。菜单栏默认收起，提供状态栏入口、右键菜单、Ctrl+Shift+O 大纲和跟随系统的明暗主题。Ctrl+/ 切换只读阅读模式，支持排版、链接、相对文档和本地图片。支持普通单行查找与替换、取消、一次撤销、手动保存原件、冲突提示、本地草稿恢复和诊断。Windows 11 实机和五秒恢复目标待验。

## 北极星

**离“能在 Windows 上编辑自己的 Markdown”还有多远。**性能工作只保留两类：一是数据结构选型必需的，二是守住“打开超过内存的文件”这条底线的。其余性能基础设施（MD-030、031、032、034、036、038）推迟到 MD-016 日用验收之后；在此之前用 `scripts/benchmark.sh` 与 `research/results.tsv` 的人工流程。

## 切片与需求对应

切片以 Jira 单号为准，不再单独编 S 号（[ADR-0004](docs/adr/0004-first-release-requirements-and-acceptance.md)）。分支命名 `feature/mkd-<单号>-<名称>`。

| 顺序 | 切片 | Jira | 状态 |
|---|---|---|---|
| — | S-001（历史名称）实验台：TextBuffer 接口、平坦参考实现、确定性数据集与轨迹、差分门禁与故障注入、基准 runner、host 噪声基线 | MKD-63 MD-002、MKD-62 MD-003、MKD-61 MD-004（Linux host） | 已合入 `develop`，报告 [docs/reports/s001-buffer-harness.md](docs/reports/s001-buffer-harness.md) |
| 1 | **MD-001 收口**：`ByteSource`、按需读取、posix 字节源、`doc-1g`、绝对内存预算；F5 故障自检断言退出码、F6 `--fault` 未生效时报错、F7 轨迹语义校验 | MKD-64 MD-001；MKD-65 F5、MKD-66 F6、MKD-67 F7 | 已合入 `develop`，报告 [docs/reports/mkd-64-byte-source.md](docs/reports/mkd-64-byte-source.md)；后续 [文本输入与范围副本](docs/reports/mkd-64-text-input.md) 已补齐 BOM、疑似二进制与只读合同 |
| 2a | F8 结果行字段补全：带校验的结果行、Windows 内存预留列、表头守卫 | MKD-68 F8 | 已合入 `develop`，报告 [docs/reports/mkd-68-results-row.md](docs/reports/mkd-68-results-row.md) |
| 2b | Windows 工具链：MinGW-w64 交叉构建、Wine 冒烟、win32 字节源、PeakWorkingSetSize / PrivateUsage 采集 | MKD-47 MD-018；MKD-69 MD-057 | 已合入 `develop`，报告 [docs/reports/mkd-47-windows-toolchain.md](docs/reports/mkd-47-windows-toolchain.md)；MKD-47 剩远端 CI |
| 3 | Piece Tree 候选 | MKD-59 MD-006 | 已合入 `develop`，报告 [docs/reports/mkd-59-piece-tree.md](docs/reports/mkd-59-piece-tree.md)；doc-1g 峰值约 6.3 MiB；读失败上报归 MD-021 |
| 4 | 选型裁定：Piece Tree 对 FlatBuffer、留出复核、`doc-1g` 内存门禁 | MKD-58 MD-007 | 已合入 `develop`，[ADR-0006](docs/adr/0006-first-release-buffer-piece-tree.md) 采纳 Piece Tree，报告 [docs/reports/mkd-58-selection.md](docs/reports/mkd-58-selection.md) |
| 5 | 首版 GUI 路径：5a redo（MKD-56）→ 5b 中立编辑器核心（MKD-50 第 1 部分）→ 5c Win32 外壳与保存（MKD-52、MKD-27、MKD-50、MKD-44 部分）→ 打包（MKD-46） | MD-009、MD-013、MD-015、MD-021、MD-039、MD-019 | 5a 已合入 `develop`（报告 [docs/reports/mkd-56-redo.md](docs/reports/mkd-56-redo.md)）；5b 已合入（报告 [docs/reports/mkd-50-editor-core.md](docs/reports/mkd-50-editor-core.md)）；5c 已合入：原子保存（报告 [docs/reports/mkd-44-save.md](docs/reports/mkd-44-save.md)）与 Win32 外壳（报告 [docs/reports/mkd-52-win32-shell.md](docs/reports/mkd-52-win32-shell.md)）；打包已合入（报告 [docs/reports/mkd-46-windows-package.md](docs/reports/mkd-46-windows-package.md)）：首个 Windows 内测包 0.1.0 交付用户实机验证 |
| 6 | 文件身份与条件保存 | MKD-44、MKD-55 | 平台层已合入，见 [验收报告](docs/reports/mkd-44-file-version.md)，窗口接入见第 9 项 |
| 7 | 保存时源读取失败保护 | MKD-55、MKD-50 | 已合入，见 [验收报告](docs/reports/mkd-55-read-exact.md) |
| 8 | 外部改写后的稳定底本 | MKD-44、MKD-55 | 已合入，见 [验收报告](docs/reports/mkd-44-stable-document-source.md) |
| 9 | 窗口保存保护与冲突处理 | MKD-55、MKD-44、MKD-50 | 已合入，见 [验收报告](docs/reports/mkd-55-window-conflicts.md) |
| 10 | 0.1.1 源码内测、UTF-8 文件头保护与验收矩阵 | MKD-46、MKD-16、MKD-13 | [交付报告](docs/reports/mkd-46-beta-011.md) 和 [试用步骤](docs/devlog/mkd-46-beta-011.md)，Windows 实机待验 |
| 11 | 文档切换与编辑历史容量 | MKD-38 | [验收报告](docs/reports/mkd-38-history-release.md)，活跃快照和实机预算待验 |
| 12 | 有界字节快照 | MKD-56、MKD-38 | [验收报告](docs/reports/mkd-56-snapshot-bytes.md)，编辑器版本校验见第 13 项 |
| 13 | 版本与过期结果拒收 | MKD-56、MKD-38 | [验收报告](docs/reports/mkd-56-editor-snapshot.md)，后台任务调用和实机复核待验 |
| 14 | 并行单测临时文件隔离 | MKD-81 | [质量报告](docs/reports/mkd-81-unit-isolation.md)，两平台回归通过 |
| 15 | 草稿底本、增量与重放 | MKD-17 | [验收报告](docs/reports/mkd-17-recovery-journal.md)，文件见第 16 项，窗口见第 19 项 |
| 16 | Windows 本地草稿文件与进程间隔离 | MKD-17 | [验收报告](docs/reports/mkd-17-recovery-store.md)，Wine 进程终止已验，窗口见第 19 项，实机待验 |
| 17 | 可编辑的未保存恢复副本 | MKD-17 | [验收报告](docs/reports/mkd-17-recovered-copy.md)，核心已支持，用户确认见第 19 项 |
| 18 | Windows 已认领草稿稳定读取 | MKD-17 | [验收报告](docs/reports/mkd-17-draft-source.md)，窗口见第 19 项，实机待验 |
| 19 | Windows 编辑写入及重启恢复 | MKD-17 | [验收报告](docs/reports/mkd-17-window-recovery.md)与[中断抽测](docs/reports/mkd-17-preview-interruptions.md)，五秒目标和实机待验 |
| 20 | 草稿会话不可复制 | MKD-82 | [验收报告](docs/reports/mkd-82-draft-ownership.md)，可移动句柄和最后读者已复验 |
| 21 | Windows 本地崩溃诊断 | MKD-72 | [验收报告](docs/reports/mkd-72-local-crash-log.md)，按进程记录四个字段，独立于草稿 |
| 22 | Windows 0.1.2 内测与未完成更新提示 | MKD-46、MKD-17 | [交付报告](docs/reports/mkd-46-beta-012.md) 与[试用说明](docs/devlog/mkd-46-beta-012.md)，实机待验 |
| 23 | 单文档后台任务与取消 | MKD-39 | [调度验收](docs/reports/mkd-39-document-tasks.md) 与[用法](docs/devlog/mkd-39-document-tasks.md)，查找窗口见第 25 项 |
| 24 | 可取消的双向普通查找 | MKD-55 | [验收](docs/reports/mkd-55-literal-search.md) 与[接口](docs/devlog/mkd-55-literal-search.md)，查找窗口见第 25 项 |
| 25 | Windows 后台查找与输入保护 | MKD-50、MKD-55 | [验收](docs/reports/mkd-50-background-find.md) 与[预览试用](docs/devlog/mkd-50-background-find.md)，原生 Windows 待验 |
| 26 | 候选文档后台打开、校验与稀疏索引 | MKD-57 | [验收](docs/reports/mkd-57-document-open.md) 与[调用](docs/devlog/mkd-57-document-open.md) |
| 27 | Windows 大文件只读首段、取消与全文接管 | MKD-57、MKD-50、MKD-39、MKD-17 | [验收](docs/reports/mkd-57-window-open.md) 与[试用](docs/devlog/mkd-57-window-open.md)，原生 Windows 待验 |
| 28 | 可取消的普通替换及一次撤销 | MKD-55、MKD-50 | [内核验收](docs/reports/mkd-55-replace.md) 与[调用](docs/devlog/mkd-55-replace.md)，窗口见第 29 项 |
| 29 | Windows 普通替换和 Unicode 条件保护 | MKD-50、MKD-55、MKD-17 | [验收](docs/reports/mkd-50-replace.md) 与[试用](docs/devlog/mkd-50-replace.md)，Windows 实机待验 |
| 30 | Windows 0.1.3 查找、普通替换与后台打开内测 | MKD-46 | [交付报告](docs/reports/mkd-46-beta-013.md) 与[使用及回退](docs/devlog/mkd-46-beta-013.md) |
| 31 | Markdown 全量解析及原文位置 | MKD-54、MKD-18 | [验收报告](docs/reports/mkd-54-parser.md) 与[使用说明](docs/devlog/mkd-54-parser.md)，阅读窗口另验 |
| 32 | Markdown 链接和图片策略 | MKD-15 | [验收报告](docs/reports/mkd-15-resources.md) 与[能力表](docs/devlog/mkd-15-resources.md)，实际文件和解码另验 |
| 33 | 文档目录内读取实际文件 | MKD-15 | [验收报告](docs/reports/mkd-15-files.md) 与[接口说明](docs/devlog/mkd-15-files.md)，NTFS 实机待验 |
| 34 | PNG 与 JPEG 本地图片像素 | MKD-15 | [验收报告](docs/reports/mkd-15-images.md) 与[解码说明](docs/devlog/mkd-15-images.md)，阅读窗口另验 |
| 35 | Windows 0.1.4 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-014.md) 与[试用及回退](docs/devlog/mkd-46-beta-014.md)，源码窗口，实机待验 |
| 36 | 阅读正文与样式位置 | MKD-23 | [验收报告](docs/reports/mkd-23-reading-text.md) 与[正文样例](docs/devlog/mkd-23-reading-text.md)，已接入窗口 |
| 37 | 窗口切换源码与只读阅读 | MKD-23 | [验收报告](docs/reports/mkd-23-reading-window.md) 与[用法与原理](docs/devlog/mkd-23-reading-window.md)，Windows 实机待验 |
| 38 | 阅读视图的段落、缩进和表格 | MKD-23 | [验收报告](docs/reports/mkd-23-reading-blocks.md) 与[用法与原理](docs/devlog/mkd-23-reading-blocks.md)，精确排版待实机 |
| 39 | 阅读视图的网页与锚点链接 | MKD-23 | [验收报告](docs/reports/mkd-23-reading-links.md) 与[用法与原理](docs/devlog/mkd-23-reading-links.md)，浏览器启动待实机 |
| 40 | 从阅读视图打开目录内文档 | MKD-23 | [验收报告](docs/reports/mkd-23-reading-documents.md) 与[用法与原理](docs/devlog/mkd-23-reading-documents.md)，NTFS 链接待实机 |
| 41 | 阅读视图中的本地图片 | MKD-23 | [验收报告](docs/reports/mkd-23-reading-images.md) 与[用法与原理](docs/devlog/mkd-23-reading-images.md)，高 DPI 与精确排版待实机 |
| 42 | Windows 0.1.5 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-015.md) 与[试用及回退](docs/devlog/mkd-46-beta-015.md)，阅读模式，实机待验 |
| 43 | GUI 门禁按检出隔离 Wine 前缀 | MKD-84 | [质量报告](docs/reports/mkd-84-gui-wineprefix.md)，两检出并行运行均通过 |
| 44 | 紧凑状态栏：模式标记与位置入口 | MKD-73 | [验收报告](docs/reports/mkd-73-status-bar.md) 与[用法与原理](docs/devlog/mkd-73-status-bar.md)，弹出菜单与高 DPI 待实机 |
| 45 | 收起菜单栏与右键常用操作 | MKD-73 | [验收报告](docs/reports/mkd-73-menu-bar.md) 与[用法与原理](docs/devlog/mkd-73-menu-bar.md)，真实弹出待实机 |
| 46 | 弹出式大纲与标题跳转 | MKD-73 | [验收报告](docs/reports/mkd-73-outline.md) 与[用法与原理](docs/devlog/mkd-73-outline.md)，对话框外观待实机 |
| 47 | 跟随系统的明暗主题与 DPI 检查 | MKD-73 | [验收报告](docs/reports/mkd-73-theme-dpi.md) 与[用法与原理](docs/devlog/mkd-73-theme-dpi.md)，标题栏、滚动条与真实缩放待实机 |
| 48 | Windows 0.1.6 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-016.md) 与[试用及回退](docs/devlog/mkd-46-beta-016.md)，紧凑窗口，实机待验 |
| 49 | 源码样式区间 | MKD-74 | [验收报告](docs/reports/mkd-74-source-runs.md)，中立函数，由 74b 使用 |
| 50 | 源码窗口着色 | MKD-74 | [验收报告](docs/reports/mkd-74-source-colours.md)，后台解析，编辑时平移颜色，实机待验 |
| 51 | 行号与开关 | MKD-74 | [验收报告](docs/reports/mkd-74-line-numbers.md)，默认显示，视图菜单可关，实机待验 |
| 52 | 主题选择、设置保存与恢复默认 | MKD-78 | [验收报告](docs/reports/mkd-78-settings.md)，实机待验 |
| 53 | 行距与阅读区最大宽度 | MKD-78 | [验收报告](docs/reports/mkd-78-spacing-width.md)，实机待验 |
| 54 | 源码字体与阅读字体 | MKD-78 | [验收报告](docs/reports/mkd-78-fonts.md)，实机待验 |
| 55 | 窗口大小与位置 | MKD-78 | [验收报告](docs/reports/mkd-78-window.md)，实机待验 |
| 56 | 回车延续列表与引用 | MKD-75 | [验收报告](docs/reports/mkd-75-lists.md)，实机待验 |
| 57 | Tab 缩进，撤销恢复选区 | MKD-75 | [验收报告](docs/reports/mkd-75-indent.md)，实机待验 |
| 58 | 括号与引号配对 | MKD-75 | [验收报告](docs/reports/mkd-75-pairs.md)，实机待验 |
| 59 | 插入代码块 | MKD-75 | [验收报告](docs/reports/mkd-75-code-block.md)，实机待验 |
| 60 | 粘贴截图 | MKD-76 | [验收报告](docs/reports/mkd-76-image-paste.md)，实机待验 |
| 61 | 图片文件拖放与粘贴 | MKD-76 | [验收报告](docs/reports/mkd-76-image-drop.md)，实机待验 |
| 62 | 0.1.7 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-017.md)，实机待验 |
| 63 | 同一文件只开一次 | MKD-79 | [验收报告](docs/reports/mkd-79-open-once.md)，实机待验 |
| 64 | 新建、打开与链接不替换当前文档 | MKD-79 | [验收报告](docs/reports/mkd-79-new-windows.md)，实机待验 |
| 65 | 一次打开多份文档，另存为不覆盖别的窗口 | MKD-79 | [验收报告](docs/reports/mkd-79-many-files.md)，实机待验 |
| 66 | 回到上次的光标与滚动位置 | MKD-80 | [验收报告](docs/reports/mkd-80-places.md)，实机待验 |
| 67 | 回到上次的阅读模式与其中的位置 | MKD-80 | [验收报告](docs/reports/mkd-80-reading.md)，实机待验 |
| 68 | 文档统计 | MKD-77 | [验收报告](docs/reports/mkd-77-statistics.md)，实机待验 |
| 69 | 0.1.8 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-018.md)，实机待验 |
| 70 | Windows 11 虚拟机门禁，首批原生缺陷：中文行高与翻页、损坏的 PNG | MKD-86、87、85 | [验收报告](docs/reports/mkd-86-vm-acceptance.md)，虚拟机已验 |
| 71 | 虚拟机逐项试用，修复表格列对齐、输入法位置、字体对话框、深色启动闪白 | MKD-88、89 | [验收报告](docs/reports/mkd-88-native-trial.md)，虚拟机已验 |
| 72 | 0.1.9 内测包：带上虚拟机中发现的全部修复 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-019.md)，虚拟机已验 |
| 73 | 多窗口启动路径的 35 个场景在虚拟机门禁中运行 | MKD-91 | [验收报告](docs/reports/mkd-91-native-starts.md)，虚拟机已验 |
| 74 | 位置、统计、草稿恢复与异常记录的 111 个场景在虚拟机门禁中运行 | MKD-91 | [验收报告](docs/reports/mkd-91-native-restarts.md)，虚拟机已验 |
| 75 | 超长行中候选窗仍在光标所在行 | MKD-90 | [验收报告](docs/reports/mkd-90-long-line-ime.md)，虚拟机已验 |
| 76 | 光标、删除按字形簇；真实 DirectWrite 上光标与单击往返对应 | MKD-27 | [验收报告](docs/reports/mkd-27-graphemes.md)，虚拟机已验，微软拼音待实机 |
| 77 | 512 MiB 内存上限下编辑 2 GiB 文件，逐字节核对 | MKD-50 | [验收报告](docs/reports/mkd-50-large-file-limit.md)，虚拟机通过，峰值 17 MiB |
| 78 | 很大的文档首次编辑时，草稿底本在后台写出 | MKD-92 第 1 片 | [验收报告](docs/reports/mkd-92-background-draft.md)，虚拟机通过 |
| 79 | 保存很大的文档时显示进度并可取消 | MKD-92 第 2 片 | [验收报告](docs/reports/mkd-92-save-progress.md)，虚拟机通过 |
| 80 | 0.1.10 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-0110.md)，虚拟机已验安装、升级与卸载 |
| 81 | 原件改名或移动后跟随，切回窗口的提示不再丢键盘 | MKD-44 | [报告](docs/reports/mkd-44-follow-rename.md)，虚拟机已验 |
| 82 | 日用验收前的虚拟机证据：性能参考值、强制结束、磁盘写满 | MKD-49 | [报告](docs/reports/mkd-49-vm-evidence.md) |
| 83 | 0.1.11 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-0111.md)，虚拟机已验安装、升级与卸载 |
| 84 | 连续输入与连续删除合为一步撤销 | MKD-56 | [报告](docs/reports/mkd-56-undo-steps.md)，虚拟机已验 |
| 85 | 关闭自动换行时画面跟随光标横向移动 | MKD-52 | [报告](docs/reports/mkd-52-sideways.md)，虚拟机已验 |
| 86 | 折行文本中的上下键与行尾单击 | MKD-52 | [报告](docs/reports/mkd-52-wrapped-rows.md)，虚拟机已验 |
| 87 | 0.1.12 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-0112.md)，虚拟机已验安装、升级与卸载 |
| 88 | 双击后按词拖选，拖入图片后的列位置 | MKD-52 | [报告](docs/reports/mkd-52-word-drag.md)，虚拟机已验 |
| 89 | 三击选中整行，拖动中途内容改变时停止 | MKD-52 | [报告](docs/reports/mkd-52-triple-click.md)，虚拟机已验 |
| 90 | 保存保留原件的权限、属性与数据流，没有写入权限时拒绝 | MKD-44 | [报告](docs/reports/mkd-44-keep-metadata.md)，虚拟机已验 |
| 91 | 0.1.13 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-0113.md)，虚拟机已验安装、升级与卸载 |
| 92 | 保存途中强制结束，以及各种编码与换行的逐字节对照（只加检查） | MKD-17、MKD-16、MKD-86 | [验收报告](docs/reports/mkd-17-killed-saves.md)，虚拟机已验，未发现产品缺陷 |
| 93 | 虚拟机门禁等到没人使用时才开始 | MKD-86 | [验收报告](docs/reports/mkd-86-quiet-vm.md)，虚拟机已验 |
| 94 | 向后查找跳到读块中最少见的字节 | MKD-83 | [验收报告](docs/reports/mkd-83-rarest-byte.md)，[实验 004](research/experiments/004/README.md)，虚拟机已验功能 |
| 95 | 在写满的 NTFS 小磁盘上检查保存、图片、草稿与临时文件（只加工具） | MKD-49 | [验收报告](docs/reports/mkd-49-full-disk.md)，虚拟机已验，未发现产品缺陷 |
| 96 | 拖选途中失去鼠标时结束，大文档保存后接着拖选 | MKD-52 | [验收报告](docs/reports/mkd-52-lost-capture.md)，虚拟机已验 |
| 97 | 附加数据很大时保存有进度，可取消 | MKD-44 | [验收报告](docs/reports/mkd-44-extra-data-progress.md)，虚拟机已验 |
| 98 | 三击只认双击过的那一行；补保存的自动检查 | MKD-52 | [验收报告](docs/reports/mkd-52-third-click.md)，虚拟机已验 |
| 99 | 0.1.14 内测包 | MKD-46 | [验收报告](docs/reports/mkd-46-beta-0114.md)，虚拟机已验安装、升级与卸载 |
| MD-016 前 | Windows 实机无 GUI 基线；Windows 原生构建复现 → 打包验收 | MKD-70 MD-054；MKD-71 MD-055 → MKD-46 MD-019 | 基线与原生构建待开始，打包已实现、待实机 |
| 条件 | Rope 候选 | MKD-60 MD-005 | 不启动（ADR-0006），仅在复核条件触发时重议 |

首版另有 MKD-72 MD-056 本地崩溃日志（从 MD-053 拆出）。

## 当前切片

已完成切片的提交与证据见上表各行的报告，此处只记现状与下一步。

- **现状**：0.1.14（70e5dce）已打包到本地 `dist/`，在 0.1.13 之上修复拖选途中失去鼠标、第三下单击与取消保存被忽略，附加数据很大时保存有进度，多数查找更快；已在虚拟机中升级、使用并卸载。0.1.13 留作回退；0.1.12 及更早的版本保存时会丢失文件权限，不要再用。
- **虚拟机验收**：SSH 主机 `D` 上的 Windows 11 虚拟机是合入代码的必需门禁（[规则](docs/loop/README.md#必需门禁)）。试用说明第 13–31 项已在其中逐项试过（[记录](docs/reports/mkd-88-native-trial.md#试用记录)）。 脚本先等屏幕静止 10 分钟再开始（[MKD-86](docs/reports/mkd-86-quiet-vm.md)）；运行时不能有人同时使用虚拟机，否则键入会落进测试窗口并造成失败（[实例](docs/reports/mkd-17-killed-saves.md#过程中的两件事)）。
- **等待**：虚拟机做不到、须在实机确认的只剩：150% 与 200% 缩放下菜单、对话框与候选窗口的外观（正文的光标与点击定位[已验证](docs/reports/mkd-27-graphemes.md#其他缩放比例2026-12-28-补测程序为-631d13a只测量)）、不同缩放比例的多显示器、微软拼音、浏览器与 Office 图片、注销与关机、OneDrive 目录，以及只给“更改”权限的共享、两人轮流保存与 EFS 加密文件（MKD-44）。
- **下一步**：按[路线图](docs/plans/execution-plan-windows-first.md)做原生构建（MKD-71）、性能基线（MKD-70，物理机）与可靠性复验（MKD-27、52）。
- **未结跟进**：MKD-83 已采用新的跳法，但以空格开头、忽略大小写地查找大量缩进的文本会慢 30% 至 43%（[代价](docs/reports/mkd-83-rarest-byte.md#已知的代价)），是否为此再做实验等用户决定；文档在 U 盘上时不能用图片（ADR-0014 的范围），是否放开等用户决定；MKD-47 远端 Windows CI；MKD-70 / MKD-71 实机基线与原生构建。 不区分大小写查找 1 GiB 末尾需 2.4 秒，超过候选目标 1 秒，MKD-83 没有改善全字母的查询（[证据](docs/reports/mkd-49-vm-evidence.md)）。
- **门禁**：按 [Loop 必需门禁](docs/loop/README.md#必需门禁)。
- **环境**：开发机 Linux x86-64（Ubuntu 24.04），GCC 13.3、CMake 3.28、Ninja 1.11；MinGW-w64 GCC 13、Wine 9.0、Xvfb、NSIS 3.09 以 `apt-get download` 解包在 `~/.local/opt/markdow-toolchain`（未系统安装）。

## 关键决策
- [ADR-0014](docs/adr/0014-markdown-resources.md) 约束链接激活、本地图片来源和逐图预算。
- [ADR-0013](docs/adr/0013-markdown-source-spans.md) 以有预算的先序节点和 UTF-8 原文范围共享 Markdown 结构。
- [ADR-0012](docs/adr/0012-replace-transaction.md) 在快照上准备全部替换并一次接管对应片段。
- [ADR-0011](docs/adr/0011-background-open.md) 分离只读首段与完整候选的接管。
- [ADR-0010](docs/adr/0010-document-tasks.md) 确定编辑线程、后台读者与发布时机。
- [ADR-0009](docs/adr/0009-local-recovery-journal.md) 采用独立底本与增量记录，手动保存原件。

- [ADR-0008](docs/adr/0008-stable-document-source.md) 保护编辑会话原文，大文件将底本放入临时目录。
- [ADR-0007](docs/adr/0007-windows-daily-scope.md)：0.2.0 范围与日用证据，核心和测试保持零第三方依赖，扩展模块可经独立审查引入依赖。
- [ADR-0001](docs/adr/0001-core-cpp23-zero-deps.md)：C++23、CMake + Ninja、MinGW-w64 交叉编译 Windows、核心和测试零第三方依赖。
- [ADR-0002](docs/adr/0002-platform-arch-layering.md)：L2/L3 OS 与 ISA 中立；平台与架构差异只进后端目录。
- [ADR-0003](docs/adr/0003-byte-source-and-absolute-memory-budget.md)：`ByteSource` 按需读取；与文件大小无关的 64 MiB 内存上限；只做 Piece Tree，Rope 作为备选；选型只在 Linux host 上测。
- [ADR-0004](docs/adr/0004-first-release-requirements-and-acceptance.md)：首版需求补全与验收口径；北极星进 GUI 验收（Job Object 512 MiB 打开 2 GiB）；首版性能目标值（未实测，基线后冻结）；结单与拆单；切片改用 Jira 单号。
- [ADR-0005](docs/adr/0005-gui-win32-direct2d.md)：首版 GUI 用 Win32 + Direct2D/DirectWrite、IMM32 输入法；编辑逻辑在中立的 `src/editor/`，Win32 外壳在 `src/app/win32/`；Wine + Xvfb `--self-test` 冒烟；NSIS 按用户安装。
- [ADR-0006](docs/adr/0006-first-release-buffer-piece-tree.md)：首版 Buffer 用 Piece Tree（留出种子 9001 复核 R1–R5 全过）；FlatBuffer 只作差分参考；Rope 不启动。
