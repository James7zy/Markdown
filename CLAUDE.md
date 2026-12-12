# CLAUDE.md — markdow

面向超大文档的高性能原生 Markdown 编辑器。目标：文件超过可用内存时仍能先打开、滚动、搜索和局部编辑。**产品首发 Windows x86-64**；Linux x86-64 是开发 host；Linux、macOS、ARM64 后续以“加后端”方式融合（[ADR-0002](docs/adr/0002-platform-arch-layering.md)）。

## 开工必读（Context Reset）

每个切片从以下来源恢复上下文，不继承整段聊天历史：

1. 本文件与 [CONTEXT.md](CONTEXT.md)
2. [Loop 共同治理](docs/loop/README.md)，再按任务类型读 [Delivery](docs/loop/delivery.md) / [Quality](docs/loop/quality.md) / [Evolution](docs/loop/evolution.md)
3. 当前 Jira issue（项目 `MKD`，见 CONTEXT.md）
4. 对应 spec / plan（`docs/specs/`、`docs/plans/`）、相关 ADR（`docs/adr/`）、上一切片报告（`docs/reports/`）

Git 与 Jira 是长期状态；对话只是临时运行状态。

## 治理规则

- **ponytail 最小完整改动**：每次只做让目标行为成立所需的最小完整改动；不预先引入框架、抽象或依赖。借鉴任何参考项目前先问“这值得吗”。
- **Benchmark First，不做 GUI First**：性能结论必须来自固定样本、固定计时口径的实测；候选目标不是实测结果。
- **正确性是强制门禁，性能是多维度量**：不用单一综合分数。
- **ADR 优先**：已接受 ADR 与架构边界不能以精简为由削弱；触及架构边界或排序的新决策先落 ADR。
- **中文文档**：spec、plan、ADR、报告、devlog 用中文；架构图用 Mermaid。代码、标识符与提交信息用英文。
- **范围锁**：范围变更须在执行前写入 ADR、spec 或报告。新需求由架构师角色新增并同步到 Jira。
- **协议修改由用户决定**。

## 分支

- `develop`：loop 集成分支，推送到 `origin/develop`。
- `feature/mkd-<单号>-<名称>`（如 `feature/mkd-64-byte-source`）：从 `develop` 拉出；关卡②通过后 `git rebase develop` + `git merge --ff-only` 线性合回，删除切片分支。纯文档提交可直接落在 `develop`。
- `master`：用户所有的 release 线。loop 任何情况下不合并、不 rebase、不 push master。
- `.claude/` 永不提交（已在 `.git/info/exclude` 中排除）。

## 构建与门禁

技术栈见 [ADR-0001](docs/adr/0001-core-cpp23-zero-deps.md)：C++23、CMake + Ninja，host 用 GCC 13，Windows 用 MinGW-w64 GCC 13 交叉编译，核心与测试零第三方依赖。分层与核心中立规则见 [ADR-0002](docs/adr/0002-platform-arch-layering.md)：L2/L3 不得包含任何 OS 或 ISA 头文件。

| 命令 | 作用 |
|---|---|
| `scripts/build.sh` | Release 构建到 `build/` |
| `scripts/test.sh` | host 构建 + 全部单元测试与门禁自检（`ctest`） |
| `scripts/bootstrap-toolchain.sh` | 无需 sudo，把 MinGW-w64 GCC 13、Wine 9、NSIS 解包到 `~/.local/opt/markdow-toolchain`（`MARKDOW_TOOLCHAIN` 可覆盖） |
| `scripts/build-windows.sh` | MinGW-w64 交叉构建 Windows x86-64 到 `build-win/`（静态链接） |
| `scripts/test-windows.sh` | 交叉构建 + Wine 下运行单元测试与门禁冒烟（功能冒烟，不计性能） |
| `scripts/test-gui.sh` | 交叉构建 `markdow.exe` + Wine/Xvfb 下跑 GUI 自检脚本 `scripts/gui-selftest.txt`，截图到 `build-win/gui-shots/` |
| `scripts/package-windows.sh` | 生成 `dist/` 下的内测安装包与便携 zip，并在全新 Wine prefix 中静默安装 / 试用 / 卸载检查 |
| `scripts/benchmark.sh [--quick]` | 确保数据集最新并运行基准，结果追加到 `research/results.tsv`（`IMPLS`、`REPS` 可覆盖） |
| `scripts/check-neutrality.sh PATH...` | ADR-0002 核心中立检查（`test.sh` 已包含） |
| `build/markdow-bench gen/check/run/fingerprint` | 数据集生成、轨迹校验（含 `--fault`）、单次测量、生成器指纹 |

## 目录

```text
src/<模块>/        L2/L3 中立代码（buffer、parser、layout）
src/platform/<os>/ L1 平台后端（win32 首发、posix）
src/editor/        L3 中立编辑器核心（光标、选区、查找、撤销重做）
src/app/win32/     L4 Win32 外壳（ADR-0005）
packaging/windows/ NSIS 安装脚本与内测说明
src/arch/<isa>/    L1 架构内核（scalar 必备；x86_64、arm64 按需）
tests/unit/        零依赖单元测试，接入 ctest
benchmarks/<模块>/ 基准与 harness；benchmarks/datasets/ 为生成数据，不入库
research/          AutoResearch：program、constraints、results.tsv、experiments/
docs/              loop 协议、adr、specs、plans、reports、devlog
```
