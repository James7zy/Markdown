# MKD-44 · 文件身份与条件保存

[MKD-44](https://hackers7corsair.atlassian.net/browse/MKD-44) · [MKD-55](https://hackers7corsair.atlassian.net/browse/MKD-55) · [规格](../specs/mkd-44-file-version.md) · [计划](../plans/2026-12-14-mkd-44-file-version.md) · [开发说明](../devlog/mkd-44-file-version.md)

## 关卡① 及开发记录

基线 develop@0ed25ee。e7a012f 批准 L1 版本检查，沿用平台后端和既有文档读取回调。文件身份、修改时间与长度合成一个版本值，不引入观察者或额外线程。

| 阶段 | 提交 | 实测 |
| --- | --- | --- |
| RED | 3d3b86c | 空桩下 `6 tests, 6 failed`。写入第二块时外部创建的内容被覆盖，已删除的文件被重新创建 |
| GREEN | 262b16c | Linux 聚焦测试 `6 tests, 0 failed`，Wine `5 tests, 0 failed`，悬空符号链接仅在 POSIX 跑 |

Wine 首轮同时间替换测试失败。直接检查 Wine 目录发现原件时间为 22:15:43.579001292，MinGW 经 last_write_time 回写的是 22:15:43.000000000。夹具将两个文件都固定到同一整秒，再断言高精度时间完全相同且文件身份不同。生产代码没有降低时间精度。

## 行为与证据

| 场景 | 观察 |
| --- | --- |
| 中文空文件、硬链接与改名 | 原件及别名身份相同，旧路径缺失，相同时间与长度的替换文件被拒绝 |
| 原地改写、截断、删除 | 旧版本无法替换。发现冲突后不调用文档读取回调 |
| 首次保存及持有旧句柄时再次写入 | 新建与正常替换成功。旧版本不能再次写入 |
| 第二块读取时外部创建或改写 | 返回 Conflict，保留 external，目录只剩目标 |
| 空路径、内嵌 NUL、目录与不可用版本 | 拒绝按空闲文件名写出 |

研发执行 `scripts/test.sh` 得到 `100% tests passed, 0 tests failed out of 43`、`neutrality check: PASS`。`scripts/test-windows.sh` 实测 `unit: 136 tests, 0 failed`、`bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught`、`PASS: Windows smoke under Wine`。未改 GUI 和打包逻辑。

## 关卡②

- 首次独立验收 262b16c 被打回。无效路径 absent/. 在 Wine 下被规范化成可写普通文件。同一 inode 的新符号链接会被 POSIX 覆盖。两端在回调改名父目录后均残留临时文件。日志 /tmp/gate44-review.GjOpH1。
- 第一轮修复 95b6c92 → efc6d49。原反例全部通过，Linux 135/135、Wine 138/138。验收扩展到 dir/nested/a，发现在写入时改名 dir 仍会让 Wine 留下带有文档内容的临时文件。日志 /tmp/gate44-recheck.3YiTYE。
- 研发与独立探针均复现 Wine 在上级目录改名后返回旧句柄路径，设置 FileDispositionInfo 返回成功但旧名清理未生效。采用 POSIX 目录描述符和 Windows 路径各级目录句柄。Win32 条件保存只请求目录穿越权限，暂时不共享删除权限，操作完成即释放句柄。无法持有时保守拒绝写入。未动原有三参数 Windows 保存路径。
- 第二轮 RED dcf06d5，Wine 9 项中 1 项失败。新增中文长路径新建与再次保存，并对夹具使用逐层清理，避免 MinGW 遍历超过 MAX_PATH 的目录失败。

第二轮修复 1a963e0。独立验收覆盖 0ed25ee..1a963e0，V1–V4 通过。Ubuntu 24.04.3、Linux 6.8.0-111 x86-64、i5-13400、GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9.0。

| 命令 | 结果 |
| --- | --- |
| `scripts/test.sh`、`build/markdow-unit` | 43/43，中立检查 PASS，137 tests, 0 failed |
| `scripts/test-windows.sh` | unit: 140 tests, 0 failed。两种实现的四轨迹与故障注入通过 |
| `build/markdow-unit save_version` 和 Wine 同名用例 | 11/11 和 9/9，含长路径、改名、重连和异常路径 |
| 独立探针 run.sh、run-dir.sh、run-ancestor.sh | Linux 父目录和祖先目录均可改名，保存拒绝且保留 original。Wine 改名被拒绝，原位置写入 AAAA。两端逐字节核对，无临时文件及旧文件残留 |

本机复验日志与探针在 /tmp/gate44-final.kV1YiZ，仓库中长期保留测试与复跑脚本。架构师复核无阻塞。沿用平台后端与作用域资源清理，层次中立，未引入额外依赖。原三项反例与进一步发现的上级目录反例已加入 tests/unit/test_save.cpp。

## 尚未验收

MKD-44、MKD-55 保持进行中。真实 Windows NTFS、受限目录、UNC、OneDrive、重解析点与回退间的竞态待验证。元数据相同的原地改写可能漏检，最后核对与替换之间也仍存在竞态。窗口尚未传入预期版本。另存时原文读取失败可能被当作完整数据，已在 MKD-55 的评论 10674 记录具体复现。下一步先阻止这种写出，再接入稳定底本与冲突决策。
