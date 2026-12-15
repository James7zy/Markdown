# ADR-0001：核心引擎使用 C++23，CMake + Ninja，核心与测试零第三方依赖

> 2026-12-14 修订见 [ADR-0007](0007-windows-daily-scope.md)。核心与测试约束保留，扩展模块可经单独审查引入依赖。

- 状态：已接受（2026-12-06：语言由用户选定；首发 Windows x86-64 由用户指定；工具链由架构师裁定）
- 范围：M0 / M1 的文本缓冲区、harness、基准与单元测试
- 相关：[ADR-0002 平台与多架构分层](0002-platform-arch-layering.md)

## 背景

规划将 C++23 与 Rust 列为核心引擎候选，最终选型留到 M3 以实测决定。Experiment 001 要在同一语言、编译器与优化级别下比较 Rope 与 Piece Tree，因此 M0 / M1 必须先固定一种语言。用户要求**优先交付 Windows x86-64**。开发机是 Linux x86-64，现有 GCC 13、CMake 3.28、Ninja 1.11；未安装 Rust、Qt、MinGW-w64、Wine、GoogleTest、Google Benchmark、perf。

## 决策

1. 核心语言 C++23，构建系统 CMake + Ninja。
2. 工具链：
   - **Windows x86-64（首发目标）**：Linux 上用 MinGW-w64 GCC 13（posix 线程模型）交叉编译。与 host 同一 GCC 代际，Rope / Piece Tree 比较不混入编译器差异。MSVC / clang-cl 构建在真实 Windows 环境（GitHub Actions `windows-latest`）另行接入，作为兼容性门禁，不用于性能结论。
   - **Linux x86-64 host**：GCC 13，用于快速单元测试、差分正确性门禁和开发期基准。核心代码在 host 与 Windows 上编译同一份源文件。
3. Release 构建 `-O2`，不开 `-march=native`；目标 ISA 基线为 x86-64-v2，更高指令集只能经运行时分派使用（见 ADR-0002）。
4. 单元测试、harness、基准均不引入第三方库：自写最小断言 runner 接入 `ctest`；计时用 `std::chrono::steady_clock`；随机数用自写 splitmix64，不使用 `<random>` 的分布（其结果依赖标准库实现，不可跨编译器、跨平台复现）。

## 后果

- 正：无需额外依赖即可构建；样本与轨迹在 Linux、Windows 上逐字节一致；依赖面最小。
- Wine 只用于 Windows 构建的**功能冒烟**，Wine 下的耗时不是 Windows 性能证据。Windows 性能验收必须在真实 Windows x86-64 机器上按相同数据集、轨迹与计时口径运行；缺少时在 Linear 记为 `Verification Gap`。
- 缺少 Google Benchmark 的统计设施和 perf 的硬件计数器（cache miss），这些度量在 S-001 记为“未采集”。
- Rust 仍是 M3 候选；首版不引入 C++ / Rust 混合 ABI。

## 复议条件

需要 fuzz（libFuzzer 需 clang）、硬件计数器、GUI 框架或 MSVC 成为主工具链时，各自另立 ADR，不在本 ADR 内放宽。

> 2026-12-09 注：跟踪系统已从 Linear 迁到 Jira（项目 `MKD`），正文中的“Linear”按 Jira 理解，见 [ADR-0004](0004-first-release-requirements-and-acceptance.md)。
