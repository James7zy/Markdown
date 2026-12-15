# MKD-82 · 保持草稿会话不可复制

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-82) · [规格](../specs/mkd-82-draft-ownership.md) · [计划](../plans/2026-12-15-mkd-82-draft-ownership.md) · [开发说明](../devlog/mkd-82-draft-ownership.md)

## 关卡① 与研发验证

418ee29 确认范围。此前 8dda74d 为延长独占权引入共享状态，原先由唯一成员隐式提供的复制限制随之消失。fdf1d92 直接检查对象与句柄，主机上两个对象复制断言都失败。b00ff3c 显式删除对象复制构造与复制赋值，仅两行平台声明。原构建及新构建的句柄都能移动。

Ubuntu 24.04.3 x86-64、i5-13400、GCC 13.3、MinGW-w64 GCC 13-posix、Wine 9、Xvfb。证据目录 ~/.cache/mkd82-1797324913184。red.log、green.log 来自 build/markdow-unit draft_source。source.log 是 Wine 下相同筛选，含保留字节、最后读者、清理及身份验证。host.log 和 wine.log 为完整门禁，gui.log 为隔离恢复脚本 scripts/check-gui-recovery.sh。

```text
[FAIL] draft_source_session_is_unique_and_handle_is_movable
1 tests, 1 failed
[PASS] draft_source_session_is_unique_and_handle_is_movable
1 tests, 0 failed
5 tests, 0 failed
100% tests passed, 0 tests failed out of 44
neutrality check: PASS
unit: 185 tests, 0 failed
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
```

## 关卡②

独立工作树复跑 29ff610..b00ff3c。review-logs 目录下 gates.sh 退出 0，主机 171 项单测、44 项 CTest、中立检查、Wine 185 项、四条轨迹与故障注入均通过。私有前缀 Xvfb :381 通过窗口重启专项。copy.sh 用 GCC 和 MinGW 分别实编两个版本。旧版两种复制调用都成立，候选都因函数已删除而失败，两版移动句柄均通过。

```text
PASS: both compilers accept both old copies, reject both new copies, accept both handle moves
```

readers.sh 在 Wine 下做 24 轮句柄移动、覆盖已有句柄、双视图和别名释放。最后一个引用退出前均返回 Busy。退出后 12 轮可重新认领且字节一致，12 轮删除后返回 Missing。

架构师复核生产变更仅限平台类型声明，接口测试针对对象本身，保持已有读者共享方式，无新增模式和跨层依赖。允许合入，MKD-82 可以关闭。未重跑完整 217 步 GUI，窗口代码无变化。原生 Windows 与 NTFS 及中断验收由 MKD-17 继续跟进。
