# ADR-0014 · 文档中的链接与本地图片

2026-12-15 已接受。[MKD-15](https://hackers7corsair.atlassian.net/browse/MKD-15) · [交付范围](0007-windows-daily-scope.md) · [解析树](0013-markdown-source-spans.md) · [验收](../specs/mkd-15-resources.md)

## 决策

原始 HTML 在原生视图中只作为文字，无 HTML 解释器。链接和图片只从版本 1 解析树读取原始目标范围，分别使用不同入口。链接必须由窗口在用户主动操作、校验当前文档版本后请求。只返回带类型的跳转意图，不自动启动程序。支持 http、https、当前文档锚点和文档目录内的相对 Markdown 文件。相对文档只交给内部打开流程。图片只允许 PNG 和 JPEG 格式的本地相对文件，失败保留替代文字。没有当前文件目录时拒绝相对访问。

路径按 / 分段，一次解码单个分量，禁止编码分隔符、残留 %、设备名和越过文档目录。内部的 .. 可以退回已经进入的子目录。禁止重解析点、符号链接和非普通文件。纯文字检查不能验证实际文件身份，平台适配器必须逐级确认，在验证过的同一文件句柄读取。无法确认时拒绝。约定参考 [RFC 3986](https://www.rfc-editor.org/rfc/rfc3986#section-2.4)、[Windows 文件名](https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file)和[重解析点](https://learn.microsoft.com/en-us/windows/win32/fileio/reparse-points-and-file-operations)。

对照 GoF 适配器、策略及代理。复用 ByteSource，图片适配器绑定一份文档目录，为实际平台与测试替身提供相同接口，策略为一组纯 C++ 函数，无全局代理或可切换的协议插件。调用方持有取消标志。文件、时钟和解码器由适配器提供，中立层限制读取量及像素输出，失败释放本次输入输出。图片字节和像素缓冲预算不包含平台解码器的内部开销。阶段间核对用时，单个系统调用可能晚于期限返回，迟到结果不发布。不得在界面线程同步等待。

```mermaid
flowchart TD
    S[当前版本的节点] --> L[链接]
    S --> I[图片]
    L --> U{用户主动触发}
    U -->|否| R[拒绝动作]
    U -->|是| A[外部网页或内部文档和锚点]
    I --> P[本地相对路径和目录约束]
    P --> B[分块读取及解码预算]
    B --> F[限额内的像素]
    P -->|拒绝| T[替代文字]
    B -->|失败或超时| T
```

0.1.4 先冻结并验证独立策略和适配器合同，再验证实际平台读取。0.1.5 的窗口和原生显示由 MKD-23 负责。远程图片、SVG、任意本地默认程序和自动跳转不在本轮范围。

## 2026-12-15 · 从文档目录打开实际资源

[文件验收](../specs/mkd-15-files.md) 在 L1 增加 `open_document_resource`，返回既有 ByteSource。调用方提供可信的当前文档绝对位置和策略产生的规范化相对路径。文件名可以已经消失，根按该位置的父目录确定。调用前后文档版本由上层核对。拒绝相对文档位置、符号链接、非普通文件、多个硬链接及不确定的目录类型。平台入口只负责文件身份和路径，扩展名、URI 和内容由上层判定。复用平台适配器，不增加另一套文件代理。

Windows 首版只接收绝对盘符形式的本地固定盘路径。逐级使用 [CreateFileW](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-createfilew) 检查打开对象，持有不共享删除的目录句柄直至打开文件。驱动器类型见 [GetDriveTypeW](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getdrivetypew)。Linux 开发机使用 [openat](https://man7.org/linux/man-pages/man2/open.2.html) 相对父目录描述符逐段打开且禁止跟随链接。假定系统盘符、挂载点及应用提供的文档根可信，不保证操作系统外部更改挂载映射或原地改写期间的快照一致性。

## 2026-12-15 · PNG 和 JPEG 解码

[图片验收](../specs/mkd-15-images.md) 采用 L4 的 Win32 图片适配器，绑定文档目录并调用 L1 受限打开，复用 L3 图片预算和取消策略。L3 在进入像素解码前读 [PNG IHDR](https://www.w3.org/TR/png-3/) 或 [JPEG 帧头](https://www.w3.org/Graphics/JPEG/itu-t81.pdf) 校验声明尺寸，避免为超限像素启动解码。首版支持静态 PNG、常规与渐进 JPEG，其他编码可拒绝。预检不代替解码器的内容校验。

使用系统 Windows Imaging Component，按指定格式实例化内置解码器，不枚举第三方解码器，不传入文件名。输入由调用方持有，所有 [内存流](https://learn.microsoft.com/en-us/windows/win32/api/wincodec/nf-wincodec-iwicstream-initializefrommemory) 和 COM 对象在本次调用内释放。核对实际帧数和尺寸后，用 [CopyPixels](https://learn.microsoft.com/en-us/windows/win32/api/wincodec/nf-wincodec-iwicbitmapsource-copypixels) 直接写入预分配的[预乘 BGRA](https://learn.microsoft.com/en-us/windows/win32/wic/-wic-codec-native-pixel-formats) 缓冲。内存数字仅约束输入与输出。没有解码器时局部失败，无网络或 Shell 回退。沿用适配器，无需新增插件工厂。

## 2026-12-21 · 窗口激活网页和锚点链接

[阅读链接验收](../specs/mkd-23-reading-links.md) 在阅读视图中由用户主动操作（Ctrl+单击或回车）激活链接，激活前核对阅读视图对应的文档版本。
- **网页**：用 `resolve_link` 返回的原样 URI，弹窗显示完整网址并要求确认，确认后才交给系统默认的 http/https 处理程序（`ShellExecuteW` 的 `open` 动作）。没有确认就不启动任何程序。只交出 `LinkKind::Web` 的目标，本地路径、相对文档和其他协议一律不交给 Shell。
- **双向控制符**：网页目标中未转义的 U+061C、U+200E、U+200F、U+202A–U+202E、U+2066–U+2069 一律拒绝。它们会让确认框里的网址读起来和实际打开的不一样（关卡②发现）；转义后的形式仍按原文显示和打开。
- **锚点**：在当前阅读视图内跳到对应的标题，不访问文件。
- **相对文档**：见下一节。

这一条细化了上文“只返回带类型的跳转意图，不自动启动程序”：解析层仍只返回意图，网页的启动由界面在用户确认后执行。

## 2026-12-22 · 从阅读视图打开目录内的 Markdown 文档

[相对文档验收](../specs/mkd-23-reading-documents.md) 给 L1 的 `open_document_resource` 增加一个可选输出参数，报告**已校验句柄**的文件版本（卷、文件号、大小、修改时间），字段与 `file_version` 一致。窗口只从这个句柄复制内容，不按名称重新打开。

保存需要路径。窗口按文档目录和策略给出的相对路径拼出完整路径，要求两次核对都通过：复制前按名称查到的文件与句柄是同一文件（`same_file`），且大小相同；复制后按名称再查，版本未变。之后的保存沿用已有的冲突检查：若名称后来指向别的文件，保存时会发现版本不符并提示。不新增文件代理或第二套打开流程；窗口的普通打开与链接打开共用同一个收尾函数。

## 2026-12-22 · 在阅读视图中显示本地图片

[阅读图片验收](../specs/mkd-23-reading-images.md) 在生成阅读视图的同一个后台任务中加载图片，沿用 `load_local_image` 和逐图预算（ImageLimits），另设整个视图的总量上限：最多 64 张，像素缓冲合计不超过 64 MiB，最多读取 128 次图片文件（策略拒绝不计）；剩余预算作为每次解码的像素上限。超出上限、未保存的文档以及任何失败，都保留替代文字，不报错。像素只来自已校验的句柄和系统解码器，没有网络和 Shell 回退。阅读正文为每张图预留若干空行，窗口在这些空行上绘制位图；复制得到的是空行，不是图片。
