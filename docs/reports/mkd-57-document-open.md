# MKD-57 · 后台打开内核验收

[工单](https://hackers7corsair.atlassian.net/browse/MKD-57) · [决策](../adr/0011-background-open.md) · [规格](../specs/mkd-57-document-open.md) · [计划](../plans/2026-12-15-mkd-57-document-open.md) · [调用说明](../devlog/mkd-57-document-open.md)

2026-12-15，基于 f97f0dd。e7c36c1 规定范围，0bcebff 红灯，c97bf89 实现，1a0f28a 记录门禁反例，e23ddbe 修正截短测试。两版产品源码树均为 0a8f3087。

## 关卡与复跑

Ubuntu 24.04.3 x86-64，i5-13400，GCC 13.3，CMake 3.28.3，Ninja 1.11.1，MinGW GCC 13-posix，Wine 9.0。各自使用独立工作树。

```bash
scripts/test.sh
build/markdow-unit document_open
scripts/test-windows.sh
source scripts/windows-env.sh
"$WINE" build-win/markdow-unit.exe document_open
```

```text
7 tests, 7 failed
[FAIL] document_open_changed_during_copy_drops_preview_and_preserves_history
FAIL: markdow-unit.exe rc=1 summary='208 tests, 1 failed'
7 tests, 0 failed
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 208 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

第一行是空桩结果。首次实现的 Wine 测试在用例自己的写入步骤失败，后续断言连带失败。独立程序保持读者打开，平台独占写入返回失败且原件仍为 8 字节，标准流写入成功并变为 4 字节。修正后的测试保留第二块暂停，检查文件身份不变、从 19 块截短到 7 字节且确为 changed，然后检查预览撤下、候选拒收及历史。首次修正后两端专项和全量均通过，独立额外复跑 Wine 原反例三次。宿主 ASan 与 UBSan 专项 7/7。

## O1 至 O4

首段跨越中文、emoji 和 CRLF，工作正在第二块等待时已经可取。原会话仍可读，非法首块不发布。单独持有的前缀取回后仍可读，后续错误使候选失效。以原件读取次数和字节检查单遍，验证空文档、BOM、首个换行风格、跨块长行、行号、编辑撤销与旧快照版本。

独立探针在真实 2,147,483,653 字节原件上记录 32,769 次连续读取，单次最多 64 KiB。写入私有底本字节数相等，完整同步一次，节点 2,359,368 字节。原件截短后仍能核对全部字节、32,770 个行首、编辑与历史以及换文档后的快照。单次完整运行的前缀为 0.695 ms，完整准备 42,633.6 ms，接管峰值 RSS 为 7,424 KiB。另五次前缀后请求取消到取回为 0.156 至 0.178 ms，其中首次前缀耗时 116.44 ms。

另验 ENOSPC、同步 EIO、少一字节预算、读取失败、尾部非法编码、修改后撤销、同长度替换及重写、无法核对版本、正在读取时销毁、就绪后取消和未收取即销毁。失败保留旧文档及历史，文件描述符净增 0。

## O5 场景计时

[原始数据](mkd-57-document-open.tsv) 为 Linux Release -O2 -DNDEBUG 下 30 个独立进程。探针以 #、空格、测试、CRLF 起始，用 x 补至 65,535 字节后追加 🙂，再用 z 补至 1 MiB 少 2 字节，最后写入 CRLF。该块分别重复 100 和 1024 次。SHA-256 依次为 ab126c89603772daec0b0b135ef992d10caa9694f06fffb97512875ba0d0477c 和 3d4e8c1d32a7f34556c778802b44436588dee3a2fb42dc8741cf980b33d189ec。

每组五次，先调用平台 drop_file_cache 请求冷读，紧跟一次热读，再读完 8 MiB 后发出取消。按 50 微秒间隔轮询首段及完成状态。表中两数为中位数和最大值。首段和准备从构造前起算，取消从请求前到收取终态。RSS 取全组最大。每次成功后核对行数、尾部定位、插入及撤销，取消时核对原会话。此为功能场景记录，运行时也有独立门禁并发，存储延迟波动明显。

| MiB | 模式 | 首段 ms | 准备完成 s | 取消 ms | 峰值 RSS KiB |
|---|---|---|---|---|---|
| 100 | cold | 32.758 / 115.824 | 3.477 / 23.622 | — | 4864 |
| 100 | warm | 0.872 / 0.881 | 1.051 / 1.513 | — | 4864 |
| 100 | cancel | 0.870 / 1.835 | — | 1.227 / 1.696 | 4864 |
| 1024 | cold | 20.832 / 51.734 | 19.503 / 28.031 | — | 5632 |
| 1024 | warm | 0.871 / 0.885 | 10.788 / 21.345 | — | 5888 |
| 1024 | cancel | 0.869 / 0.973 | — | 1.241 / 15.473 | 4864 |

任务构造最长 108 微秒，收取最长 24 微秒。收取时替换的是短文档，旧树析构成本随节点数变化。仅测分块读取期间的取消，系统写入阻塞时没有退出上界。记录位置为 ~/.cache/mkd57-open-1797330234443，含 measure.cpp、run.sh 和 independent 下的探针及日志。

## 关卡②结论

架构师批准合入。独立复验无阻塞。原子标志分别发布首段及完整候选，只有编辑线程能替换原缓冲区。首段可用时间不代表用户能看到并操作窗口。当前 GUI 尚未接入，原生 Windows 工作集、私有提交、Job Object、冷启动、映射对比和真实共享冲突待测。仍有同元数据改写与最终核对后的竞争窗口。MKD-57 保持进行中，下一步交付只读预览、取消与成功接管的窗口行为。
