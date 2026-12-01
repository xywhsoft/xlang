# 汇总 JSON Lines 工单

[返回标准库路线](../README.md)

先运行[读取 JSON Lines](../02-json/04_parse_json_lines.xl)和[格式化百分比](../01-text/09_format_percentage.xl)，再用这两项能力统计一份小型工单文件。读一遍 [tickets.jsonl](tickets.jsonl)，算出开放中的工单占比。然后运行[报告程序](01_ticket_report.xl)核对。

从仓库根目录进入本课目录。需要 xlang 0.6.2 和同目录的工单数据。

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
