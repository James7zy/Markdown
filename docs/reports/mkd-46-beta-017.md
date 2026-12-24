# MKD-46 · Windows 0.1.7 内测包验收

度量：关卡② 2 轮 · fix 提交 2 个 · 未运行项 无 · 实机待验 内测说明第 1–26 项，其中第 20–26 项对应 MKD-74、75、76、78；另有 CMYK JPEG、`assets` 是联接、最小化时投放、读屏与放大镜不在说明中

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-46) · [规格](../specs/mkd-46-beta-017.md) · [试用与回退](../devlog/mkd-46-beta-017.md) · [路线图](../plans/execution-plan-windows-first.md) · [实机验收](../specs/mkd-13-product-acceptance.md)

## 版本边界

构建 762bc14。Windows x86-64，未签名，本地内测。

**包含：**
- MKD-74：[源码着色](mkd-74-source-colours.md)、[行号](mkd-74-line-numbers.md)。
- MKD-75：[列表延续](mkd-75-lists.md)、[缩进](mkd-75-indent.md)、[配对](mkd-75-pairs.md)、[代码块](mkd-75-code-block.md)。
- MKD-76：[粘贴截图](mkd-76-image-paste.md)、[图片文件拖放与粘贴](mkd-76-image-drop.md)。
- MKD-78：[主题与偏好](mkd-78-settings.md)、[行距与阅读宽度](mkd-78-spacing-width.md)、[字体](mkd-78-fonts.md)、[窗口位置](mkd-78-window.md)。

其余功能沿用 0.1.6。

| 文件 | 字节 | SHA-256 |
| --- | ---: | --- |
| `markdow-0.1.7-portable.zip` | 1274915 | `dc53fb0d7dd0ddbd8cbe8222a1f3ffa03d4bb75de1dee32f6e3cce8f6973fc49` |
| `markdow-0.1.7-setup.exe` | 1125353 | `ca28c377cbc82ef772ef618f11476ca6460f4b71ff9cf703d9a604259f1439c5` |
| `markdow-0.1.7-SHA256SUMS.txt` | 183 | `b5cbdd508d498d1afc2c550124463586941bb108c087186401524c5135028302` |
| `markdow.exe` | 4265257 | `08ec7c47ef2d6e597d8b2ffdfb416fe774107e69bd47c06c556900ee787f32b2` |

环境：Ubuntu 24.04 x86-64，GCC 13.3，MinGW 13-posix，Wine 9.0，Xvfb，NSIS 3.09。

## 研发验证

- **RED**：新增 `scripts/check-gui-writing.sh`，对安装版和便携版各运行一次；说明须包含新功能的关键用语。0.1.6 程序无法通过该检查。
- **GREEN（e3c3aab）**：版本改为 0.1.7，说明更新用法、限制、实机试用第 20–26 项和回退。产品代码只改一处提示。
- **最终门禁（762bc14）**：`scripts/package-windows.sh` 通过；`scripts/test.sh` 46 项全部通过，核心中立检查通过；`scripts/test-windows.sh` 单元 327 项，0 失败；`scripts/test-gui.sh` 2087 步与其余各节，0 失败。

## 关卡②

独立测试专家在自己的工作树中执行，两轮沿用同一专家。

**第一轮（e3c3aab）**：未通过。
- 打包门禁随机失败：打开文件后的后台着色占用唯一的快照，自检步骤 `expect-markdown` 取不到。只影响自检。MKD-74 至 78 各片都没有运行打包门禁，因此到打包时才发现。
- 说明有 3 处错误、2 处缺漏，例如“用手机照片试”会因超过像素上限而全部被拒。
- 21 项程序变异全部被新检查发现；逐一改错 14 条期望，全部失败。

**修复**：52336ab 让该步骤先等待着色完成，修复前 20 次失败 14 次，修复后 40 次全部通过；762bc14 更正并补全说明。第一次生成的 0.1.7 包没有交给任何人，已从干净的 762bc14 重新打包替换。

**第二轮（762bc14）**：通过。
- 打包门禁连续三次通过；`scripts/test.sh` 与 `scripts/test-windows.sh` 通过。GUI 门禁本轮只由研发侧运行，专家第一轮独立跑过。
- 说明的改动逐行核对，没有发现错误；20 张 3264×2448 的图片一次全部插入，手机原图被拒绝且正文不变。
- 交付文件的大小、校验值、版本资源与提交标记都一致；0.1.5 与 0.1.6 的文件未变。

升级与回退（两轮，全新 Wine 环境、真实启动）：0.1.6 与 0.1.7 相互升级和回退时，文档、草稿与诊断记录都保留，两个方向的草稿恢复都正确。升级保留设置，卸载清除 `HKCU\Software\markdow`。

固定检查项：1、2、3、5 通过，4 不适用（产品只改一处提示文字）。结论：通过。

## 已知缺口

- **只在 Wine 中验证**。真实输入法、字体渲染、缩放、截图工具与资源管理器的行为按内测说明试用。
- 新检查不覆盖拖到正文中的落点、包住选区、越过闭符与行号以外的设置，这些由 `scripts/test-gui.sh` 负责。
- 说明第 21 项的“自定义短语”与第 26 项的快捷方式没有写预期结果，下一版补上。
- 真实启动时恢复草稿后，窗口标题仍是“未命名 - markdow”，键入后才变为“恢复副本”；状态栏显示正确。0.1.6 相同，原因未查明，可能是 Wine 的现象，已列入跟进。
- **关闭 MKD-73、74、75、76、78 的条件**：在 Windows 11 上按说明第 15–26 项试用并反馈。
