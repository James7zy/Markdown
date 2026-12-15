# MKD-82 · 草稿会话的唯一所有权

[质量任务](https://hackers7corsair.atlassian.net/browse/MKD-82) · [上片反例](../reports/mkd-17-window-recovery.md) · [ADR-0009](../adr/0009-local-recovery-journal.md)

8dda74d 引入共享状态，让最后一个只读视图保持认领。对象因此也可隐式复制，未来两个会话对象可能同时操作同一记录，或因赋值提前释放另一份认领。

## 验收

1. DraftFile 对象不能复制构造或复制赋值。DraftFile::Handle 可移动构造和移动赋值。
2. 保持最后一个字节视图的独占权，读者全部退出后可以重新认领仍存在的记录，已删除的记录不可再恢复。
3. 旧提交确实允许两种复制，候选均在编译时拒绝。只检查 unique_ptr 或检查函数返回值会漏掉对象本身。

架构师关卡①批准。沿用现有工厂和唯一句柄，在类型上删除两个复制操作。共享生命周期只供已有只读视图延长独占权，无需原型复制或新代理。保持存储格式、界面、核心与 ABI 布局不变。此片不扩展恢复策略或作性能承诺。

主机及 Wine 单元测试，scripts/test.sh、scripts/test-windows.sh、独立验收及 scripts/check-gui-recovery.sh 重启专项。使用私有目录。
