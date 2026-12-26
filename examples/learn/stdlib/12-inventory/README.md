# 汇总库存文件

[返回标准库路线](../README.md)

同一份库存有 3 份茶和 7 份米。先算出总数，再逐步把数据从代码移到 [stock.json](stock.json)。前八个小练习可以独立运行，已学过的步骤可跳过。

## 从两个数字到任意多条数据

先看变量，接着看[数组遍历](../../language/04-data/04_iterate_array.xl)。第三课把循环放进函数里，不同输入就可以复用同一段计算。

- [把两种商品的数量相加](02_add_two_counts.xl)
- [用循环观察合计怎样变化](03_running_total.xl)
- [把合计写成可重复调用的函数](04_total_function.xl)

**动手试一试**　给数组加上第三个数量 4。循环中的小计应依次为 3、10、14。再用空数组调用合计函数，结果应是 0。

## 让记录带上名称

从[字典](../../language/04-data/05_dict_keys.xl)里取字段，再读两条记录。前两课的记录直接写在代码中，第三课换成 JSON 文本。第一课只取出茶的数量 3，后两课的总数都应是 10。

- [从一条带名称的记录中取出数量](05_read_stock_row.xl)
- [从多条记录中只累加数量](06_total_rows.xl)
- [让 JSON 文本提供相同的两条记录](07_parse_stock.xl)

## 给输入加上检查

复习[相对导入](../../language/07-modules/01_import_function.xl)和[捕捉输入错误](../../language/05-errors/01_catch_value_error.xl)。读[库存模块](stock_total.xl)时先看检查顺序，外层应为数组，每条记录应为对象，并且包含非负整数数量。

- [用库存模块验证并合计一组数据](08_reuse_stock_module.xl)
- [逐个验证不合格的库存输入](09_invalid_stock.xl)

**动手试一试**　比较 `{"quantity":4}` 和 `{"quantity":"4"}`。后者能通过 JSON 语法检查，但库存模块会拒绝字符串数量。

## 完整程序

[程序入口](01_inventory.xl)从[命令行参数](../../language/01-start/06_command_line.xl)取得文件名。读文件、解析 JSON，再调用前面用过的 `stockTotal`。

从仓库根目录进入本课目录。使用当前平台的 xlang，无需额外扩展。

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
