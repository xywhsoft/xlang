# dataframe 1.1.0

面向能放入内存的文本记录。适合处理从 CSV、数据库或业务代码取得的行。调用方先完成文件解析，再把各字段作为字符串交给表。

## 汇总已付款订单

在仓库根目录用 PowerShell 运行[订单范例](examples/orders.xl)。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/dataframe/examples/orders.xl
```

程序筛除已取消的订单，仅保留 SKU 和金额，再按 SKU 关联分类。每行依次输出分类、条数和金额。

```text
tea 2 40.00
coffee 1 23.00
```

## 表和分组

```xlang
import dataframe

auto readings = dataframe.Frame(["sensor", "reading"])
readings.append(["west", "-3"])
readings.append(["west", "4.5"])
auto groups = readings.groupBy("sensor", "reading")
assert groups[0].mean == 0.75
```

| 操作 | 约定 |
| --- | --- |
| `Frame(columns)`、`append(fields)` | 至少一列，列名唯一且非空。每行宽度与列数相同。输入数组按值复制 |
| `columns()`、`row(index)`、`column(name)`、`count()` | 取列名、从零计数的行、指定列的副本和总行数 |
| `select(names)`、`filterEqual(name, value)` | 按给定顺序选择列或按精确字符串相等筛选，返回新表 |
| `innerJoin(right, key)` | 按同名键做哈希内连接。先按左表行序，再按对应右表行序输出所有匹配，重复键完整展开。键列只保留一份，其他同名列冲突会报错 |
| `groupBy(key, numericColumn)` | 依键首次出现顺序返回 `Group` 数组。每组有 `key`、`count`、`sum`、`mean`、`minimum`、`maximum` |

文本匹配区分大小写，空字符串是普通文本。数值列拒绝空串、非数值及非有限数。分组求和使用浮点补偿，超出浮点范围会报错。表没有独立的空值或定点金额类型。多对多连接会分配全部输出行。

兼容原来的名称查询及 `mean(data)`、`median(data)`。这两个函数接受逗号分隔的数值，空输入保留返回零的行为。中位数处理全部分量。

## 验收

运行 `python -B tools/check_core_extlibs.py --suite dataframe`，包含原有用例、教学范例、订单汇总、[表行为](test/tables.xl)和[错误处理](test/errors.xl)。
