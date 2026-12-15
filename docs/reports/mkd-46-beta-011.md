# MKD-46 · Windows x86-64 内测 0.1.1

[MKD-46](https://hackers7corsair.atlassian.net/browse/MKD-46) · [验收规格](../specs/mkd-46-beta-011.md) · [计划](../plans/2026-12-14-mkd-46-beta-011.md) · [试用与回退](../devlog/mkd-46-beta-011.md) · [MKD-13 验收矩阵](../specs/mkd-13-product-acceptance.md)

## 交付文件

构建提交 `c6eef621351f63ef74e76e10d2b7c4113032f208`。包只在本机 dist 目录交接，不入库、不公开发布。0.1.0 两个旧包保留在同一目录。校验文件为 `markdow-0.1.1-SHA256SUMS.txt`。表中 SHA-256 只对应本次验证交付的文件，重建时压缩包和 PE 时间戳可能改变。

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| markdow-0.1.1-portable.zip | 831522 | `12d948e1478bb11d543103fdfbd0ca578d184b91f2c3f075a3d9d8ffe686f971` |
| markdow-0.1.1-setup.exe | 782382 | `b34048de03d042fc213fdec5a25d62afe1d98681e16b54dfc1307a441c84a745` |
| 包内 markdow.exe | 3029379 | `16095db73273a3e495ab6abe044c77e1481ee598ebc47ff3d69695d9a028e4a1` |

## 关卡① 与研发过程

从 develop@27bcdf8 开始。9c520be 冻结本版交付检查，补齐 [MKD-13](https://hackers7corsair.atlassian.net/browse/MKD-13) 的个人日用矩阵、候选预算和配置示例。自动校验文内链接与 21 字段 JSON 示例。矩阵为验收规则，待测项目保留待验状态。

初版配置 7b38417 更新项目版本及带 UTF-8 BOM 和 CRLF 的中文说明。首次安装和便携版均可正常运行，读回 EXE 却发现应用固定版本停留在 0.1.0.0，安装器为 0.1.1.0。ninja -t deps 对 markdow.rc.res 给出零项依赖，资源编译早于版本头生成。这个候选已撤下，未向用户交付。

57512db 记入增量验证。RED 8ca09a2 用 `python3 scripts/check-windows-version.py 0.1.1 build-win/markdow.exe` 捕获 `FileVersion=0.1.0.0, expected 0.1.1.0`。GREEN 6704c94 将生成版本头、图标、清单和资源头列为资源对象依赖。保留同一构建目录复验，日志出现 `Building RC object CMakeFiles/markdow.dir/src/app/win32/markdow.rc.res`。测试再次拒绝旧 EXE，新的应用与安装器均为 PE x86-64 且 FileVersion 和 ProductVersion 均为 0.1.1.0。

## 质量回路与 MKD-16

首次独立复验通过 B1 至 B4，另在 0.1.0 与 6704c94 的便携版发现打开带 UTF-8 BOM 文件后立即输入 A 会把标记推至正文中。样本保存后以 41 EF BB BF 开始。本次交付在 Jira [MKD-16](https://hackers7corsair.atlassian.net/browse/MKD-16) 记录并增加 B5，1f2469b 同时补充验收表的删除线条目。

RED fa61ee8 出现 3 个单测失败和 4 个窗口断言失败。GREEN c6eef62 在成功打开时记录正文起点。编辑、查找和直接写入从正文开始，首列排版排除原始 BOM。打开失败不改变正文起点。缓冲区、源位置与保存仍包含头部三字节。只有 BOM 时可输入，正文后续 U+FEFF 仍可查找和删除。窗口复验 12 步全过，原始与重开光标均为字节 3。

另在 Linux 上以相同正文、有无 BOM 两个编辑器做 200 组各 1,000 步差分，随机种子 4616。每步核对命令结果、除三字节差异外的光标和锚点、行列、选区、修改状态与全部文档字节。20 万步均相符。本地辅助实验见 /tmp/mkd46-bom-diff.cpp 与 /tmp/mkd46-bom-diff.log。长期回归测试在 tests/unit/test_editor.cpp 和 scripts/gui-selftest.txt。

## 运行验证

- `scripts/test.sh`、`scripts/test-windows.sh`、`scripts/test-gui.sh` 与 `scripts/package-windows.sh`。发行包采用原 NSIS 按用户安装策略，已安装程序执行中文编辑和保存，运行中卸载及重装被拒绝，卸载后保留既有文件关联。
- 独立 Wine 前缀内依次安装 0.1.0、原位升级 0.1.1、卸载、回退 0.1.0、卸载。注册表 DisplayVersion 逐次匹配。在个人文档目录预置含中文、CRLF 和 LF 的样本，每次变更后 cmp 均相同。日志 /tmp/mkd46-bom-upgrade.log。
- 解压验证 ZIP 的文件清单、CRC、说明和主程序。安装版、便携版与本次生成的应用字节相同。运行解压后的程序执行 `PASS: 12 steps, 0 failed`。外部写入后普通保存未覆盖原件，另存副本保留中文修改，脚本退出后独立比较两个文件。
- 功能证据见 [非法输入与打开失败](mkd-64-text-input.md)、[条件保存](mkd-44-file-version.md)、[读取错误](mkd-55-read-exact.md)、[稳定底本](mkd-44-stable-document-source.md) 和 [窗口冲突](mkd-55-window-conflicts.md)。

## 关卡②

研发自验和独立验证均使用 Ubuntu 24.04 x86-64、GCC 13、MinGW-w64 GCC 13、Wine 9、Xvfb 和 NSIS 3.09。研发日志位于 /tmp/mkd46-bom-{host,wine,gui,pkg,upgrade,done}.log。对构建提交复跑的命令与结果如下。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 43
neutrality check: PASS
scripts/test-windows.sh
unit: 149 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
scripts/test-gui.sh
PASS: 217 steps, 0 failed
scripts/package-windows.sh
PASS: Windows packages built and install/uninstall checked under Wine
```

在独立 Wine 前缀验证交付文件。Win32 版本 API 读回预期字段，安装和解压内容逐字节相同。安装后新建保存 5 步，回退重开 3 步，便携 63 步，另测冲突另存 13 步。编辑器运行时安装与卸载均返回 3，文档和第三方关联保持。BOM 的首列显示为 1。辅助日志见本地 /tmp/mkd46-gate2.kBXOfiBu/verify.log、real.log 和 status.png。

独立复跑四个脚本的结果与上述摘录一致。初次临时前缀提示缺少 32 位 rundll32.exe，按工程方式重新初始化后，64 位版复验通过。另做种子 46 的 10 万步带头与无头差分，全部一致。独立重建的应用与交付 ZIP 中的应用仅链接时间戳和 PE 校验字段不同。交付保留已测文件。独立证据见 /tmp/mkd46-gate2.kBXOfiBu/ 下的 gui.log、package.log、compare.log、pe-diff.log 和 docs.log。

## 架构师复核与下一步

独立验收与架构师复核 B1 至 B5 通过，允许合入 c6eef62。保留原字节源、编辑命令和 DirectWrite 布局的职责边界。编辑命令约束可编辑范围，视图仅使用公开的正文起点。跨平台核心中立检查通过。资源脚本的输入依赖显式列出，应用与安装器版本有自动负对照。新的打包检查只针对当前 windres 和 NSIS 的单个固定版本资源。通用 PE 解析不在本片范围。

[MKD-13](https://hackers7corsair.atlassian.net/browse/MKD-13) 的规则与模板可关闭。MKD-16、40、44、46、50、55 继续按各自完整依赖与验收要求推进。0.1.2 先落实 MKD-38 与 MKD-56 的资源、版本和读取边界，再开发 MKD-17 本地草稿恢复。MKD-72 另做诊断。0.1.1 需手动保存，未提供崩溃恢复和阅读预览。

Windows 11 x86-64 本人试用与反馈尚未采集。真实微软拼音、缩放、NTFS、OneDrive、空间耗尽、2 GiB / 512 MiB 与实际延迟待验。大文件底本占用额外临时空间。原路径消失时需另存，不自动跟随改名。元数据未变和最后替换间隙的并发改写仍有风险。
