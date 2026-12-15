# MKD-44 · 条件保存如何判断冲突

[验收报告](../reports/mkd-44-file-version.md) · [接口规格](../specs/mkd-44-file-version.md) · [原子保存](mkd-44-save.md)

## 调用方式

这是平台接口。窗口尚未传入预期版本，用户暂时看不到冲突提示。打开文件时读取版本，确认加载前后版本一致再绑定到文档。之后把该版本交给保存接口。现有三参数调用依旧保留原来的行为。

```cpp
const auto expected = platform::file_version(path);
// Keep this version with the loaded document until the next successful save.
const auto result = platform::save_file(path, size, read, expected);
```

预期不存在时只能新建。版本不可确定时不允许写入。收到 Conflict 要保留当前内容和旧版本，提示重新加载或另存到其他位置。不要在重试前自动改成磁盘上的最新版本，否则会放过本应阻止的覆盖。

## 原理

```mermaid
flowchart LR
  V["核对文件版本"] -->|一致| T["同目录临时文件分块写入并刷盘"]
  T --> R["再次核对"]
  R -->|原本不存在| C["排他新建"]
  R -->|原本存在| M["替换目标"]
  V -->|冲突| F["停止保存"]
  R -->|冲突| D["删除临时文件"] --> F
```

同一文件可以有不同的路径。POSIX 比较设备号和 inode，Windows 比较卷序列号和文件索引。判断同一版本还要比较文件长度与修改时间。这样即便新文件保留了原大小与时间，也能通过身份区分。文件时间精度取决于文件系统。

保存前检查能跳过无谓的全文写出，刷盘后复查能发现写入中途发生的变化。POSIX 为新文件用 link 创建目录项，Windows 首次移入不带覆盖标志。已有文件仍沿用原有替换机制，Windows 在每种替换回退前复核。

## 复验

执行 `scripts/test.sh`、`build/markdow-unit save_version` 和 `scripts/test-windows.sh`。用例在第二个 1 MiB 分块的读取回调中改写或新建目标，检查错误类型、外部字节及目录内文件数。当前能力覆盖元数据可见的变化。已有文件在最终核对和替换系统调用之间仍有竞争窗口。

## 路径保护

不存在的文件名只有在父目录可用时才允许新建。目录形式的路径在 Windows 规范化之前检查。Linux 用目录描述符创建、清理和替换文件，最终还要核对目录未被换掉，并拒绝用新符号链接替换原件。Windows 在条件保存期间持有路径各级目录的句柄，防止目录被改名后无法按原路径清理临时文件。这会在保存期间暂时限制其他程序移动这些目录。目标路径为指向其他文件的 Windows 重解析链接时，条件保存拒绝直接替换链接。
