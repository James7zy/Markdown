# MKD-46 · Windows x64 内测 0.1.3

[任务](https://hackers7corsair.atlassian.net/browse/MKD-46) · [执行计划](../plans/execution-plan-windows-first.md) · [Windows 打包规格](mkd-46-windows-package.md) · [0.1.2](../reports/mkd-46-beta-012.md) · [验收矩阵](mkd-13-product-acceptance.md)

## 关卡①

在 Windows 11 x64 上试用后台索引、普通查找和替换。沿用现有 CMake、NSIS、ZIP、脚本和真实控件驱动。检查了适配器及命令模式，本片只组合既有脚本和分发文件，无需新增对象。只交付本机 dist，保留历次版本，不公开发布。阅读模式与界面改版仍按原计划另行交付。

- B1 检查版本、提交、PE、安装器、注册表、主程序、两份说明和哈希。保留说明的 UTF-8 BOM 与 CRLF。明确后台打开和取消、Ctrl+H、预算、一次撤销、手动保存、明文恢复及回退。拦截只改版本号却沿用旧说明的包。
- B2 使用真正安装的应用与从 ZIP 解压的应用。安装版替换中文与表情，核对单次撤销、重做、写盘、重开及异常诊断。便携版覆盖后台首段和替换后异常退出恢复，恢复检查可从空白临时目录独立运行。旧恢复脚本依赖 GUI 门禁预先生成的 preview.md，在打包独立目录会提前失败。修复测试输入来源，保留原始断言。
- B3 在一次性前缀从 0.1.2 原位升级到 0.1.3 再卸载回退，验证文档、已有记录、草稿和版本。保留安装占用、卸载和文件关联检查。验证实际交付字节，不能只重编一次当作最终验收。
- B4 scripts/test.sh、scripts/test-windows.sh、scripts/test-gui.sh、scripts/package-windows.sh 和独立验收。记录上一版及交付版校验结果，实机反馈另记。签名、Windows 原生构建、NTFS、输入法、DPI、响应时间及五秒恢复目标未验证前保留缺口。
