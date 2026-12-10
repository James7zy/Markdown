# ADR-0002：平台与多架构分层——Windows x86-64 首发，后续架构以“加后端”方式融合

- 状态：已接受（2026-12-06，架构师裁定；首发平台由用户指定）
- 相关：[ADR-0001](0001-core-cpp23-zero-deps.md)

## 背景

用户要求优先开发 Windows x86-64 版本，同时为后期 Linux、macOS 与 ARM64（以及未来 RISC-V）的融合预留设计。若首发代码直接调用 Win32 API 或依赖 x86 指令，后续移植就会变成重写。参照 Alacritty / Zed 的做法：核心与平台分离，平台相关代码收敛到少量窄接口。

## 决策

### 1. 三个正交维度、四层

```mermaid
flowchart TD
    APP["L4 应用层<br/>窗口、输入法、渲染（M2 起）"] --> MD["L3 Markdown 引擎<br/>块解析、增量重算"]
    MD --> CORE["L2 核心<br/>文本缓冲区、行索引、撤销、搜索"]
    CORE --> PAL["L1 平台抽象（OS 维度）<br/>文件映射/分块读、计时、内存统计、线程"]
    CORE --> ARCH["L1 架构内核（ISA 维度）<br/>换行扫描、UTF-8 校验、查找"]
    PAL --> WIN["platform/win32 ✅ 首发"]
    PAL --> POSIX["platform/posix（Linux host 已用；macOS 后续）"]
    ARCH --> SCALAR["arch/scalar ✅ 参考实现，所有平台必备"]
    ARCH --> X86["arch/x86_64（SSE2 基线 / AVX2 运行时分派）"]
    ARCH --> ARM["arch/arm64（NEON）后续"]
```

- **L2 / L3 是 OS 中立、ISA 中立的纯 C++23**：不得包含 `<windows.h>`、`<unistd.h>`、`<immintrin.h>`、`<arm_neon.h>` 或任何平台宏分支。它们只通过 L1 的窄接口取得文件字节、时间与内存统计。
- **平台差异只进 `src/platform/<os>/`**，接口声明在 `src/platform/platform.hpp`。首发实现 `win32`；Linux host 构建所需的 `posix` 同时维护（开发与 CI 依赖它），不视为额外范围。
- **架构差异只进 `src/arch/<isa>/`**，每个内核都必须有 `scalar` 实现作为正确性参考与回退；SIMD 版本经运行时分派选择（x86 用 cpuid，ARM64 以 NEON 为基线），并与 scalar 做差分测试。
- 选择由 CMake 依据目标三元组完成，不在源码中 `#ifdef` 拼装。

### 2. 融合规则（后期加平台 / 架构时）

1. 新平台或新架构**只新增后端目录与 CMake 目标**，不修改 L2 / L3 源码；需要改接口时先立 ADR。
2. 同一数据集、轨迹与随机种子在所有目标上产生逐字节相同的结果；差分正确性门禁在每个目标上独立运行。
3. 性能基线按 `(OS, ISA, CPU 型号, 编译器, 构建参数)` 分别记录，不跨机器比较绝对耗时，不把平台差异归因给语言或数据结构。
4. SIMD 只在 profile 证明瓶颈后引入，先有标量基线。

### 3. 首发顺序

Windows x86-64 是**产品**首发目标；Linux x86-64 是**开发 host**。Delivery 每个切片的必需门禁包括：host 单元测试 + Windows 交叉构建 + Windows 单元测试（Wine 冒烟，或真实 Windows 环境）。ARM64、macOS 在对应里程碑由架构师在 Linear 新增，不提前实现。

## 后果

- 首发即付出一层小接口的成本（约数十行），换取后续平台以“加后端”接入。
- L2 / L3 可在 Linux host 上完整测试，Windows 专属行为（`MapViewOfFile`、`GetProcessMemoryInfo`、长路径、CRLF 默认）由 win32 后端的测试与 Windows 门禁覆盖。
- 违反第 1 条“核心中立”的改动在关卡②直接打回。

> 2026-12-09 注：跟踪系统已从 Linear 迁到 Jira（项目 `MKD`），正文中的“Linear”按 Jira 理解，见 [ADR-0004](0004-first-release-requirements-and-acceptance.md)。
