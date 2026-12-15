# MKD-46 · Windows x86-64 内测 0.1.2

[工单](https://hackers7corsair.atlassian.net/browse/MKD-46) · [验收规格](../specs/mkd-46-beta-012.md) · [实施计划](../plans/2026-12-15-mkd-46-beta-012.md) · [试用与回退](../devlog/mkd-46-beta-012.md) · [验收矩阵](../specs/mkd-13-product-acceptance.md)

## 交付范围

使用 `d9151975d801b6c95456bbcdefc902c31c4c9153` 的实际构建。Windows x64，未签名。仅本机 dist 交付，保留 0.1.0 和 0.1.1。该版支持[草稿恢复](mkd-17-window-recovery.md)、[草稿会话唯一所有权](mkd-82-draft-ownership.md)及[独立诊断](mkd-72-local-crash-log.md)。源码模式手动保存，阅读模式另行开发。

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| markdow-0.1.2-portable.zip | 995968 | `9a313e94c8b6eed0929353e4a76d24e1bf29dce4472ed7949d78973e6965bfdf` |
| markdow-0.1.2-setup.exe | 902908 | `b92eddfe1f16460d2bdb6088f31e96238a67d48610eaae44bd3c918fb142e8c2` |
| 包内 markdow.exe | 3554611 | `0c46a6b17042199c646fb225b09eb80db5b39db96c2dc46cb99e583e6547aebe` |

校验文件为 markdow-0.1.2-SHA256SUMS.txt。重建时链接时间与压缩包时间戳可能不同，以上哈希只适用于实测产物。

## 首次打包与修复

8a47c7a 批准打包范围。7e885d1 为 ZIP 文件清单、分发说明与主程序一致性增加核对，并从安装目录执行诊断、从解压目录执行重启。对照 0.1.1 的旧 EXE 与旧包，版本校验和说明校验均拒绝。7d6d480 更新工程版本和随包说明，原始四道门禁通过。

追加实测 20 MiB 粘贴中断，出现同一会话下的正式记录和未发布底本。界面正确恢复之前的字节，却未提示最近的粘贴可能缺失。独立验收在实际包复现。撤下 7d6d480，0d20a1a 增补 B5。42b97d7 在 Windows 单测及真实窗口分别观察到未识别临时记录、缺少提示。d915197 仅查询认领时的两份状态，正式和未发布的底本并存时增加提示。保留正式记录优先、原文件保护与用户确认。单独的一份临时底本仍可检查。

## 复验环境和升级

Ubuntu 24.04.3 x86-64、i5-13400、GCC 13.3、MinGW 13-posix、Wine 9、NSIS 3.09、Xvfb。首轮证据在 ~/.cache/mkd46-012-1797326733028，最终证据在其 final 子目录。升级与中断探针使用独立的测试前缀和合成文档。

升级脚本 upgrade.sh 在旧版上安装 0.1.2，再卸载并装回 0.1.1。每步检查注册表版本、含中文和两种换行的样本以及应用目录外已有的本机记录。安装版在脚本模式产生测试草稿与诊断。回退版重开原件，另行运行从实际便携包解压的 0.1.2，恢复刚才未保存的中文和表情并另存，独立比较 UTF-8 字节。旧版不支持读取这些草稿。

## 中断专项

- inflight.log 使用解压的候选程序，将“中”和表情等合计 8 个 UTF-8 字节写入草稿。粘贴 12 MiB 文本，在增量写到日志共 131296 字节时从外部终止。重启提示截断。另一次粘贴 20 MiB，重建时终止，正式记录 184 字节，临时文件 249856 字节，重启明确提示最近修改可能缺失。两次都只恢复 8 个有效字节，核对另存结果与清理状态，未产生崩溃诊断。
- cleanup.log 使用一份实际正式记录和同名模拟未完成记录。取消后两份都保留。确认放弃后，监听到临时文件删除事件时强制结束，确认正式记录仍在且字节未变。重启还能取回原文，另存后清理成功。清理中断可使用户再次看到已请求放弃的草稿。
- save/run.log 对最终便携包重复[预览版 64 MiB 样本实验](mkd-17-preview-interruptions.md)。首次底本仅有 65697 字节，提示无法恢复。主动保存中断时临时文件只有 757760 字节，原件仍为 67108867 字节，恢复另存内容完整。刚替换后终止时目标为 67108874 字节，重启另存的副本一致。清理后终止时没有待恢复记录。
- save/disk.log 使用 8 MiB 一次性 ext4 卷，确认两次错误码 -28，提示失败并允许手动另存。缩小正文后能重新建立底本并重启恢复。未将 Wine 结果作为原生 NTFS 的证据。
- window.log 记录普通启动下的四轮异步输入。用外部时钟每约 90 毫秒投递一个字符，70 次后追加 0、1、12、48 次无等待投递并终止。每轮前 70 个字符都恢复，记录各 3462 字节。最后突发的内容均未恢复，最早未恢复消息距终止请求依次为无、13、13、15 毫秒。消息可能尚未被处理，这些样本无法确定全局最大损失时间。

## 独立验收

独立测试使用单独前缀。independent/upgrade.log 核对实际候选安装版的普通窗口输入后强制结束、从便携版恢复另存及回读、真实异常、卸载回退与已有记录保留。Win32 版本 API 核对应用及安装器均为 0.1.2.0。candidate-check.log 校验两个分发文件。compare.log 对独立构建和本次交付的主程序比较，只有 PE 时间戳与校验字段不同。archive-negative.log 记录旧程序、错误说明版本、无 BOM 与 LF 等反例均被拒绝。

independent/b5.log 通过普通窗口进行 20 MiB 粘贴。外部中断时两份记录为 174 与 65625 字节。在相同文件上读取两版实际窗口提示。首版未提示风险，最终版提示可能缺失最近修改，取消后两份哈希均未变化。另测单份正式文件、单份临时文件、正式文件截断或损坏与未发布记录并存，提示和优先级均符合 B5。菜单路径 13 步通过，另存内容匹配并完成清理。

independent/complete.log 使用语法完整、包含额外一次编辑的 174 字节未发布底本，对照 123 字节正式记录。窗口提示风险且只恢复正式版本。用户应核对最新内容，程序不会自动拼接未提交的另一份文件。

## 门禁原文

在 d915197 运行 scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh、scripts/package-windows.sh。对应日志在 final 下的 host.log、wine.log、gui.log、pkg.log 和 done.log。

```text
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 187 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: 217 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: portable ZIP and installed notes match staged version 0.1.2
PASS: Windows packages built and install/uninstall checked under Wine
```

## 实机反馈与未覆盖项

本次尚无 Windows 11 x64 实机反馈。实际 NTFS、OneDrive、微软拼音、DPI、不同存储介质和压力下的五秒目标需继续验证。首次写入底本、保存复核和大文件处理仍同步，可能阻塞。崩溃时可能留下未完成的底本、保存临时文件、空锁或损坏的诊断文件。不能承诺断电持久性。恢复记录是明文，卸载后保留。

MKD-17、MKD-46 保持进行中。MKD-38 的资源预算和 MKD-56 的后台快照联合验证仍在后续工单内。下一版从 MKD-39 的任务取消与过期结果检查开始。

## 关卡②

独立环境复核 d915197 相对 8e4f743 的全部变更及实际分发文件，四道门禁全部通过。见 independent/复验.md 与 independent/final.log。独立测试的普通窗口按真实路径写草稿，脚本恢复时将隔离前缀内的记录移至 test-local，完成后移回。该路径转换仅服务于验收脚本。

架构师复核 B1 至 B5 通过，允许线性合入。平台层只提供已认领记录的只读状态，窗口负责解释，不新增路径扫描或恢复分支。交付前后在主目录检查 0.1.0 和 0.1.1 原有包哈希不变，0.1.2 两份文件与独立验收的候选一致。
