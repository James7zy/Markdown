# MKD-17 · 开发预览中断抽测

[工单](https://hackers7corsair.atlassian.net/browse/MKD-17) · [独立窗口验收](mkd-17-window-recovery.md) · [试用说明](../devlog/mkd-17-window-recovery.md)

本次补充测试使用准备给用户的本地 Windows x64 预览 8dda74d。可执行文件 SHA-256 为 `f1a9f79db57986fef5fed8dc178b9c543ba81b1c44080673bbc59ba2ca9bab8b`。版本资源仍为 0.1.1。Ubuntu 24.04.3 x86-64、i5-13400、Wine 9、Xvfb :182、MinGW-w64 GCC 13-posix。隔离目录 `~/.cache/mkd17-window-1797324913184/save/`。本次仅补充手工验证记录，未改产品、门禁和验收标准。

## 写入中的强制终止

在仓库根目录以 K 指向上述目录，用 `bash "$K/quick.sh" "$K/run.sh"` 运行 probe.py。四份用例各用全新目录，先创建 test-local 再启动自测。在 UTF-8 BOM 后重复 1,048,576 行，每行是四组 abcdefghijklmno 再加 AB 和 CRLF。光标在文首输入“甲🙂”，主动保存。外部进程轮询文件大小，到目标阶段即强制终止，等待退出后重新检查文件和日志，然后启动同一程序。首次探针漏建 test-local，未遇到目标阶段，已排除该次结果。

| 终止时刻 | 终止后文件字节 | 再次启动 |
| --- | --- | --- |
| 首次底本写入中 | .part 131230，原件 67108867 | 提示无法恢复，保留部分记录，未载入错误内容 |
| 保存临时文件写入中 | .markdow-tmp 1269760，.mkdr 67109082，原件未变 | 确认恢复，另存副本与预期的 67108874 字节一致 |
| 目标刚替换，草稿仍在 | 目标 67108874，.mkdr 67109087 | 可恢复，另存副本和目标均与预期一致 |
| 草稿清理完成后 | 目标 67108874，无 .mkdr 或 .part | 菜单提示没有待恢复记录 |

run2.log 及 trial.QVqL3l 下的日志记录四次结果。原件与另存字节以 Python bytes 全量比较，校验包含 BOM、中文、表情及 CRLF。主动保存中断时同目录可残留临时文件。目标替换与清理之间的时间很短，复跑需核实实际残留物，未命中就不能认定覆盖了该阶段。

```text
original 67108867 611208742216a65aa4a31c49dfbcd30091d6877683190c87d453fa0a828cf48c
edited   67108874 09f21e7a234bd14d40d036c534673d7f2002616cbb1b29e348657aa79c7df19a
```

## 连续输入与末尾突发

window.cpp 是独立 Win32 控制进程。私有前缀内运行普通窗口，按顺序异步投递 A 到 Z 循环，每 90 毫秒一次，共 70 个字符。随后追加不同长度的无等待输入，立即调用 TerminateProcess。用 GetTickCount64 在外部记录逐字符投递时刻和发出终止请求的时刻。重启，接受提示，验证恢复副本标题，清空测试剪贴板后全选复制。逐字符检查内容必须为已投递序列的完整前缀，明确放弃后检查没有可恢复记录。

```text
burst=0 elapsed_ms=6316 posted=70 prefix=70 journal_bytes=3462 oldest_missing_post_ms=0
burst=1 elapsed_ms=6328 posted=71 prefix=70 journal_bytes=3462 oldest_missing_post_ms=15
burst=12 elapsed_ms=6334 posted=82 prefix=70 journal_bytes=3462 oldest_missing_post_ms=13
burst=48 elapsed_ms=6337 posted=118 prefix=70 journal_bytes=3462 oldest_missing_post_ms=6
PASS: observed recovery prefixes after asynchronous posts
```

四轮都保留了全部 70 个定时投递的字符，草稿为 3462 字节。末尾无等待突发的 1、12、48 个字符均未出现在恢复结果中。最早一条未恢复的投递距终止请求最多 15 毫秒。时间口径包含消息排队，并不确认窗口已经处理这些字符。GetTickCount64 精度有限，不能用这个数字推算写入延时。复跑方式如下，必须沿用隔离的前缀与测试显示器，避免影响个人草稿和剪贴板。

```bash
K="$HOME/.cache/mkd17-window-1797324913184/save"
source scripts/windows-env.sh
x86_64-w64-mingw32-g++-posix -std=c++23 -Isrc -static "$K/window.cpp" -o "$K/window.exe"
bash "$K/quick.sh" "$K/window.sh"
```

本机复跑脚本、原始输出及时间戳保存在上述缓存目录。此报告只覆盖所列样本。架构师维持 MKD-17 进行中。正式五秒目标还需原生 Windows 11、不同文件规模与持续写入压力的对照，另需覆盖增量写入中途、清理调用内部、不同文件系统的替换回退路径。首次未完成底本没有可恢复正文，不能承诺断电保护。
