# MKD-52 devlog：Win32 外壳

- 先在一次性分支 `scratch/gui` 上把编辑器核心、原子保存与外壳合在一起跑通，再按 RED / GREEN 搬到正式切片分支；scratch 分支不合并。
- windres 默认找不带后缀的 `x86_64-w64-mingw32-gcc`，工具链里只有 `-posix` 版本：在 `cmake/mingw-w64.cmake` 用 `CMAKE_RC_FLAGS_INIT` 指定预处理器。字符串宏在 windres 里引号转义不可靠，改为 `configure_file` 生成 `version.h`。
- Wine 9 的 DirectWrite `HitTestPoint` / `HitTestTextPosition` / `HitTestTextRange` 是桩（返回 E_NOTIMPL）：启动时探测一次，不可用就用等宽网格估算（CJK 2 格、制表符 4 格）并关闭软换行。
- Wine 的 user32 需要 prefix 的 system32 里有 `zlib1.dll`，`WINEDLLPATH` 不够。
- 自检脚本里的 Windows 路径用正斜杠：脚本语言有反斜杠转义，Windows API 接受 `/`。
- 另存为对话框会让自检卡住：自检模式下提示框只记录、不弹出，按 `answer` 指定的选项回答。
- `pkill -f` 会匹配到执行它的 shell 本身；改用 `pgrep -x` 并只结束自己启动的进程。
- 关卡② Blocker：一行超过 64 KiB 时显示文本加省略号超过 65535 个 UTF-16 单元，Wine 的 DirectWrite 16 位计数溢出崩溃。修复后又发现不换行时超过约 16k 像素宽的字形串在 Wine 下根本不绘制（2000 字符正常、4000 字符空白），于是不换行时只排版约三个窗口宽度。新增 `expect-max-layout-width` 断言把这个性质固定下来。
- 崩溃时 Wine 弹出错误对话框，自检永远不退出：`test-gui.sh` 加看门狗（`GUI_TIMEOUT`，默认 300 秒），失败信息带最后一步。
