# 汇总 JSON Lines 工单

[返回标准库路线](../README.md)

将同一份工单数据分成几步处理。先在内存中计算，再读[配套文件](tickets.jsonl)。总共三条，其中两条开放，最后的比例保留一位小数。

## 从状态到比例

先数数组里的 `open`，再用 [JSON Lines](../02-json/04_parse_json_lines.xl) 读出同样的状态。计算比例时用到[百分比格式](../01-text/09_format_percentage.xl)。想一想，增加一条关闭工单后，分子和分母各怎样变化？

- [数出三个状态里有几个开放工单](02_count_open.xl)
- [逐行解析工单并读取状态](03_read_status_lines.xl)
- [计算开放比例并处理空输入](04_report_percentage.xl)
- [用内存中的工单数据核对统计结果](07_report_in_memory.xl)

## 找出第一条有问题的记录

JSON 语法有效的记录也可能缺少状态，或者写成了未支持的值。用下面两个练习分别检查字段和记录编号。

- [区分缺少字段、类型错误和未知状态](05_validate_status.xl)
- [报告第一条无法识别的记录编号](06_locate_bad_status.xl)

## 汇总文件

[完整程序](01_ticket_report.xl)把单条检查放进 `ticketStatus`，把显示规则放进 `openShare`。在 `main` 中读文件，逐条计数，最后打印完整报告。遇到错误时，程序会指出出错的记录，跳过整份报告。

从仓库根目录进入本课目录。需要同目录的工单数据。

```powershell
Set-Location examples/learn/stdlib/16-jsonl-report
../../../../release/win_x64/xl.exe run 01_ticket_report.xl -- tickets.jsonl
```

```sh
cd examples/learn/stdlib/16-jsonl-report
../../../../release/linux_x64/xl run 01_ticket_report.xl -- tickets.jsonl
```

如果从发行目录进入课程，编译器路径用 `../../../../xl.exe`（Windows）或 `../../../../xl`（Linux）。

```text
Total tickets: 3
Open tickets: 2
Open share: 66.7%
```

复制一份数据为 `practice.jsonl`，追加一行 `{"subject":"Review notices","status":"closed"}` 并用新文件运行。预期总数为 4、开放数为 2、占比为 50.0%。再把第二条工单的状态改成 `pending`，程序会指出第 2 条记录并以状态 1 退出。删掉一行 JSON 的右花括号也会以状态 1 退出。

省略文件参数或使用不存在的路径时，程序以状态 2 退出。空文件或全部关闭的工单，占比均为 0.0%。当前发行版的百分比格式会把零显示成 `000.0%`，报告对零占比统一使用 `0.0%`。练完可以删除数据副本。
