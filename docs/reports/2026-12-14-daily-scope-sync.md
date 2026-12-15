# 2026-12-14 · Windows 个人日用计划同步核对

依据 [ADR-0007](../adr/0007-windows-daily-scope.md) 与 [执行计划](../plans/execution-plan-windows-first.md)，在 [MKD-10](https://hackers7corsair.atlassian.net/browse/MKD-10) 和 [MKD-49](https://hackers7corsair.atlassian.net/browse/MKD-49) 落实范围和出口。对照同步前 72 张工单与写后 MKD-1 至 MKD-80 的 Jira 实际回读，核对范围限于计划数据。本次没有实现功能、生成新包、执行 Windows 测试或发布版本。

## 写入与回读

- 新增 MD-058 至 MD-065，分别对应 [MKD-73](https://hackers7corsair.atlassian.net/browse/MKD-73)、[MKD-74](https://hackers7corsair.atlassian.net/browse/MKD-74)、[MKD-75](https://hackers7corsair.atlassian.net/browse/MKD-75)、[MKD-76](https://hackers7corsair.atlassian.net/browse/MKD-76)、[MKD-77](https://hackers7corsair.atlassian.net/browse/MKD-77)、[MKD-78](https://hackers7corsair.atlassian.net/browse/MKD-78)、[MKD-79](https://hackers7corsair.atlassian.net/browse/MKD-79)、[MKD-80](https://hackers7corsair.atlassian.net/browse/MKD-80)。8 张均为 Task、To Do，已核对标题、所属 Epic、优先级、版本和验收条目。P1 对应 High，P2 对应 Medium。
- 调整 31 张原工单的计划数据，其中 19 张补充正文。原 72 张的标题、父级、经办人及状态未变。保留原标签与历史正文，在前置说明标明修订优先，MKD-49 原验收选项改为通过、不通过或证据不足。核对正文文本、原链接数量和标签集合。
- 补充正文的原工单为 [MKD-10](https://hackers7corsair.atlassian.net/browse/MKD-10)、[MKD-13](https://hackers7corsair.atlassian.net/browse/MKD-13)、[MKD-15](https://hackers7corsair.atlassian.net/browse/MKD-15)、[MKD-16](https://hackers7corsair.atlassian.net/browse/MKD-16)、[MKD-17](https://hackers7corsair.atlassian.net/browse/MKD-17)、[MKD-18](https://hackers7corsair.atlassian.net/browse/MKD-18)、[MKD-19](https://hackers7corsair.atlassian.net/browse/MKD-19)、[MKD-20](https://hackers7corsair.atlassian.net/browse/MKD-20)、[MKD-22](https://hackers7corsair.atlassian.net/browse/MKD-22)、[MKD-23](https://hackers7corsair.atlassian.net/browse/MKD-23)、[MKD-24](https://hackers7corsair.atlassian.net/browse/MKD-24)、[MKD-44](https://hackers7corsair.atlassian.net/browse/MKD-44)、[MKD-46](https://hackers7corsair.atlassian.net/browse/MKD-46)、[MKD-49](https://hackers7corsair.atlassian.net/browse/MKD-49)、[MKD-50](https://hackers7corsair.atlassian.net/browse/MKD-50)、[MKD-51](https://hackers7corsair.atlassian.net/browse/MKD-51)、[MKD-54](https://hackers7corsair.atlassian.net/browse/MKD-54)、[MKD-55](https://hackers7corsair.atlassian.net/browse/MKD-55)、[MKD-57](https://hackers7corsair.atlassian.net/browse/MKD-57)。
- 调整优先级的原工单为 [MKD-16](https://hackers7corsair.atlassian.net/browse/MKD-16) Medium → High、[MKD-17](https://hackers7corsair.atlassian.net/browse/MKD-17) Medium → Highest、[MKD-44](https://hackers7corsair.atlassian.net/browse/MKD-44) High → Highest、[MKD-49](https://hackers7corsair.atlassian.net/browse/MKD-49) High → Highest、[MKD-55](https://hackers7corsair.atlassian.net/browse/MKD-55) High → Highest、[MKD-70](https://hackers7corsair.atlassian.net/browse/MKD-70) Medium → High、[MKD-71](https://hackers7corsair.atlassian.net/browse/MKD-71) Medium → High、[MKD-72](https://hackers7corsair.atlassian.net/browse/MKD-72) Medium → High。优先级体现工作顺序，不替代验收。
- 共 80 张，其中 16 张 Done、15 张 In Progress、49 张 To Do，含 8 个 Epic。没有新建重复 MD 编号。实际进度以后续 Jira 变更为准。

## 目标版本

回读 13 个版本，全部未发布、未归档。每版“相关工作”链接对应交付与验收查询。38 张工单的 Fix versions 和 Target 标签已核对。0.3.x 为后续系列占位，未承诺发布日期。跨版本需求的先行部分见执行计划第 1 节。

| 版本 | Fix versions 对应工单 |
| --- | --- |
| 0.1.0 | 内测基线，关联 MKD-46、50、52，三项继续按后续交付验收 |
| 0.1.1 | [MKD-13](https://hackers7corsair.atlassian.net/browse/MKD-13)、[MKD-16](https://hackers7corsair.atlassian.net/browse/MKD-16)、[MKD-40](https://hackers7corsair.atlassian.net/browse/MKD-40)、[MKD-44](https://hackers7corsair.atlassian.net/browse/MKD-44)、[MKD-64](https://hackers7corsair.atlassian.net/browse/MKD-64) |
| 0.1.2 | [MKD-17](https://hackers7corsair.atlassian.net/browse/MKD-17)、[MKD-38](https://hackers7corsair.atlassian.net/browse/MKD-38)、[MKD-56](https://hackers7corsair.atlassian.net/browse/MKD-56)、[MKD-72](https://hackers7corsair.atlassian.net/browse/MKD-72) |
| 0.1.3 | [MKD-39](https://hackers7corsair.atlassian.net/browse/MKD-39)、[MKD-50](https://hackers7corsair.atlassian.net/browse/MKD-50)、[MKD-55](https://hackers7corsair.atlassian.net/browse/MKD-55)、[MKD-57](https://hackers7corsair.atlassian.net/browse/MKD-57) |
| 0.1.4 | [MKD-15](https://hackers7corsair.atlassian.net/browse/MKD-15)、[MKD-54](https://hackers7corsair.atlassian.net/browse/MKD-54) |
| 0.1.5 | [MKD-23](https://hackers7corsair.atlassian.net/browse/MKD-23) |
| 0.1.6 | [MKD-73](https://hackers7corsair.atlassian.net/browse/MKD-73)、[MKD-74](https://hackers7corsair.atlassian.net/browse/MKD-74)、[MKD-78](https://hackers7corsair.atlassian.net/browse/MKD-78) |
| 0.1.7 | [MKD-75](https://hackers7corsair.atlassian.net/browse/MKD-75)、[MKD-76](https://hackers7corsair.atlassian.net/browse/MKD-76) |
| 0.1.8 | [MKD-77](https://hackers7corsair.atlassian.net/browse/MKD-77)、[MKD-79](https://hackers7corsair.atlassian.net/browse/MKD-79)、[MKD-80](https://hackers7corsair.atlassian.net/browse/MKD-80) |
| 0.1.9 | [MKD-27](https://hackers7corsair.atlassian.net/browse/MKD-27)、[MKD-46](https://hackers7corsair.atlassian.net/browse/MKD-46)、[MKD-47](https://hackers7corsair.atlassian.net/browse/MKD-47)、[MKD-52](https://hackers7corsair.atlassian.net/browse/MKD-52)、[MKD-70](https://hackers7corsair.atlassian.net/browse/MKD-70)、[MKD-71](https://hackers7corsair.atlassian.net/browse/MKD-71) |
| 0.2.0 | [MKD-49](https://hackers7corsair.atlassian.net/browse/MKD-49) |
| 0.3.x | [MKD-18](https://hackers7corsair.atlassian.net/browse/MKD-18)、[MKD-19](https://hackers7corsair.atlassian.net/browse/MKD-19)、[MKD-20](https://hackers7corsair.atlassian.net/browse/MKD-20)、[MKD-22](https://hackers7corsair.atlassian.net/browse/MKD-22)、[MKD-24](https://hackers7corsair.atlassian.net/browse/MKD-24)、[MKD-51](https://hackers7corsair.atlassian.net/browse/MKD-51) |
| 1.0.0 | [MKD-28](https://hackers7corsair.atlassian.net/browse/MKD-28) |

## 依赖核对

保留原有 64 条关系。按双方工单的链接读回核对，现有 77 条 Blocks 和 23 条 Relates。对全部 Blocks 做有向图遍历，无环。关联只作追溯。

**新增 26 条阻塞关系**，箭头由前置指向被阻塞项。

MKD-71 → MKD-46、MKD-70 → MKD-49、MKD-46 → MKD-49、MKD-44 → MKD-50、MKD-56 → MKD-50、MKD-57 → MKD-50、MKD-55 → MKD-50、MKD-17 → MKD-49、MKD-52 → MKD-49、MKD-27 → MKD-49、MKD-72 → MKD-49、MKD-47 → MKD-49、MKD-54 → MKD-74、MKD-15 → MKD-76、MKD-44 → MKD-79、MKD-79 → MKD-80、MKD-23 → MKD-80、MKD-39 → MKD-77、MKD-73 → MKD-49、MKD-74 → MKD-49、MKD-75 → MKD-49、MKD-76 → MKD-49、MKD-77 → MKD-49、MKD-78 → MKD-49、MKD-79 → MKD-49、MKD-80 → MKD-49。

**新增 10 条关联**，不限定交付顺序。

MKD-73 ↔ MKD-23、MKD-74 ↔ MKD-18、MKD-75 ↔ MKD-50、MKD-76 ↔ MKD-24、MKD-77 ↔ MKD-73、MKD-78 ↔ MKD-18、MKD-79 ↔ MKD-22、MKD-80 ↔ MKD-51、MKD-23 ↔ MKD-20、MKD-23 ↔ MKD-24。

MKD-55 先交付保存能力，搜索与取消到 0.1.3 验证。MKD-16 和 MKD-17 先按文件保护与恢复场景试用，整票关闭仍遵守上游验收。MKD-18、19、20、22、24、51 保留后续范围。首版子集分别由解析、阅读、源码编辑与新功能单验收。
