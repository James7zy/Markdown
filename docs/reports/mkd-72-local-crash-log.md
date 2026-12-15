# MKD-72 · 本地崩溃诊断

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-72) · [规格](../specs/mkd-72-local-crash-log.md) · [计划](../plans/2026-12-15-mkd-72-local-crash-log.md) · [使用与清理](../devlog/mkd-72-local-crash-log.md)

## 关卡① 与实现

ac04581 确认 C1 至 C4。bd4526f 的主机格式测试失败两项，旧程序不识别故障命令，返回 1 且没有崩溃记录。9acd487 在 Win32 窗口创建前安装回调。普通启动解析系统 LocalAppData，自测使用脚本目录下的 test-local。进程预备唯一文件名，保持应用目录和诊断目录句柄直到退出，拒绝重解析子目录。真正触发未处理异常才独占新建日志。固定大小的 UTC 和代码字段无需动态分配。短写或失败时尝试通过原文件句柄清除残缺记录，既有文件不变。只尝试一次。

环境为 Ubuntu 24.04.3 x86-64、i5-13400、GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9、Xvfb。复跑 scripts/test.sh、scripts/test-windows.sh 和 scripts/test-gui.sh。证据位于本机 `~/.cache/mkd72-1797326733028/`，以下用 D 表示该目录。red.log、redgui.log、green.log 记录前后对照。

## 研发故障验证

- 正常和异常启动使用不同进程。故障脚本在实际候选窗口的脚本模式调用 RaiseException。单凭脚本失败不算复现，要求进程退出码、预先刷新的触发标记、四行精确格式、UTC 时间范围、版本和提交均吻合。两次崩溃留下不同日志，重启能恢复中文内容。另用同名文件阻止创建目录，原文件不变。Linux 进程退出码只保留低八位。
- `bash "$D/quick.sh" "$D/full.sh"` 使用一次性 8 MiB ext4 卷。disk.log 和 trial.coFiyJ/failure-trace 证实第二次异常遇到 CREATE 返回 -28。保留原日志，腾出空间后第三次异常能正常记录。卷已卸载。首份实际日志留在 trial.coFiyJ/prior.log。
- `bash "$D/quick.sh" "$D/short.sh"` 限制该子进程单文件为 45 字节，模拟日志已创建后的部分写入。trial.MsxdLG/trace 记录写 31 字节成功，随后 48 字节只写入 14 字节，剩余 34 字节失败。退出状态仍为 167，原日志保持，残缺文件已清除。
- 为补测普通启动路径，用 normal-build.sh 仅在临时入口副本里添加等待和异常触发，复用候选的其余目标文件。差异见 ordinary.diff。运行 `bash "$D/quick.sh" "$D/normal.sh"`，四个并发进程打开同一份样本，分别以 0xE072001C 的低八位 28 结束，四份日志各 79 字节，原文 cmp 相同。ordinary.log 的一份实物位于 D 下的 `prefix/drive_c/users/corsair/AppData/Local/markdow/crash/{36FD9DB4-D335-4117-B02A-8C45D5F6DD9F}.log`。复跑需使用新的私有前缀。临时故障构建不作为交付程序。

```text
PASS: real full volume, original exception, no partial record, prior preserved and next crash logged
PASS: short write, original exit and prior untouched, partial removed
PASS: four concurrent normal-start test builds and private LocalAppData
```

## 必需门禁

研发在 9acd487 运行三道门禁，host.log、wine.log、gui.log 与 done.log 记录完整输出。

```text
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 187 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: 217 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI self-test under Wine
```

## 独立复验

独立工作树重跑主机、Windows 和 GUI，三项退出码均为 0。independent/rc.log、test.log、test-windows.log 和 test-gui.log 的结果与上文一致。edge.py 在中文路径运行测试。正常退出及从外部结束均不写诊断，四个并发的异常子进程均由 Win32 父进程读回 0xE042BDA7，四份记录只有指定字段，预留旧日志不变。权限不足、父目录被文件占用时未改写已有文件。错误脚本返回 1 且无诊断。

首次对短写进程设定 64 字节上限时，Linux 直接发送 SIGXFSZ 结束进程，留下部分记录。见 independent/edge-sigxfsz.log。让 Wine 子进程忽略此信号再独立复跑，系统调用可以返回失败。independent/edge.log 的文件事件依次为创建、修改、删除，无重复写入或回退目录。外部在写入过程中再次强制终止仍可能留下部分日志。

## 关卡②

独立验收和架构师整片评审通过，允许合入 9acd487。核心没有新增平台依赖，脚本触发只存在于原有自测入口。普通流程无需创建空日志，退出时系统释放目录句柄。MKD-72 的本地文本诊断可以关闭。复跑证据归档于 independent/gate72-evidence.tgz。Windows 11 实机试用与用户反馈由 MKD-46 和 MKD-49 继续记录。日志无自动轮换，未验证断电、损坏栈堆或调试器接管。下一步交付 0.1.2 内测包。
