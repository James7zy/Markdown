# MKD-86 · Windows 11 虚拟机验收门禁

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-86) · [门禁总表](../loop/README.md#必需门禁)

用户于 2026-12-26 决定：以 SSH 主机 `D` 上的 Windows 11 虚拟机作为验收准则，写入必需门禁。

## 关卡①

目标：一条命令 `scripts/test-windows-vm.sh` 把当前检出交叉构建的程序送入虚拟机，**原生**运行全部单元测试与界面自检，把日志和截图取回 `build-win/vm/`。

- 与 Wine 门禁共用同一份 `scripts/gui-selftest.txt` 和样本（`scripts/gui-fixtures.sh`）。只由字体决定的尺寸集中在 `scripts/gui-selftest-windows.sed`；某条规则找不到对应行时门禁失败，避免检查被悄悄改掉。
- 三种结果分开：`PASS`（退出 0）、`FAIL`（退出 1）、`NOT RUN`（退出 2）。虚拟机不可用是“未运行”，不是通过。
- 通过虚拟机键盘的 Win+R 启动一个可见的脚本窗口。不安装服务、计划任务或远程登录，不改系统设置。脚本只停止自己启动的程序，结束后删除自己的临时目录和共享目录。
- 主机别名、虚拟机名、共享目录和盘符可用 `MARKDOW_VM_HOST`、`MARKDOW_VM_DOMAIN`、`MARKDOW_VM_SHARE`、`MARKDOW_VM_DRIVE` 覆盖；仓库不记录地址与账号。

放弃的做法：在虚拟机中开 OpenSSH 或自建 runner。那要改用户的系统，且 SSH 会话没有桌面，不能跑界面自检。

非目标：`scripts/check-gui-*.sh`（多窗口、恢复、位置、统计的启动路径）与安装包检查仍只在 Wine 下跑，迁移另立切片；性能结论；第二台显示器、真实显卡、微软拼音。

## 验收

1. 完好的提交得到 `PASS`，程序标记等于待验提交；有未提交改动时如实标出。
2. 改错一项单元测试或一项界面检查，得到 `FAIL` 并指出该项。
3. 虚拟机名或主机不可用时得到 `NOT RUN` 与退出码 2。
4. 结束后虚拟机临时目录与共享目录没有残留，用户的文件与窗口不受影响。
5. `scripts/test-gui.sh` 在 Wine 下照常通过。

可能的假阳性：单元测试中途异常终止却只看失败行。脚本因此要求有总结行且退出码为 0。首次试跑就遇到了这种情形。
