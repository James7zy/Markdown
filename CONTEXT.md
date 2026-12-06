# CONTEXT — 当前状态

更新：2026-12-06

## 定位

自研面向超大文档的高性能原生 Markdown 编辑器（项目代号 `markdow`，仓库 `James7zy/Markdown`）。**产品首发 Windows x86-64**；Linux x86-64 为开发 host；Linux GUI、macOS、ARM64 后续以“加后端”方式融合（[ADR-0002](docs/adr/0002-platform-arch-layering.md)）。首版不做完整 WYSIWYG、知识库、同步、AI、插件生态。

## Linear

- 工作区与项目：待连接（Linear MCP 已在本工程注册，等待用户授权）。连接后由架构师建立项目 `Markdow` 并按下表创建 issue，再回填编号。
- Linear 是 backlog 与进度的唯一来源；本表只是同步前的架构师提案。

## 里程碑

```mermaid
flowchart LR
    M0["M0 命令行大文件核心<br/>Windows x86-64 + Linux host"] --> M1["M1 可编辑文档"]
    M1 --> M2["M2 Windows 最小界面"]
    M2 --> M3["M3 选栈复核与多架构融合<br/>Linux GUI / ARM64 / macOS"]
```

| 里程碑 | 交付 | 退出条件 |
|---|---|---|
| M0 | 无 GUI 的大文件核心：Experiment 001（缓冲区选型）、首个源码窗口、后台稀疏行索引、按行跳转 | Windows x86-64 与 Linux 上门禁全绿；Experiment 001 有保留结论 |
| M1 | 选定缓冲区的局部插删、撤销；跨分块 UTF-8、CRLF、超长单行、EOF 定位 | 差分门禁与故障注入自检通过；真实 Windows 机器复测 |
| M2 | Windows 窗口：纯文本首屏、视口滚动、选区光标、中文输入法；再逐块富文本 | GUI 框架 ADR；输入与滚动延迟实测 |
| M3 | C++23 vs Rust 同算法复核；Linux GUI、ARM64（NEON）、macOS 后端接入 | 各目标独立基线；核心源码零修改接入新后端 |

## 架构师提案的切片（待同步 Linear）

| 编号 | 标签 | 里程碑 | 标题 | 依赖 |
|---|---|---|---|---|
| S-001 | Feature | M0 | Experiment 001 harness：TextBuffer 接口、平坦参考实现、确定性数据集与轨迹、差分正确性门禁与故障注入自检、基准 runner、host 噪声基线 | — |
| S-002 | Feature | M0 | Windows x86-64 工具链与门禁：MinGW-w64 交叉构建、Wine 冒烟、`platform/win32` 后端（读文件、计时、峰值内存） | S-001；需用户安装 MinGW-w64 与 Wine |
| S-003 | Experiment | M0 | Piece Tree 候选实现与基准 | S-001 |
| S-004 | Experiment | M0 | Rope 候选实现与基准 | S-001 |
| S-005 | Experiment | M0 | Experiment 001 裁定：留出轨迹复核、1 GiB 压测、保留候选写入 ADR | S-003、S-004 |
| S-006 | Verification Gap | M0 | 在真实 Windows x86-64 机器上重放 Experiment 001 | S-002、S-005；需 Windows 机器 |
| S-007 | Feature | M0 | 打开大文件到首个源码窗口、后台可取消稀疏行索引、按行跳转 | S-005 |
| S-008 | Feature | M3 | ARM64 后端接入与 NEON 内核（scalar 差分） | M2 |
| Q-001 | Quality | M0 | 故障自检同时断言退出码为 1（目前只匹配 `FAIL` 文本）——S-001 关卡② F5 | — |
| Q-002 | Quality | M0 | `--fault` 未触发时报告“故障未生效”；拒绝未知参数；`stoull` 错误返回 2 而非 134——F6 | — |
| Q-003 | Quality | M0 | 轨迹语义校验：必须以 Checkpoint + UndoAll 结尾、非空；按最小操作长度约束 `reserve`——F7 | — |
| Q-004 | Quality | M0 | results 行：编译器名按实际识别、flags 含 `-std=c++23`、记录冷缓存方法、脏检查覆盖 `scripts/` 与环境覆盖——F8 | S-002 前 |

## 当前切片

S-001 已合入 `develop`（报告：[docs/reports/s001-buffer-harness.md](docs/reports/s001-buffer-harness.md)）。下一切片按 Linear 排序：S-002（需要先安装 MinGW-w64 与 Wine）或 S-003 / S-004。环境：开发机 Linux x86-64，GCC 13.3、CMake 3.28、Ninja 1.11；MinGW-w64 与 Wine 未安装。

## 关键决策

- [ADR-0001](docs/adr/0001-core-cpp23-zero-deps.md)：C++23、CMake + Ninja、MinGW-w64 交叉编译 Windows、零第三方依赖。
- [ADR-0002](docs/adr/0002-platform-arch-layering.md)：L2/L3 OS 与 ISA 中立；平台与架构差异只进后端目录。
