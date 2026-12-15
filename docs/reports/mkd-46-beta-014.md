# MKD-46 · Windows 0.1.4 内测包验收

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [规格](../specs/mkd-46-beta-014.md) · [计划](../plans/2026-12-15-mkd-46-beta-014.md) · [试用与回退](../devlog/mkd-46-beta-014.md) · [实机验收](../specs/mkd-13-product-acceptance.md)

## 版本边界

构建 87606c1f351e13cb1b3f8188b9615e9022b32e9b。Windows x86-64，未签名，本地内测。包含[语法与原文位置](mkd-54-parser.md)、[链接和图片策略](mkd-15-resources.md)、[受限文件打开](mkd-15-files.md)及[图片像素解码](mkd-15-images.md)。窗口使用源码编辑。新增自测命令不改变常规打开行为，无阅读排版、外部链接启动或后台自动加载。源码与只读阅读双向切换归 0.1.5 的 MKD-23，紧凑窗口归 0.1.6 的 MKD-73。

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| `markdow-0.1.4-portable.zip` | 1084192 | `ed08b841df21e64360d140974d4e95b44db3c78b5a8090f544bf3e71052f0940` |
| `markdow-0.1.4-setup.exe` | 971876 | `6371a20ed9ee87102fc61c99a54786b344bab558082222046d3814db5b1da6e2` |
| `markdow-0.1.4-SHA256SUMS.txt` | 183 | `544b684a3578d0361f7a55fc690558aa25d6be9dda58c9eec5f321a67183a41f` |
| `markdow.exe` | 3844150 | `2396e408f5b658fd933a9623c31ff538d9e658e0f477e6bf6f6c3da92eb2b99d` |

清单为 markdow-0.1.4-SHA256SUMS.txt。校验值对应当次交付，重新构建的 PE 或 ZIP 时间戳可能不同。环境为 Ubuntu 24.04 x86-64、i5-13400、GCC 13.3、MinGW 13-posix、Wine 9.0、Xvfb、NSIS 3.09。日志根目录为 ~/.cache/mkd46-014-1797353920906，最终记录在 v3 下。

## 研发验证

基线 7c98775。c4199e8 通过关卡①。旧说明只替换版本后可以通过原来的内容检查。c6ef960 检查新增内容并接入实际 EXE 的脚本。在 0.1.3 便携程序上共 13 步，打开、粘贴和撤销正常，新增的三次 Markdown 检查全部以 unknown step 失败。旧二进制、未更新说明、仅改版本号的说明都被拒绝。

1815fae 在 --self-test 内增加 expect-markdown。只读快照交给工作线程，按源次序最多检查 16 个标题、链接或图片。脚本在取得结果后复核版本，仅测试模式同步等待。对磁盘原文、未保存的多行粘贴、撤销后的原文分三次断言。检查一级标题、未激活链接、2 × 2 本地 PNG 的首个红色像素、远程图片拒绝和缺失图片。再将预期红色错写为蓝色，要求实际程序返回失败且报告正确结果，前后文件字节保持一致。

ZIP 和安装版均执行上述脚本。verify.py 核对 ZIP 内容与程序版本、UTF-8 BOM、CRLF 和文件字节。随文的 PowerShell 示例中五条自测命令已单独在 Wine 下执行，未在 Windows PowerShell 宿主执行。

## 关卡②退回与修正

第一轮的 1815fae 能识别正常样例。独立测试发现未命名文档的图片或损坏 PNG 使整段摘要直接返回 image-error，连前面的标题和后续的链接都会消失。independent/counter.log 中只写一个错误标记的断言错误通过。4c33341 和 1cdb623 将两组反例加入打包脚本。在旧实现上有两步失败，e9b248c 改为逐项记录和继续检查。

第二轮补充检查发现越出根目录和路径编码错误都被归为解码失败，底层访问已经拒绝。33ad6ed 和 f2ab3b2 明确分类并要求对同一段中的越界、无效编码、格式不支持、内容损坏、有效 PNG 与后续标题逐项核对。87606c1 按策略返回值归类。两轮候选产物均未交付。以下是修复前测试记录。

```text
FAIL expect-markdown h2 unavailable inactive :: got image-error
FAIL expect-markdown image-error 2x2=ffff0000 h3 :: got image-error
FAIL: 27 steps, 2 failed
FAIL expect-markdown blocked blocked blocked image-error 2x2=ffff0000 h3 :: got image-error image-error blocked image-error 2x2=ffff0000 h3
FAIL: 27 steps, 1 failed
```

独立探针曾将脚本旁的 test-local 映射为目录链接，存储层按约定拒绝。复验改用普通目录生成记录，在升级和卸载期间移至隔离用户目录并逐项核对哈希。安装器按注册表登记的卸载命令运行并等待异步清理。真实用户数据未被测试脚本使用。

## 复跑

在相同提交的独立工作树运行，使用彼此隔离的 Wine 前缀。

```sh
scripts/test.sh
scripts/test-windows.sh
GUI_DISPLAY=136 scripts/test-gui.sh
PKG_DISPLAY=137 scripts/package-windows.sh
(cd dist && sha256sum -c markdow-0.1.4-SHA256SUMS.txt)
```

## 最终结果

研发在 v3/primary 与 v3/gui 执行固定提交，使用带有 100 MiB 样例的窗口脚本。以下为旧版拒绝与最终版的日志摘录。

```text
FAIL: 13 steps, 3 failed
Rejected relabeled.zip FAIL: portable instructions missing Markdown 自测
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 247 tests, 0 failed
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
PASS: unsaved Markdown, local PNG pixel, inactive link, per-image placeholders, undo and negative control
PASS: 10 steps, 0 failed
PASS: build-win/stage/markdow.exe FileVersion and ProductVersion 0.1.4.0
PASS: dist/markdow-0.1.4-setup.exe FileVersion and ProductVersion 0.1.4.0
PASS: portable ZIP and installed notes match staged version 0.1.4
PASS: installed Unicode replace, undo, redo, save and reopen (PASS: 15 steps, 0 failed)
PASS: unsaved Markdown, local PNG pixel, inactive link, per-image placeholders, undo and negative control
PASS: unsaved Markdown, local PNG pixel, inactive link, per-image placeholders, undo and negative control
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: Windows packages built and install/uninstall checked under Wine
PASS: 473 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI self-test under Wine
PASS: 3 steps, 0 failed
PASS: 7 steps, 0 failed
PASS: rollback build recovers copy of later replacement draft
PASS: 7 steps, 0 failed
PASS: in-place upgrade, rollback, previous build, portable recovery and exact UTF-8
PASS: 5 steps, 0 failed
```

升级脚本按顺序安装 0.1.3、覆盖安装 0.1.4、生成含中文和表情替换的崩溃草稿、卸载、重装 0.1.3。旧版恢复副本、便携版恢复原草稿，两次另存与期望 UTF-8 字节一致。第二轮候选曾复用上一轮 Wine 用户目录，探针在前置条件发现已有测试文件。换用全新目录后复验通过，最终候选也使用独立目录。真实用户原有的 11 个 dist 文件交付前后哈希一致。

## 独立验收

测试专家在 v3/review 和 v3/independent/gui 另行编译和执行四个脚本，在 v3/independent 下保留环境、退出码和探针。最终还以交付清单所列的 ZIP 和安装包运行，核对版本说明、覆盖升级、卸载、降级、双向草稿恢复、诊断保留、未保存内容、过期快照、像素与错误分类。将像素或路径分类改错、将损坏图片后的结果截断均会失败。文档超出 8 MiB 和 17 项样本均拒绝。64 个路径分量和 65 个分量分别观察到缺失与受限，超限图片后的正常 PNG 和标题保持可见。

```text
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 247 tests, 0 failed
PASS: Windows smoke under Wine
PASS: 473 steps, 0 failed
PASS: GUI self-test under Wine
PASS: Windows packages built and install/uninstall checked under Wine
PASS: production validator rejects version-only relabel even with identical staging inputs
recover3on4 0 PASS: 8 steps, 0 failed
setup 0 PASS: 20 steps, 0 failed
zip 0 PASS: 20 steps, 0 failed
recover4on3 0 PASS: 8 steps, 0 failed
PASS: actual 0.1.3 -> 0.1.4 -> uninstall -> 0.1.3, drafts restored and diagnostic logs kept both ways, actual ZIP + installed snapshots, negative controls, Unicode, save
setuppaths 0 PASS: 24 steps, 0 failed
zippaths 0 PASS: 24 steps, 0 failed
```

## 关卡②评审

对 7c98775 至 87606c1 的代码与脚本复核通过。B1 核对实际文件及反例，B2 每个节点独立观察且收取前复查文档版本，B3 升降级、文件关联、草稿与诊断均有对照，B4 两套四项门禁及实际交付字节核验通过。沿用已有解析树、策略和 Windows 适配器，新增等待仅位于脚本命令中。测试首轮未通过，复验两次。两次问题均在自测摘要，保留多资源混合样例。未变更协议或验收门槛。

0.1.4 可交付本机内测。Windows 11 x86-64 实机安装、NTFS、系统图片解码、输入法、缩放、实际延迟和恢复时间仍待验，包内未强制注入图片解码取消、超时及内存耗尽，Wine 耗时不作性能证据。MKD-46、MKD-15 和 MKD-6 保持进行中，MKD-54 的远端 CI 证据还需 MKD-47。下一步进入 [MKD-23](../specs/mkd-23-source-reading-modes.md) 的只读阅读与源码切换。
