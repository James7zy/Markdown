# MKD-55 · 保存时显式报告读取失败

关联 [MKD-55](https://hackers7corsair.atlassian.net/browse/MKD-55)、MKD-50、[ADR-0003 §5](../adr/0003-byte-source-and-absolute-memory-budget.md)、[ADR-0007](../adr/0007-windows-daily-scope.md)。0.1.1 数据完整性阻塞，关卡① 由架构师批准。

## 触发与目标

Linux 上打开 131072 个 x，外部截短为 ext，再按窗口当前的长度判断逻辑另存。实际返回成功，另存目标变成 131072 个 NUL。对目标做版本核对也拦不住源字节读取失败。必须让保存调用者获得明确的失败结果，中止替换且保留未保存编辑。

## 设计

在 L2 TextBuffer 上提供 `bool read_exact(uint64_t offset, std::span<char> out) const`。调用方仅在成功时消费 out。已完整驻留的实现可由 read 的结果长度判定成功。Piece Tree 用已有的区间遍历、缓存和新增内容区，同时传播读取状态。普通 read 仍返回拥有型副本，避免改变依赖返回长度的导航、查询和视图行为。Win32 窗口将 read_exact 结果直接传给 save_file，借用现有错误与临时文件清理路径。

GoF 复核沿用 TextBuffer 的多态接口及平台保存回调。直接复用当前读缓存，不引入状态单例、装饰器或全局错误标志。一次读取失败不污染下一次。

## 验收

- R1 对两种缓冲区检查空读、EOF 后读取、整数溢出、合法 NUL 字节及跨块中文、CRLF、增删、撤销重做。断言读到的字节等于预期。
- R2 读取第一块、中间块、尾块失败均须返回 false，不能靠最后一次读成功掩盖前面的错误。允许重试，确认读回全部原始字节。
- R3 临时文件已经写入一块时再注入源读取失败。实际 save_file 返回 Read，目标原样保留，目录无残留，编辑历史可撤销且可重试。窗口自检模拟外部截短后另存，检查备选目标、原件、dirty、标题和错误提示。
- R4 `scripts/test.sh`、`scripts/test-windows.sh`、`scripts/test-gui.sh` 通过，独立测试专家复验。

## 边界

本片不解决源文件被同长度原地修改后仍可成功读取、用户重载决策和窗口版本绑定。后续接入稳定底本时，外部截短后另存应成功导出原有编辑内容，需相应更新窗口断言，保留 R2 和 R3 底层读取失败测试。真实 Windows 仍单独验收。
