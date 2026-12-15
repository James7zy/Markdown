# MKD-15 · 文档资源实际文件读取

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-15) · [规格](../specs/mkd-15-files.md) · [计划](../plans/2026-12-15-mkd-15-files.md) · [决定](../adr/0014-markdown-resources.md) · [使用说明](../devlog/mkd-15-files.md)

## 可复验行为

4d4d0e9 为起点。eefb6d5 批准文件范围，7abfd24 在空桩上让四组真实文件测试失败。b1971008a27a63bcd280027071177df45d7bd8e5 在 L1 新增只读资源入口。现有普通打开、保存与文档快照的行为不变。

从中文目录的 Markdown 解析链接与图片，读取有空格的文件名、CRLF、含 NUL 的二进制数据。实际工作目录放置同名但不同内容的文件。长路径下空文件可读，重命名后旧句柄保留 A，新打开读 B。文件缺失、目录、硬链接或访问被拒绝时均返回空。Linux 还实际建立指向可读目标的文件与目录符号链接、无写入端管道，并撤销读权限后再恢复。Wine 使用独占打开模拟共享冲突。

```sh
scripts/build.sh
timeout 30 build/markdow-unit resource_files_
scripts/test.sh
scripts/test-windows.sh
```

Ubuntu 24.04 x86-64、i5-13400、GCC 13.3、MinGW 13-posix、Wine 9.0。研发记录保存于 ~/.cache/mkd15-files-1797335738680。首次 Wine 专项四组断言通过后，测试目录清理退出 1。单独重跑长路径组复现。按原有文件测试的方式，先用长路径逐级移除夹具，重新执行退出 0。摘自 red2、green、wine1、wine2、host.log、wine.log、release.log。

```text
4 tests, 4 failed
4 tests, 0 failed
test directory cleanup failed: No such file or directory
4 tests, 0 failed
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 243 tests, 0 failed
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
PASS: path boundaries; 4000 rounds of 1 success + 4 failures; handle count 4 -> 4
PASS: sharing conflict while held, exclusive reopen and parent rename after release
PASS: path boundaries; 200 rounds of 1 success + 4 failures; handle count 0 -> 0
```

san.sh 在 Linux 使用地址和未定义行为检查器、64 个描述符的进程上限及 30 秒超时。4000 轮每轮成功一次、失败四次，描述符前后均为 4。Wine 执行 200 轮，GetProcessHandleCount 给出零值，不采信为句柄数量。另验持有期间出现共享冲突，释放后成功独占打开并改名父目录。两端检查路径分量和字节数的边界。

真实 Windows 11 x86-64 尚需在本地固定盘上复核 NTFS 重解析点、离线属性、ACL、共享模式、长路径与句柄数。未测性能。系统解码、界面加载和版本核对留待后续验收。

## 独立复验

independent/run.sh 在独立工作树中复跑专项及本地探针。主机 45 项、中立检查、Wine 243 项及冒烟均通过。实际创建 64 与 65 段路径，Linux 还创建 4096 和 4097 字节的路径，分别读到预期字节或被拒绝。打开后人为推进时钟至超时，弱引用确认对象已释放，随后可成功重试。Linux 对 1000 轮故障前后的描述符计数为 4 和 4。Wine 的 100 轮故障及 25 轮独占打开和父目录改名均通过。

独立探针一度依赖 MinGW 的 std::filesystem::hard_link_count，Wine 返回 1。宿主 stat 显示两条名字同 inode 且链接数为 2。改用 Win32 按句柄查询卷、文件编号及链接数，确认两者确为同一文件，两个名字均被平台入口拒绝。产品代码已使用该句柄接口。以下摘自 linux-probe.log 和 win-probe.log，并发读次数随调度变化。

```text
F4 31 concurrent replacements, 1352 pinned reads, old/new bytes and sizes OK
Win32 handle links=2 MinGW filesystem count=1
F4 31 concurrent replacements, 1253 pinned reads, old/new bytes and sizes OK
```

独立测试专家与架构师通过 4d4d0e9 至 b197100 的关卡②。F1 至 F4 在本片环境内有对应证据。平台差异仅在两端后端，接口复用 ByteSource，资源路径约束未影响普通文件操作。允许线性合入 develop，MKD-15 继续进行。复跑独立脚本前可在日志根目录下重新创建名为 review 的 b197100 工作树，先运行两道常规门禁。
