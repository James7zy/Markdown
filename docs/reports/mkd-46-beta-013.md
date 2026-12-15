# MKD-46 · Windows 0.1.3 内测包验收

[工单](https://hackers7corsair.atlassian.net/browse/MKD-46) · [规格](../specs/mkd-46-beta-013.md) · [实施计划](../plans/2026-12-15-mkd-46-beta-013.md) · [试用与回退](../devlog/mkd-46-beta-013.md) · [实机矩阵](../specs/mkd-13-product-acceptance.md)

## 交付内容

本机构建提交为 53ad8ff6971c0566017a47825ebd4e51bdae9142。Windows x86-64 源码内测，未签名，只在本地 dist 交付。新增[后台索引与只读首段](mkd-57-window-open.md)、[可取消的查找](mkd-50-background-find.md)、[普通替换内核](mkd-55-replace.md)和 [Ctrl+H 窗口](mkd-50-replace.md)。保留原件手动保存、明文草稿恢复及本机诊断。

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| markdow-0.1.3-portable.zip | 1031234 | `775c9cf324f456cef97e513ed8ef1aa0749e2a110ce984b274ee0a82af0e7de5` |
| markdow-0.1.3-setup.exe | 932087 | `55eb7c2bf65d235f0183884ce0aee53eb743383798bef398ef2e9d437471a24e` |
| markdow.exe | 3668339 | `17e14989ea26619c5ea194dcfbbc87dafbd478740fe61944fadd93de332c77d7` |

校验清单为 markdow-0.1.3-SHA256SUMS.txt。以上哈希仅对应实测的这一组文件。重建时 PE 与 ZIP 时间戳可能变化。打包和独立测试使用 Ubuntu 24.04 x86-64、i5-13400、GCC 13.3、MinGW 13-posix、Wine 9.0、NSIS 3.09、Xvfb。主测日志位于 ~/.cache/mkd46-013-1797333282826，独立验证在其 independent 子目录。

## 验证缺口与修复

- 门禁输入遗漏发生在大文件打开与恢复联测。GUI 测试先生成 preview.md，独立打包目录没有这份文件。在 f313c3d 从空目录调用恢复脚本，queued 在 begin-open 失败，原文见 ~/.cache/mkd50-replace-1797332437006/v2-bare.log。保留原有断言，改为让恢复检查在自己的 restart 目录生成大于 1 MiB 的 UTF-8 样本。
- 7071141 确定规格，dc6a511 用实际安装版验证替换、一次撤销和精确写盘，补充说明内容检查。negative.log 中旧主程序、旧安装器、原版 ZIP 和只改说明版本号的 ZIP 都被拒绝。“Ctrl+H”曾匹配旧快捷键 Ctrl+Home，补上按键后的空格以区分两者。
- 067e6ff 的新说明含 10 个单 LF，打包门禁在 old/pkg.log 报告 “FAIL: portable instructions version, BOM or line endings”。中止其余未完成验证，撤下初版包。第一次修复 53ad8ff 仅调整这十处换行，确认正文逐行不变，文件为 UTF-8 BOM 和 95 个 CRLF。重新生成 EXE、安装器与 ZIP，重新执行四道门禁。

## 实际交付文件专项

先从 0.1.3 ZIP 解压出主程序和说明，在 verify-zip.sh 比对两份文件与构建目录及仓库内容完全相同。另在隔离前缀用下列方式观察该份 EXE。

- normal.log 使用正常启动，发送 Ctrl+H，直接操作系统按钮并读回输入框。核对第一次替换、重开和全部替换的选区与全文，撤销、重做、保存、关闭，最后比较两处替换后的 UTF-8 文件。
- large.log 复用 [MKD-50 大文件验收](mkd-50-replace.md) 的 100 MiB 样本和密集命中反例，30 步和三次文件比较通过。命中位于 64 KiB、32 MiB 边界以及文档末尾。撤销副本与原件相同，重做副本与参考结果相同，超预算文件保持原样。
- standalone.log 复现原空目录输入，restart 内自行建立预览文档。queued 8 步、replaced 6 步通过，原来提前失败的预览和延后恢复提示均执行。安装版另在打包时执行 15 步替换、撤销、重做、保存并重开检查，用 cmp 同时排除末尾多写换行。
- pkg.log 记录注册表与安装目录验证。安装前植入的其他默认程序和“打开方式”记录在卸载后保留。应用运行时安装和卸载均返回 3，检查拒绝操作没有删除程序文件及卸载项。正常关闭后按系统登记的静默卸载命令验证清理。

## 升级、回退及记录保留

在一次性 Wine 前缀中运行 quick.sh 和 upgrade.sh。使用主目录保留的 0.1.2 安装包，放入含中文和混合换行的试用文件，在应用目录外的草稿和诊断目录各放一份对照文件。升级与卸载每一步检查用户文档和两个对照文件。注册表版本依次为 0.1.2、0.1.3、0.1.2。回退后的程序与第一步安装出的旧程序逐字节相同。

安装版 0.1.3 的测试会话输入“未保存猫🙂猫🙂”，全部替换后触发 0xE042BDA7，验证诊断版本和草稿。卸载并装回 0.1.2，在单独测试目录让旧程序读取这份草稿的副本。再用 ZIP 中的 0.1.3 读取保留的原始记录。两次都另存为“未保存海🌊海🌊”，与预期字节一致。日志见 upgrade.log。这一份样本无法证明所有版本的恢复格式永久兼容，回退前仍建议另存文档。

## 实机反馈与下一步

尚无本版 Windows 11 x64 实机反馈。NTFS、OneDrive、输入法、DPI、原生构建、安装交互、512 MiB 限制下编辑 2 GiB 文档、搜索延迟、取消时间和五秒恢复目标仍待验证。测试脚本模拟进程异常，未证明断电持久性。MKD-46、MKD-17 和编辑器相关能力继续跟踪。下一版按 MKD-54、MKD-15 处理语法矩阵、源码位置与资源策略。

## 关卡②

主测在相同候选的两个工作树执行。GUI 使用单独的构建目录与前缀。运行 scripts/test.sh、scripts/test-windows.sh、GUI_DISPLAY=96 scripts/test-gui.sh、PKG_DISPLAY=94 scripts/package-windows.sh，并在 dist 内执行 sha256sum -c markdow-0.1.3-SHA256SUMS.txt。对应 host.log、wine.log、gui.log、pkg.log、done.log 的结果节选如下。

```text
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 217 tests, 0 failed
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
PASS: 473 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI self-test under Wine
PASS: build-win/stage/markdow.exe FileVersion and ProductVersion 0.1.3.0
PASS: dist/markdow-0.1.3-setup.exe FileVersion and ProductVersion 0.1.3.0
PASS: portable ZIP and installed notes match staged version 0.1.3
PASS: installed Unicode replace, undo, redo, save and reopen (PASS: 15 steps, 0 failed)
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: Windows packages built and install/uninstall checked under Wine
```

独立复验针对交付的 ZIP 与安装器。artifacts.log 中 ZIP 主程序与独立编译版本仅在时间戳和 PE 校验和字段出现差异，说明为 9943 字节。negative.log 单独拒绝旧说明改版本、无 BOM、混合换行以及 067e6ff 的说明。stale.log 用同一份最终 EXE 对比旧恢复脚本，在空目录重现找不到 preview.md，新脚本通过。

independent/upgrade.log 记录用 0.1.2 创建真实草稿与诊断后升级，在 0.1.3 恢复另存、核对中文带空格的文件路径、BOM 和混合换行。超预算样本另存未变。便携版占用期间，安装和卸载均被拒绝。结束便携版进程，检查重启恢复和旧版回退后的文档及记录。初次探针未准备自测专用目录，补建目录后从隔离环境重跑。

独立环境使用 GUI_DISPLAY=98 及 PKG_DISPLAY=99，四项结果为 45 项主机测试、217 项 Windows 单元、473 步窗口加恢复和异常专项、安装卸载与便携包验证全部通过。Windows 版本 API 核对新旧安装器、安装主程序及 ZIP 内程序。安装版恢复了中断的便携版会话。结果见 independent/复验.md 与 independent/final.log。

架构师审查 2e2106e 至 53ad8ff。仅改变工程版本、随包说明和打包与恢复测试。原有数据保护、脚本断言、运行占用及第三方关联要求均保留。B1 至 B4 独立复验通过，允许合入 develop。交付前后均复核主项目 0.1.0、0.1.1、0.1.2 原有文件哈希，0.1.3 以本次测试通过的原文件交付。
