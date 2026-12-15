# MKD-57 · Windows 大文件首段与全文接管验收

[工单](https://hackers7corsair.atlassian.net/browse/MKD-57) · [规格](../specs/mkd-57-window-open.md) · [计划](../plans/2026-12-15-mkd-57-window-open.md) · [试用说明](../devlog/mkd-57-window-open.md) · [打开内核](mkd-57-document-open.md)

2026-12-15。从 36fb699 开始，97e1342 批准规格和计划，ee211ed 记录同步窗口的失败，f823f16 接入后台准备并补充恢复用例。

## 门禁

Ubuntu 24.04.3 x86-64，i5-13400，GCC 13.3，CMake 3.28.3，Ninja 1.11.1，MinGW-w64 GCC 13-posix，Wine 9.0 和 Xvfb。开发与独立验收使用分开的工作树、Wine 前缀和显示。复跑 f823f16 时在仓库根目录执行以下命令。

```bash
scripts/test.sh
scripts/test-windows.sh
scripts/test-gui.sh
```

专项按 scripts/test-gui.sh 生成 MKD-57 fixtures，将 scripts/gui-selftest.txt 的 MKD-57 background open 一节替换 @DIR@ 后传给 markdow.exe --self-test。原同步入口在第 7 步无法观察到待处理的打开任务。接入后 61 步通过，预览期间保存没有改变旧文件，另存结果与 1,440,004 字节的原件 cmp 相同。全量另有启动、强杀重启、日志和崩溃检查。

```text
FAIL: 7 steps, 1 failed
PASS: 61 steps, 0 failed
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 208 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
PASS: 367 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI self-test under Wine
```

## 窗口观察

对同一提交的 MinGW 窗口对象额外链接本地探针，使用实际消息循环和系统定时器。沿用[内核报告](mkd-57-document-open.md)中的 100 MiB 和 1 GiB 文件。每个场景一次，未控制缓存，另有门禁并行运行。首段以 WM_PAINT 返回、实际视图绑定到临时编辑器且首行布局包含“# 测试”为准。四次首段绘制时后台都未完成。向右移动后接管光标为 1，取消的两次保留原缓冲区，最后一次取消时保留的是上次打开的 100 MiB 文档。

| 文件与操作 | 请求返回 ms | 首段绘制 ms | 请求至任务结束 ms | 投递 Esc 至任务结束 ms | Wine 工作集采样最大值 B |
|---|---:|---:|---:|---:|---:|
| 100 MiB 取消 | 11.601 | 57.950 | 125.979 | 68.028 | 264609792 |
| 100 MiB 接管 | 9.076 | 30.422 | 12623.276 | — | 267378688 |
| 1 GiB 取消 | 11.749 | 65.084 | 157.998 | 92.912 | 271032320 |
| 1 GiB 接管 | 10.810 | 73.116 | 22885.744 | — | 274931712 |

以上记录用于检查事件次序。Wine 的 PrivateUsage 均返回 0，缺少可用私有提交量数据。主脚本的 expect-preview 会主动发送计时器消息，不能用它证明真实调度延迟。

## 试用包

本地 dist/markdow-preview-f823f16-win64.zip 是未签名开发包，保留 0.1.2 和 c77bd3c 预览包。解压后用 SHA-256 逐文件检查并直接运行解出的程序。37 步验证两个示例、滚动、取消、编辑撤销、另存及重开，另存副本与 16,560,046 字节的示例完全一致。另 43 步在旧查找已经就绪时启动打开，验证取消后保留旧稿选区、滚动和撤销，接管后保留反向选择，再从预览直接关闭。两组均无失败。

| 文件 | SHA-256 |
|---|---|
| ZIP | 5507027f246516572001b75eb14445245b0a7135629a1ceeb640e47ca9480443 |
| markdow.exe | b67664425b417ee59c0c00faa46eed20413c00d8a550c1b9a419bbd895f32df7 |

## 2 GiB 编辑回放

另外用解压出的程序执行 29 步。原件为 2,097,152 个 1,024 字节的记录，每个记录是 "# large"、CRLF、1,013 个 x 和 CRLF。末记录改成 "tail 2 GiB" 后补空格至 1,022 字节，再加 CRLF。首段翻页后接管，跳至第 2,097,153 行核对偏移 1,073,741,824，从头查找到末记录。文末追加 END，文首插入 START，另存。重开后核对长度 2,147,483,656 和首尾选择内容。生成数据时独立计算两份预期哈希。运行环境没有施加 512 MiB Job Object 限制。

```text
preview paint ms 69
terminal ms 30502
terminal ms 48971
PASS: 29 steps, 0 failed
2g.md: OK
edited.md: OK
ee33fa2dfc3d5558c972fbffd50d30d08bb7580a54d7b7e4be1c3a4a6f1f75ef  2g.md
817855814e97f7ad97888695772e017bed4b4142cbf1405d82f4b9a175730c8e  edited.md
```

## 独立验收和架构评审

独立测试从 f823f16 干净工作树复跑三道门禁，44/44、208/208、367/367，故障注入、恢复和真实 SEH 都通过。另做 8 组 200 步。核验 1 MiB 与多一个字节的分界、64 KiB 处的四字节字符和 CRLF、索引预算、旧结果就绪后切换、临时目录失败、原子替换、冲突重载与关闭恢复。实际发送拖放，拒绝第二候选，滚轮浏览、Esc 和系统打开对话框接管均通过。100 MiB 样本尾部的非法字节在偏移 104857606 被拒绝，保留旧稿。

```text
Running late
preview paint ms 32
terminal ms 212
PASS: 31 steps, 0 failed
Running copyfail
PASS: 13 steps, 0 failed
All three output files byte-exact. Source unchanged.
PASS: HDROP, mouse wheel, cancel, open dialog, takeover and close
PASS: launch, load, preview, adopt and close
```

评审 G1–G4 通过。开窗与接管共用既有视图，编辑器地址保持稳定。预览期的鼠标、滚动和键盘移动指向临时内容，保存及旧查找不能改动它。可见反馈采用持续显示的加载或只读标题，命令和可打印输入另有提示音，退格与删除没有单独弹窗。关闭先取消再询问，排队的重载不能授权丢弃文档。草稿记录在成功接管前仍归旧稿所有。

本机日志位于 ~/.cache/mkd57-window-1797330890620，含 host.log、wine.log、gui.log、driver/measure.log、package-f823f16 下的自测日志及 independent 下的复验记录。大样本可用 two.sh 重建。

MKD-57 保持进行中。原生 Windows 11、映射和分块的冷暖对比、缺页、私有提交量及 512 MiB 限制尚缺证据。文件属性查询和退出等待仍可能受存储延迟影响。后续按 0.1.3 依赖继续 MKD-55 和 MKD-50 的普通替换和一次撤销。
