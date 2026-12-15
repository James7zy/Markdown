# MKD-15 · 链接和本地图片策略版本 1

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-15) · [规格](../specs/mkd-15-resources.md) · [计划](../plans/2026-12-15-mkd-15-resources.md) · [ADR-0014](../adr/0014-markdown-resources.md) · [能力表和用法](../devlog/mkd-15-resources.md)

## 开发与首轮反馈

基线 38a45df。d5dccf7 通过关卡①。ff937f9 接入 CMake、接口空桩及真实解析树测试，9 组均失败。1c1d467 实现链接意图、本地路径校验、分块输入与限额解码。前 9 组和两道常规门禁都通过，仍在关卡②被退回。

独立 web.cpp 和研发 extra.cpp 各自复现网页路径里的全角空格被接受。原校验只覆盖 ASCII 空格、C0 和 DEL。d77914c 细化 R1，a9dcf53 将反例加入常驻测试。6b825e535010d4505e6c96390edbe036ec47d406 检查原始 Unicode 空白和解码后的 C1 控制字符、反斜线，同时逐字节保留中文、已编码的空格和斜线。

## 复跑

环境为 Ubuntu 24.04 x86-64、i5-13400、GCC 13.3、MinGW GCC 13-posix 和 Wine 9.0。开发日志位于 ~/.cache/mkd15-resources-1797335228393。先运行以下命令。

```sh
scripts/build.sh
build/markdow-unit resources_
scripts/test.sh
scripts/test-windows.sh
```

常驻测试从 Markdown 创建节点，包含种子 15014 的 500 个远程图片目标，重复解析决策并统计打开次数。san.sh 以地址和未定义行为检查器及标准库断言重跑专项。extra.sh 还核对 4096 字节、64 个路径分量和 40 MiB 的边界。摘自 red、green、red2、green2、v2-host.log、v2-wine.log、v2-san.log、extra-green。

```text
9 tests, 9 failed
9 tests, 0 failed
10 tests, 1 failed
10 tests, 0 failed
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 239 tests, 0 failed
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
10 tests, 0 failed
[PASS] extra_web_whitespace
[PASS] extra_sizes
2 tests, 0 failed
```

## 关卡②结论

独立复验见 independent2/recheck.sh 与同目录日志。原 web.cpp 的 10 项反例全部拒绝，追加的 144 项 Unicode 和网址检查通过。主机 45 项、资源 10 组、Wine 单测 239 项及冒烟通过。独立适配器一次读满 128 个 64 KiB 块，解码 8192 × 1024 个像素，合计 40 MiB。模拟 1999 ms 成功、2000 ms 超时。16 组故障后的下一张均成功，原文、节点与替代文字未变。种子 151214 的 4096 组目标各跑两次，2018 组允许、2078 组拒绝，结果一致且拒绝的图片没有打开记录。

架构师复核 38a45df 至 6b825e5，R1 至 R4 通过，允许合入 develop。沿用节点、ByteSource 和适配器，Markdown 层无系统依赖。拒绝路径先于文件访问，预算先于申请输出空间，迟到结果不发布。未采集性能数据。

MKD-15 保持进行中。真实文件身份、符号链接与 NTFS 重解析点、系统解码及其内部内存开销需要单独验证。尚未发布 0.1.4 安装包。MKD-23 再验证窗口中的用户手势、过期文档与失败提示。
