# MKD-17 · 已认领草稿的稳定只读视图

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-17) · [决策](../adr/0009-local-recovery-journal.md) · [规格](../specs/mkd-17-draft-source.md) · [计划](../plans/2026-12-15-mkd-17-draft-source.md) · [开发说明](../devlog/mkd-17-draft-source.md)

## 关卡①

890fbfb 记录 P1 至 P4 和 ADR-0009 补充。f402dc3 三项专项均失败。4fab7b9 实现后全部通过。只读会话同时核对认领时的版本、实际目录项与句柄。拒绝共享写入，允许读取与删除共享。写入中的会话和开始清理的会话都无法创建新视图。普通用户文件仍遵守 ADR-0008。

## 研发自测

Ubuntu 24.04.3 x86-64，i5-13400，GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9。研发记录在 ~/.cache/mkd17-stable-1797324536788 的 host.log、wine.log、red.log、green.log、baseline.log、pinned.log 与 edge.log。

```text
scripts/test.sh
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
scripts/test-windows.sh
unit: 183 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
```

同一临时探针 bench.cpp 以 -O2 编译，基线用 open_document_source，候选以 -DPIN 使用 DraftFile::open_source。1 GiB 样本每字节为 a 加位置对 23 取余，将偏移 65,535 起的七个字节换为 XYZ，末尾追加一个叹号。生成的日志均为 1,073,741,949 字节。重新认领后读取、重放、恢复到编辑器、清理、释放日志和重放结果，再插入一个汉字并撤销。逐字节比对 1,073,741,821 字节都通过。

| Wine 单次功能观察 | 取得稳定字节源 | 重放并载入编辑器 |
| --- | ---: | ---: |
| 全量临时副本 | 14.4488 秒 | 4.08326 秒 |
| 已认领的只读视图 | 0.0005099 秒 | 4.16867 秒 |

以上时间用于定位同步等待，未用于 Windows 性能验收。临时探针 edge.cpp 将 TMP 和 TEMP 指向不存在的目录，原复制路径报告 CopyFailed，直接读取成功。Wine 在有读者时直接替换返回错误 5，改为移开旧记录并换入新文件。新旧两份 2,100,000 字节均完整，旧的认领对象拒绝再次打开和清理新文件。

## 关卡②

独立验收使用同一缓存目录下的 independent 子目录，私有 Wine 前缀。host.log 记录 44/44 与核心中立，windows.log 记录 183/183、双缓冲四轨迹及故障注入命中。big.sh 另行构造 1 GiB 日志。清理草稿并释放会话后，编辑器和快照分别逐字节核对含 CRLF 与 UTF-8 增量的 1,073,741,831 字节，均与预期一致。

独立跨进程探针 checks.sh 覆盖写者与只读者互斥、锁被终止、无效临时目录、清理重试、大小写、硬链接、同长度同时间异身份替换及两段改名。256 次成功、256 次失败后进程句柄由 26 增至 27 再回到 26。普通文件仍可写。Wine 下其他进程请求删除后，目录项在最后一个读者退出前仍可枚举、可打开，且没有报告删除待定。最后一个读者释放后，旧认领无法再打开。本会话开始清理后立即拒绝新视图。

另有 inject.sh 六种句柄元数据异常注入均拒绝并可重试，重解析点仅用模拟属性覆盖。big.G2akbv/io.log 的进程写入计数自打开前至结束保持 1,073,750,016 字节，未观察到额外复制。架构师核对实际句柄、失败释放和调用方语义。L1 复用现有字节源，保留普通用户文件的共享方式。P1 至 P4 独立验收与整片审查通过，允许合入 4fab7b9。

## 已知边界

元数据核对无法识别认领之后、打开只读视图之前对同一文件等长改写并恢复原时间的情况，独立探针实证了这一点。日志校验仍是恢复正文的必要步骤。没有证明真实 Windows 上的 NTFS 共享和删除时机、磁盘满、界面响应或五秒目标。下一步把写入、确认恢复和清理接入窗口，MKD-17 仍进行中。
