# MKD-46 devlog：Windows 内测安装包

- 工具链里的 NSIS 3.09 是 `apt-get download` 解包的，`makensis` 需要 `NSISDIR` 指向解包目录、`LD_LIBRARY_PATH` 带上解包出的库。
- 第一次静默安装在 Wine 下报 `syswow64\ntdll.dll` 找不到：NSIS 默认生成 32 位安装程序，而冒烟用的 prefix 是纯 64 位。markdow 本来就只有 x86-64 版本，安装程序改为 `Target amd64-unicode`。
- “不抢占默认程序”的检查最初写成查询 `.md` 键是否存在，键因为 `OpenWithProgids` 子键必然存在，误报；改为读默认值，而 Wine 对空默认值输出 `(value not set)`，需要排除。
- 已安装程序的自检日志文件必须先存在（与 `test-gui.sh` 相同）；第一次没有预建，自检看起来“没有启动”。
- Xvfb 若因显示号被占用而启动失败，Wine 会悄悄连到旧的显示：脚本启动后检查 Xvfb 进程仍在，否则直接失败。
- 冒烟改用每次全新的 prefix（`build-win/wineprefix-pkg`），“卸载后无残留”才有干净的对照；也避免和 GUI 自检共用 prefix 时 `wineserver -k` 误杀对方进程。
- 关卡② Major：运行中卸载会删掉卸载项却留下 exe，运行中升级报告新版本却仍是旧文件。参照常见安装器的 AppMutex 做法：程序持有命名互斥体，安装 / 卸载程序在 `.onInit` 检查。
- Wine 的 `winemenubuilder` 会把开始菜单快捷方式同步成 Linux 主机上的 `.desktop` 文件，冒烟时禁用。
- `QuietUninstallString` 的卸载程序会把自己复制到 `%TEMP%` 后立即返回，冒烟轮询安装目录消失。
