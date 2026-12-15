# MKD-44 · 稳定底本和外部截短后的另存

[MKD-44](https://hackers7corsair.atlassian.net/browse/MKD-44) · [规格](../specs/mkd-44-stable-document-source.md) · [计划](../plans/2026-12-14-mkd-44-stable-document-source.md) · [使用说明](../devlog/mkd-44-stable-document-source.md)

## 关卡① 与设计

基线 develop@4a4f2a6，ce117f6 批准 [ADR-0008](../adr/0008-stable-document-source.md)。MKD-55 拦截了读不到内容时的保存，但仍需保护同长改写和外部截短后的本地编辑。通过 L3 打开入口选择私有底本，复用 ByteSource 和已有位置读取实现，平台代码留在 L1。

## 研发证据

- RED c78dbaf，`2 tests, 2 failed`。Windows 窗口独立片段 `FAIL: 22 steps, 3 failed`。小文件在显示缓存里仍能另存，大文件跨过未缓存区域后另存失败，未生成 recovered.md。
- 实现后聚焦用例在 Linux 和 Wine 都是 `2 tests, 0 failed`，窗口独立片段 `PASS: 22 steps, 0 failed`。另存大文件 1048584 字节与预期逐字节相同，两个外部原件均只保留 ext。
- Linux 自测使用 doc-1g-s1，`ulimit -v 65536` 下建立底本，打开到 Editor，分块比较全部 1073741824 字节，末尾插入中文后撤销，核对原件版本未变、临时目录为空。源码探针 /tmp/mkd44-stable-memory.cpp。
- Linux 下使用 128 MiB 临时样本。以 `ulimit -f 512` 限制单文件写出、指定不可用临时目录时均返回 CopyFailed。另一次在观察到创建临时文件后给原件追加一字节，返回 Changed。均未交出部分底本，临时目录为空。文件大小限制用于模拟写出失败，尚未验证真实磁盘耗尽。

## 关卡②

GREEN 3d81da0。研发及独立测试分别在 Linux 和 Wine 上复跑。Ubuntu 24.04.3、Linux 6.8.0-111 x86-64、i5-13400、GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9.0、Xvfb。

| 命令或样例 | 独立结果 |
| --- | --- |
| `scripts/test.sh`、`build/markdow-unit stable_source` | 100% tests passed, 0 tests failed out of 43，neutrality check: PASS，聚焦 2/2 |
| `scripts/test-windows.sh` | unit: 145 tests, 0 failed，双实现四轨迹及故障注入通过 |
| `scripts/test-gui.sh` | PASS: 130 steps, 0 failed，另存完整字节用 cmp 比对 |
| Linux、Wine 各 28 组 | 1 MiB 临界值及相邻大小、空文件、中文、CRLF、同长改写、截短、替换、删除，原件与另存副本逐字节一致 |
| 创建底本时改变原件，Linux 共 12 组 | 全部返回 Changed。限制文件大小至 1 MiB 加 13 字节引发第二块部分写入，返回 CopyFailed，无残留 |
| Wine 额外窗口脚本 | 23 步验证临时目录不可用、缺失路径、非法 UTF-8 时标题、修改状态、选区、撤销重做与另存保持 |
| Linux 1 GiB 样本 | 独立加载后 4736 KiB，Editor 打开后 5116 KiB，含比对缓冲的全过程峰值 7164 KiB。研发首次 7036 KiB，提交后 6780 KiB |

独立脚本和日志在 /tmp/mkd44-gate.nikEk1。Wine 通过 Windows cmd 设置无效临时目录后成功触发失败路径。直接在 Linux 设置 TMP 的首次尝试没有触发该条件，未算作通过证据。

架构师复核通过。4a4f2a6..3d81da0 无层次越界。长期回归还可加强精确阈值、复制时变化与失败后的窗口撤销。现有测试和独立复验满足本片 D1–D4。

## 边界

原件已不再作为编辑器的活动数据源。普通保存尚未绑定外部版本，下一步接入 Ctrl+S 冲突决策。MKD-44、MKD-55 均保持进行中。大文件占用本地临时空间，仍同步复制，不能代替崩溃恢复或真实 Windows 512 MiB 限制下的 2 GiB 验收。元数据恢复、延迟更新时间、真实磁盘耗尽和 Windows 端延迟未验证。
