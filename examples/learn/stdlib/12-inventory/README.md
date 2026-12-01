# 汇总库存文件

[返回标准库路线](../README.md)

读完[命令行参数](../../language/01-start/06_command_line.xl)、[相对导入](../../language/07-modules/01_import_function.xl)和[读取 JSON](../02-json/01_read_field.xl)后，把它们用在同一个工具里。

1. 先读 `stock.json`，找出每条记录的 `quantity`。预先算出结果。
2. 读[程序入口](01_inventory.xl)。入口取出路径，从磁盘载入 JSON，并处理文件或数据错误。
3. 读[库存模块](stock_total.xl)。它检查数据并返回总数，调用者可以决定怎样显示结果。

从仓库根目录进入本课目录。使用当前平台的 xlang 0.6.2，无外部依赖。

```powershell
Set-Location examples/learn/stdlib/12-inventory
../../../../release/win_x64/xl.exe run 01_inventory.xl -- stock.json
```

```sh
cd examples/learn/stdlib/12-inventory
../../../../release/linux_x64/xl run 01_inventory.xl -- stock.json
```

如果从发行目录进入课程，编译器就在四级父目录下，命令开头用 `../../../../xl.exe` 或 `../../../../xl`。

```text
Total units: 10
```

把 `stock.json` 复制为 `practice.json`，增加一条数量为 4 的记录。换用新文件后应得到 `Total units: 14`。再把一条数量改成负数，程序应显示 `Each quantity must be non-negative` 并以状态 1 退出。省略文件参数时程序显示用法并以状态 2 退出。练习结束后可删除 `practice.json`。
