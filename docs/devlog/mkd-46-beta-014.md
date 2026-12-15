# MKD-46 · Windows 0.1.4 试用与回退

[交付记录与校验值](../reports/mkd-46-beta-014.md) · [解析语法](mkd-54-parser.md) · [资源规则](mkd-15-resources.md) · [图片解码](mkd-15-images.md) · [实机反馈](../specs/mkd-13-product-acceptance.md)

## 试用

在 Windows 11 x86-64 上解压 `markdow-0.1.4-portable.zip`，打开 `markdow\markdow.exe`，或关闭全部 markdow 窗口，再运行 `markdow-0.1.4-setup.exe`。在“帮助 → 关于”确认版本 0.1.4 和提交 87606c1。两种方式均使用本地用户的草稿与诊断目录。请先备份文档。

本版窗口依旧显示可编辑源码。沿用[查找替换、后台打开、草稿恢复](mkd-46-beta-013.md)。Markdown 的新增能力在自测中验证，排版和图片显示需等 0.1.5。可先在源码里输入标题、链接和图片语法，保存、重开并核对原文。

## 可选的内置检查

在解压后的程序目录中打开 PowerShell。下面只在新建的临时目录中创建文档和日志，验证未保存的标题、链接与远程图片占位。不会打开网页。`--self-test` 只用于受控测试，请勿执行他人提供的测试脚本。

```powershell
$test = New-Item -ItemType Directory -Path (Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString()))
$script = Join-Path $test.FullName 'sample.txt'
$log = Join-Path $test.FullName 'result.log'
$commands = @(
  'new'
  'type # Title\n\n[Link](https://example.org) ![Remote](https://example.org/a.png)'
  'expect-markdown h1 inactive blocked'
  'expect-dirty 1'
  'quit'
)
[IO.File]::WriteAllLines($script, [string[]]$commands, [Text.UTF8Encoding]::new($false))
Start-Process -FilePath '.\markdow.exe' -ArgumentList "--self-test `"$script`" `"$log`"" -Wait
Get-Content -LiteralPath $log
```

末行应为 `PASS: 5 steps, 0 failed`。该检查通过脚本读取当前编辑器快照，不显示排版。发布前还用安装版和解压后的便携版执行[本地图像测试](../../scripts/check-gui-markdown.sh)。

## 回退

两版共用 `%LOCALAPPDATA%\markdow` 下的明文草稿与诊断。先在 0.1.4 中恢复并另存需要保留的草稿，备份文件，关闭所有窗口。便携版从另一目录打开 0.1.3。安装版先在系统设置中卸载 0.1.4，再安装保留的 0.1.3。出现恢复问题时保留记录，优先使用写入草稿的版本。

实机反馈请记录系统版本、缩放、输入法、程序版本和 SHA、复现步骤、期望与实际结果。无需提供私人文档。
