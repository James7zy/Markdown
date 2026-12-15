# MKD-15 · Windows 本地图片解码

[Jira](https://hackers7corsair.atlassian.net/browse/MKD-15) · [规格](../specs/mkd-15-images.md) · [计划](../plans/2026-12-15-mkd-15-images.md) · [决定](../adr/0014-markdown-resources.md) · [用法](../devlog/mkd-15-images.md)

## 交付与回归

基线 17c1dce。1c2596c 批准方案，c8e7dab 让主机和 Windows 专项在空实现上失败。fa71806 实现尺寸预检与后台解码，系统组件只接收内存，按类型显式选择 PNG 或 JPEG，实际帧大小匹配后写出预乘像素。FFmpeg 生成 2 × 2 四色 PNG 和 16 × 8 红色 JPEG，固定字节入库，运行测试无需 FFmpeg。

首版在渐进 JPEG 的首个扫描头后就结束了预检。独立复验的第二个扫描头长度超出文件，WIC 拒绝了该图，但头部预检错误通过。65a61cd 细化要求，9fad944 加入 Pillow 10.2 生成的 32 × 16 渐进样本，逐段覆盖边界与全部 512 个输出像素。ba2a359 识别转义和重启标记，检查到最后一个扫描。首次独立任务在给出反例后中断，改由新独立环境接手复验。

Wine 对只剩转义全一字节的基线 JPEG 容错生成了黑图。b6c7ad5 记录基线编码要求。首个测试草稿因 C 字符串在零处截断，未保留终止标记，出现误通过。e6e2858 按显式长度构造并核对结尾，稳定复现。bae18789659c88aa03a5803295a44c0a8fae3023 要求基线扫描含有可构成 Huffman 码字的内容，保留渐进细化位。原来生成 512 个黑色像素的样本现在不产生像素。详见 [T.81 附录 C](https://www.w3.org/Graphics/JPEG/itu-t81.pdf)。

## 复验

环境为 Ubuntu 24.04 x86-64、i5-13400、GCC 13.3、MinGW 13-posix、Wine 9.0、Xvfb。研发日志位于 ~/.cache/mkd15-images-1797336131645。final 工作树固定在 bae1878。命令如下。

```sh
scripts/test.sh
build/markdow-unit raster_
scripts/test-windows.sh
GUI_DISPLAY=119 scripts/test-gui.sh
```

v3-recheck.log 使用独立测试的原始样本。3 × 2 PNG 的透明、半透明和不透明值精确匹配，基线和渐进 JPEG 各 512 像素的每个颜色通道误差不超过 5。缺失、超时、取消、超限、错误扩展名和损坏后重试，原文及节点不变。有效分段但压缩内容损坏的 PNG 通过预检，在实际解码时失败。地址与未定义行为检查器运行 bounds.cpp，按两种格式分别遍历 65536 个长度值。以下摘自 red-win、red2、red3b 和 v3 系列日志。
```text
2 tests, 2 failed
2 tests, 1 failed
3 tests, 1 failed
100% tests passed, 0 tests failed out of 45
neutrality check: PASS
unit: 247 tests, 0 failed
PASS: replacement allocation faults
bench: fingerprint e6420e8688052183, 4 traces PASS for: flat piecetree; planted fault caught
PASS: Windows smoke under Wine
PASS: 65536 segment sizes per format and 8 MiB boundary
PASS 3x2 opaque, clear, 64 and 128 alpha, PBGRA
PASS baseline JPEG all channels x512
PASS progressive JPEG all channels x512
PASS second SOS length exceeds file
PASS document bytes + nodes unchanged
empty.jpg preflight=0 pixels=0 first=0
```

独立复验使用 independent3 工作区。原始图片按字节复核，记录在 probe.log、check.log、restart.log。15 次错误返回后均能立即重试。重复使用同一节点和路径，先收到 Corrupt，换回正确文件后得到 512 个正确像素，恢复异常文件后再次收到 Corrupt。正常纯黑和纯白的基线及渐进 JPEG 各 256 个像素完全一致。另用含重启标记及转义的两份 64 × 24 JPEG 比较 Pillow 输出，最大通道差为 1。

未覆盖 Windows 11 实机系统编解码器差异、性能、内部峰值内存及实际阅读界面。结构和系统解码均通过的图片仍有可能被系统容错处理。本片未增加 HTML 解释器、网络请求、链接启动、窗口模式或公开发行包。

## 关卡②结论

以下摘自 v3-gui.log。在日志根目录下重建 bae1878 的 review3 工作树后，进入该目录，运行 bash ../independent3/run 和 bash ../independent3/verify 可复验。

```text
PASS: 473 steps, 0 failed
PASS: GUI crash, recover, later, truncated prefix, explicit discard and Save As
PASS: real SEH, minimal local crash records, independent recovery and blocked directory
PASS: GUI self-test under Wine
```

独立测试专家和架构师通过 I1 至 I4。独立环境主机 45 项、主机单测 232 项、Wine 单测 247 项，图片专项分别 3 组和 4 组，窗口 473 步及恢复、异常专项通过。评审 17c1dce 至 bae1878，平台代码只进入 Win32 适配器，尺寸预检与预算中立。解码器及流的释放早于输入失效，单图错误没有交付部分缓冲。允许合入 develop。后续在 0.1.4 实际安装版和便携版验证快照、自测与回退。
