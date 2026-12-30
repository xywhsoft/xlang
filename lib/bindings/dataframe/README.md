# dataframe 1.11.0

面向能放入内存的文本记录。可直接读写 CSV、TSV，或从数据库和业务代码逐行构造。分隔文件读写使用运行目录的 `csv` 1.0.0。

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

## 导入 CSV 和导出 TSV

[销售报表范例](examples/delimited.xl)读入含逗号的商品名和未付款订单，按门店汇总已付款金额，输出制表符分隔的报表。下面的代码保留了空字符串和缺失值的区别。

```xlang
import dataframe

auto orders = dataframe.parseCsv("商品,备注\n茶,\n水,NA\n牛奶,\"今天,下午\"\n", missing="NA")
assert orders.value(0, "备注") == "" and orders.isMissing(1, "备注")
string tsv = dataframe.toCsv(orders, delimiter="\t", missing="NA")
auto copyTable = dataframe.parseCsv(tsv, "\t", "NA")
assert copyTable.value(2, "备注") == "今天,下午" and copyTable.isMissing(1, "备注")
```

- `readCsv(filename, delimiter=",", missing=null, columns=[], maxRows=1000000, maxInput=268435456)` 从 UTF-8 文件逐行读入内存表。`parseCsv(text, ...)` 从已有字符串读取。支持 UTF-8 BOM、引号转义和跨行字段。默认首条记录是表头。读取无表头数据时指定 `columns=["id", "price"]`，第一条记录即为数据。列名必须非空且唯一，每条记录的字段数必须与列数一致。
- `toCsv(table, delimiter=",", missing=null, header=true, bom=false, newline="lf", maxOutput=536870912)` 返回字符串。`writeCsv(table, filename, ...)` 按行写入临时文件，成功后替换目标。指定 `header=false` 可省略表头，`bom=true, newline="crlf"` 可生成带 BOM 和 CRLF 换行的文件。制表符分隔时指定 `delimiter="\t"`。
- 默认按文本读入所有字段，写出含 null 的表必须指定 `missing`。显式指定后，读入时与该标记完全相同的字段转为 null，引用过的字段也一样。导出时若已有文本与标记相同会报错，避免重新读入时丢失信息。缺失标记不用于列名。
- `maxRows` 限制数据行数，不计表头，0 表示仅允许空表。输入和输出字节限额传 0 可取消对应限制。仍受 csv 库的字段数、字段长度和中间缓冲限制。字段不能含 NUL。列名、宽度或标记错误抛出 ValueError，CSV 格式错误抛出 CsvError，超限抛出 RangeError。文件错误向上传播。见[边界与失败保留测试](test/delimited.xl)。

## 缺失值和外连接

[库存范例](examples/inventory.xl)把订单与库存按 SKU 做全外连接。没有库存记录的商品保留订单，没有订单的商品保留库存。已录入的空字符串保持为空。下面的例子也说明了如何区分这三种情况。

```xlang
import dataframe

auto orders = dataframe.Frame(["sku", "order"])
orders.append(["tea", "A"])
orders.append(["milk", "B"])
auto stock = dataframe.Frame(["sku", "quantity"])
stock.append(["tea", ""])
stock.append(["lemon", "3"])
auto result = orders.join(stock, "sku", "outer", maxRows=1000)
assert result.value(0, "quantity") == ""
assert result.isMissing(1, "quantity")
assert result.value(2, "order", "无订单") == "无订单"
assert result.value(2, "sku") == "lemon"
```

用 `appendNullable(["A", null])` 显式写入缺失值。取值方式如下。

| 操作 | 缺失时的行为 |
| --- | --- |
| `at(index, name)`、`isMissing(index, name)` | 分别返回可空字符串和是否为 null |
| `nullableRow(index)`、`nullableColumn(name)` | 返回保留 null 的数组副本 |
| `value(index, name)`、`row(index)`、`column(name)` | 默认抛出 ValueError，可用末尾参数 `missing="未知"` 显式指定替代文本 |
| `filterMissing(name)`、`dropMissing(names)` | 前者保留该列缺失的行，后者只保留所列字段都存在的行。普通 `filterEqual` 跳过 null |
| `fillMissing(name, value)` | 替换指定列的 null，保留空字符串及其他已有内容 |
| `fill(name, method)` | 见下方五种策略 |

`ffill` 按行序沿用前值，保留开头连续缺失。`bfill` 沿用后值，保留结尾连续缺失。`zero` 填入文本 0。`mean` 用非缺失数值的平均值填补。`interpolate` 根据行位置对两个已知数值之间的缺失项做线性插值，首尾不外推。后两者会检查所有非缺失项能否解析为有限数，全列缺失时保持缺失。填补、筛选、投影和连接均返回新表。

## 连接规则

用 `join(right, key, how="inner", maxRows=-1)` 指定一个同名键，或 `joinOn(right, ["site", "sku"], how="inner", maxRows=-1)` 指定多个同名键。重复键完整展开。键中任一项为 null 时不匹配，空字符串可以与空字符串匹配。输出先保留左表列，再追加右表非键列。右侧独有的记录会保留右表键值。其他同名列冲突抛出 ValueError。

| how | 输出顺序 |
| --- | --- |
| `inner` | 按左表行序，为每个左行按右表行序输出所有匹配 |
| `left` | 同上，额外保留未匹配左行 |
| `right` | 按右表行序及匹配左行的顺序，保留未匹配右行 |
| `outer` | 先输出左连接结果，再按原顺序追加未匹配右行 |
| `semi`、`anti` | 分别保留有匹配或无匹配的左行，每个左行最多一次，输出只含左表列 |
| `cross` | 用 `crossJoin(right, maxRows=-1)` 或空键列表调用，按左行、右行顺序输出全部组合 |

连接会在内存中生成全部结果。预计行数较大时可设非负 `maxRows`，超过上限抛出 ValueError，不返回部分结果。默认 -1 表示不设上限。

## 按时间关联生效记录

[校准范例](examples/calibration.xl)为每条读数找出同一站点当时生效的校准。两个表都可以乱序，结果按左表原始顺序每行输出一次。

```xlang
import dataframe

auto readings = dataframe.Frame(["site","tick"])
readings.append(["北站","15"])
readings.append(["北站","8"])
auto history = dataframe.Frame(["site","start","offset"])
history.append(["北站","16","2"])
history.append(["北站","10","1"])
auto result = readings.asOfJoin(history,"tick","start",by=["site"],tolerance=5)
assert result.value(0,"start") == "10" and result.value(0,"offset") == "1"
assert result.isMissing(1,"offset")
```

`asOfJoin(right, on, rightOn="", by=[], direction="backward", tolerance=-1, allowExact=true)` 使用同一单位的有符号 64 位整数时间。可用负数和带首尾空白的整数，空字符串、小数、日期文本或越界值抛出 ValueError。缺少时间或任一分组值时不匹配，分组值为空字符串时可以匹配。分组列须在两表同名，且不得重复或包含时间列。

| direction | 选择规则 |
| --- | --- |
| `backward` | 不晚于左表时刻的最后一条，重复时刻取原表末行 |
| `forward` | 不早于左表时刻的第一条，重复时刻取原表首行 |
| `nearest` | 时间差绝对值最小，等距或同刻按 backward 的规则选取 |

设 `allowExact=false` 时跳过全部同刻记录。`tolerance` 是允许的最大时间差，包含边界，-1 不限。右表按组建立索引，乱序组在首次查询时排序，再用二分查找定位。输出在全部左列之后追加右表的非分组列，未匹配时填 null。`rightOn` 省略时使用 `on`。时间列同名时右侧加 `_right` 后缀，仍有重名则抛出 ValueError。

## 合并多批数据并去重

两家店的订单号可能相同。合并补录文件时，按店名和订单号保留最后一次出现的记录。

```xlang
import dataframe

auto first = dataframe.parseCsv("店名,订单,金额\n南店,A,20\n北店,A,8\n")
auto second = dataframe.parseCsv("订单,金额,店名,备注\nA,22,南店,更正\nB,5,南店,\n")
auto joined = first.concat(second, "outer")
auto current = joined.dropDuplicates(["店名","订单"], keep="last")
assert current.count() == 3 and current.isMissing(0,"备注")
assert current.value(1,"金额") == "22" and current.value(2,"备注") == ""
```

- `concat(other, how="strict", maxCells=-1)` 按列名对齐，先放本表的行，再放另一张表的行。默认要求列名集合相同，允许列顺序不同。`outer` 保留所有列，在本表列之后按顺序追加新列，无法对应的值填 null。`inner` 只保留共有列，按本表列序排列。没有共有列时不能使用 `inner`。非负的 maxCells 限制输出行数乘列数，超限抛出 `ValueError`。
- `duplicated(keys=null, keep="first")` 给出与原始行对应的布尔数组。true 表示该行会被 `dropDuplicates` 删除。省略 keys 时比较所有列，也可以指定一组非空且不重复的列名。按原始文本比较，`"01"` 和 `"1"` 分开计，缺失值相互匹配，空字符串另算。
- `dropDuplicates(keys=null, keep="first")` 返回新表。每组取第一行、最后一行或整组删除分别使用 `first`、`last`、`none`，只有一条的记录始终保留。结果按保留行在原表中的位置排列。若要取时间最新的记录，请先按时间升序排列。
- 原表不变。合并时列序相同的行共享内部只读数据。去重逐行构造键，需要为不同的键保存行号，并为每行保存一个标记。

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
| `innerJoin(right, key)` | 沿用原有单键内连接接口，等价于 `join(right, key, "inner")` |
| `groupBy(key, numericColumn, skipMissing=false)` | 键或数值缺失时默认报错，传入 true 跳过缺失行。依键首次出现顺序返回 `Group` 数组。每组有 `key`、`count`、`sum`、`mean`、`minimum`、`maximum` |

文本匹配区分大小写，空字符串是普通文本。数值列拒绝空串、非数值及非有限数。分组求和使用浮点补偿，超出浮点范围会报错。表没有定点金额类型。

兼容原来的名称查询及 `mean(data)`、`median(data)`。这两个函数接受逗号分隔的数值，空输入保留返回零的行为。中位数处理全部分量。

## 多列分组与汇总

`frame.aggregate(keys, measures)` 返回一个新表，可以继续排序、筛选或与其他表连接。例如按门店和日期汇总订单，已付款笔数只计算有金额的订单。

```xlang
import dataframe

auto sales = dataframe.Frame(["shop", "day", "amount", "product"])
sales.append(["西店", "周三", "8.5", "绿茶"])
sales.appendNullable(["西店", "周三", null, "红茶"])
sales.append(["西店", "周三", "12", "绿茶"])
sales.append(["东店", "周三", "7", "红茶"])
auto totals = sales.aggregate(["shop", "day"], [
    dataframe.Measure("count", name="orders"),
    dataframe.Measure("count", "amount", "paid"),
    dataframe.Measure("sum", "amount", "revenue"),
    dataframe.Measure("nunique", "product", "kinds")])
auto top = totals.sort("revenue", numeric=true, descending=true)
assert top.count() == 2 and top.value(0, "shop") == "西店"
assert top.value(0, "orders") == "3" and top.value(0, "paid") == "2"
assert top.value(0, "revenue") == "20.5" and top.value(0, "kinds") == "2"
```

- `Measure(operation, column="", name="")` 定义一个指标。缺省结果列名是操作名和输入列名以下划线连接，例如 `sum_amount`。不指定输入列的 `count` 默认名为 `count`。结果先放分组列，再按给定顺序放指标。分组列名不能重复，指标至少一个，结果列名必须唯一。
- 分组键按文本精确匹配，缺失键也参与分组。两个缺失键归入同一组，缺失与空字符串分开。输出组按首次出现排列。空表按列分组得到空表。传入 `[]` 作为分组键时对全表做一次汇总，即使没有记录也返回一行。
- 不指定列的 `count` 计算行数。指定列后，`count` 只计非缺失值，`nunique` 计算非缺失文本的不同取值数，`first` 和 `last` 按输入顺序取首尾非缺失文本。空字符串是有效文本，`"0"` 和 `"0.0"` 在去重时不同。
- `sum`、`mean`、`min`、`max` 都按数值计算，跳过缺失值，遇到非法数值报错。结果用 17 位有效数字格式保存，继续排序时指定 `numeric=true`。一组中某列全部缺失时，该列的计数与去重数为零，其余指标为缺失。
- 按行扫描一次，相同列的多个指标共享解析与累计。内存主要随组数和使用的列数增长，去重还需存储每组对应列的不同文本。只需要单列分组的五个数值统计时仍可使用原有的 `groupBy`。

## 长表和宽表互转

[门店销售范例](examples/weekly.xl)先按日期和门店求和，再把门店展开成列。某日没有该店的记录，对应单元格就为空缺。要导回逐笔汇总格式，可用 `melt` 将这些列展开成行。

- `pivot(keys, variable, value, maxCells=-1)` 以 keys 的组合作为行标识，以 variable 列的内容作为输出列名，以 value 列的内容填充单元格。分组和新列分别按首次出现的次序排列。分组键的缺失值可以相互匹配，空字符串另算一组。新列名不允许缺失、为空或与键列同名。
- 每个键和新列名只能出现一次，缺失值也占一个位置。重复时报错，需要合并时先调用 `aggregate`。未出现的组合和显式缺失值在宽表里都表示为 null。非负 maxCells 限制输出行数乘总列数，含键列，不含表头。稀疏输入可能展开为很大的表，建议根据可用内存设置上限。
- `melt(keys, columns, variable="variable", value="value", dropMissing=false, maxRows=-1)` 先按输入行顺序，再按 columns 顺序展开。结果保留键列，并追加两列，分别记录原列名和原值。设 dropMissing 为 true 时只跳过缺失值，保留空字符串。非负 maxRows 限制实际输出行数。
- 两种操作均返回新表，输入列名必须存在且不能重复使用。keys 可为空。无键且无数据时，`pivot` 因没有输出列而报错。列名冲突、重复单元格、无效上限和超限均抛出 `ValueError`。

## 稳定排序与分页

单列排序使用 `frame.sort(name,numeric=false,descending=false,nullsFirst=false)`。按文本升序排列，缺失值放最后。设为数值排序时先按有限浮点数解析每个非缺失单元格，空字符串和非法数值会报错。文本排序区分大小写，按原文比较，不按语言习惯折叠。数值相等时保留原来的字符串和输入次序。

用 `orderBy(keys,limit=-1,offset=0)` 为每列指定独立的排序规则。下例先按门店升序，同店内再按销售额从高到低排列，只取前两行。

```xlang
import dataframe

auto sales = dataframe.Frame(["shop","amount","order"])
sales.append(["West","12","W"])
sales.append(["East","2","A"])
sales.appendNullable(["East",null,"B"])
sales.append(["East","10","C"])
auto page = sales.orderBy([dataframe.SortKey("shop"),
                           dataframe.SortKey("amount",numeric=true,descending=true)],limit=2)
assert page.value(0,"order") == "C" and page.value(1,"order") == "A"
assert sales.value(0,"order") == "W"
```

- 排序返回新表。缺失值位置由每个 SortKey 的 nullsFirst 单独决定，降序不会翻转缺失值规则。若前一列的值相等或都缺失，继续比较下一列。
- offset 从 0 开始，limit 为 -1 时取剩余全部行。limit 为 0 或起点在末尾之后时返回保留列名的空表。空排序键列表、同列重复、列不存在、offset 为负或 limit 小于 -1 会报错。
- 先校验全部排序列，再对行号做稳定归并排序，最后截取页面。输入有 n 行、k 个排序键时，最多做 O(k × n × log n) 次字段比较，额外保存 O(k × n) 个字段引用和已解析数值。即使只取一页也需要校验其他行的数值。

## 分组排名

`rankBy(keys, output, method="rank", partitionBy=null)` 根据一个或多个 SortKey 计算每行在组内的位置，返回追加结果列的新表。原始行序保持不变。省略分组列或传空数组时全表为一组。分组使用原始文本，缺失值和空字符串分开。

[门店销售榜](examples/leaderboard.xl)按销售额降序为每家店独立排名。东店的两名销售员并列第一，下一名为第三。用 `filterEqual` 选出所有第一名时，两名并列者都会保留。

```xlang
import dataframe

// 同店销售额相同时并列，保留导入时的行序。
auto sales = dataframe.Frame(["门店","姓名","销售额"])
sales.append(["东店","小林","90"])
sales.append(["西店","小齐","86"])
sales.append(["东店","小贺","120"])
sales.append(["东店","小康","120.0"])
array<dataframe.SortKey> keys = [dataframe.SortKey("销售额",numeric=true,descending=true)]
auto places = sales.rankBy(keys,"名次",partitionBy=["门店"])
assert string.join(places.column("名次"),",") == "3,1,1,1"
auto leaders = places.filterEqual("名次","1")
assert string.join(leaders.column("姓名"),",") == "小齐,小贺,小康"
```

| method | 规则 | 四行中前两行并列时的结果，按排序后次序列出 |
| --- | --- | --- |
| `rank` | 并列者取相同名次，占用后续名次 | 1、1、3、4 |
| `dense_rank` | 每个不同的排序值组合占一个名次 | 1、1、2、3 |
| `row_number` | 每行独立编号，并列时按输入顺序 | 1、2、3、4 |
| `percent_rank` | (rank − 1) / (组内行数 − 1)，单行组为 0 | 0、0、2/3、1 |
| `cume_dist` | 截至当前并列段末尾的行数占全组的比例 | 0.5、0.5、0.75、1 |

所有排序列都相等时才并列。数值键中 `120` 与 `120.0` 相等。缺失值参与排名，按各列的 nullsFirst 确定位置。同列两项都缺失时继续比较下一列。两种比例按 17 位有效数字写入。输出名须非空且未使用。只对组内行号做稳定排序，临时缓冲区由各组复用。

## 时间序列与分组窗口

`Frame.window(column, operation, output, periods=1, minPeriods=-1, ddof=1, partitionBy=null)` 返回追加一列的新表。按输入顺序计算，保留原表所有行。处理时间序列时，先按时间排好序。下面的两个测站交错采样，各自独立计算。

```xlang
import dataframe

auto readings = dataframe.Frame(["station", "value"])
readings.append(["北", "18"])
readings.append(["南", "30"])
readings.append(["北", "22"])
readings.appendNullable(["南", null])
readings.append(["北", "24"])
auto rolling = readings.window("value", "rolling_mean", "average", 2, partitionBy=["station"])
assert rolling.isMissing(0, "average") and rolling.isMissing(3, "average")
assert rolling.value(2, "average") == "20" and rolling.value(4, "average") == "23"
auto changes = rolling.window("value", "diff", "change", partitionBy=["station"])
assert changes.value(2, "change") == "4" and changes.value(4, "change") == "2"
assert readings.columns().length == 2 and changes.count() == 5
```

- `partitionBy` 是分组列名列表，省略或空列表表示全表一个分组。同一组内按出现次序计数。分组键保留缺失值与空字符串的区别。输出列名须非空且未使用。
- `rolling_mean`、`rolling_sum`、`rolling_std`、`rolling_min`、`rolling_max` 使用当前行和之前至多 `periods - 1` 行。缺失值占窗口位置，计算时跳过。默认需有 `periods` 个有效值，可把 `minPeriods` 设为 1 到窗口宽度之间的整数。数量不足时输出缺失。标准差以有效数量减去 `ddof` 为分母，默认 1 表示样本标准差，0 表示总体标准差。分母不为正时输出缺失。
- `rolling_count` 统计行窗口内非缺失值数量，允许文本列。默认不要求最少有效值，可将 `minPeriods` 设为 0 到窗口宽度之间的整数。
- `cumsum`、`cumprod`、`cummin`、`cummax` 从组内第一行开始累计。遇到缺失值时该行保留缺失，后续继续计算。这四项使用默认的 `periods=1`。
- `shift` 返回相隔 `periods` 行的原始文本。正数表示之前的行，负数表示之后的行，0 表示当前行。`diff` 用当前值减去参照值。`pct_change` 返回差值与参照值之比，例如从 10 到 12 返回 0.2 对应的浮点数。参照值为零时变化率缺失。越界或缺少所需值时结果缺失。
- 数值运算只接受有限数，结果按 17 位有效数字写入。滚动窗口按块合并前缀和后缀统计量，每行参与常数次累计。分组和结果索引的额外空间随行数线性增长。结果表还需要复制原始行。

## 按时间跨度滚动统计

[测站范例](examples/interval.xl)将两个测站的乱序读数分别按过去 5 分钟汇总。窗口内的记录数量可以变化。下面的两条 7 分钟读数使用同一个窗口，恰好 5 分钟前的记录在左边界上，默认不计入。

```xlang
import dataframe

auto data = dataframe.Frame(["minute","temp"])
data.append(["7","24"])
data.append(["2","11"])
data.append(["4","18"])
data.append(["7","21"])
auto means = data.timeWindow("temp","rolling_mean","avg","minute",5)
assert means.value(0,"avg") == "21" and means.value(3,"avg") == "21"
auto counts = data.timeWindow("temp","rolling_count","n","minute",5,closed="both")
assert counts.value(0,"n") == "4"
```

`timeWindow(column, operation, output, on, span, closed="right", minPeriods=-1, ddof=1, partitionBy=null)` 追加结果列并保持原行序。时间列 `on` 使用有符号 64 位整数，正整数 `span` 与它使用相同单位。对时间为 t 的一行，`closed` 决定如何处理两端。

| closed | 纳入的时间区间 |
| --- | --- |
| right | (t − span, t] |
| left | [t − span, t) |
| both | [t − span, t] |
| neither | (t − span, t) |

- 支持 `rolling_sum`、`rolling_mean`、`rolling_std`、`rolling_min`、`rolling_max` 和 `rolling_count`。前五项默认至少要有 1 个有效数值，标准差还要求有效数量大于 `ddof`。计数支持任意文本，空字符串计入，null 跳过，空窗口默认返回 0。
- 可以设置 `minPeriods` 指定最少有效值个数，数量不足时返回缺失。只有计数允许设为 0。时间缺失的记录不参与任何窗口，自身结果为缺失。非空时间必须是合法整数。可按多列分组，分组键的 null 和空字符串各自独立。
- 每组时间已有序时直接扫描，乱序时先按时间及原始行号排序。所有同一时间的记录共用一次统计。左端移过样本时使用预先累积的后缀，避免反复扣除已过期的读数。每条记录至多累积两次，扫描为 O(n)，需要排序时总时间为 O(n log n)，额外空间 O(n)。

## 验收

运行 `python -B tools/check_core_extlibs.py --suite dataframe` 检查源码、教学范例、订单与库存、[缺失值](test/missing.xl)、[连接](test/joins.xl)、[表行为](test/tables.xl)和[错误处理](test/errors.xl)。[排序测试](test/order.xl)检查空表、并列、缺失、非法输入和分页边界。[分组测试](test/aggregate.xl)检查缺失键、文本去重、空表、补偿求和与异常。[长宽表测试](test/reshape.xl)覆盖含缺失值的复合键、重复单元格、输出限制及往返。[排名测试](test/rank.xl)检查并列、单行组、空表、重复键、非法输入和缺失值。SQLite 对照使用 151 行记录，按全表、单列分组与复合分组分别计算五种排名，逐行核对 2,265 个结果。[合并和去重测试](test/duplicates.xl)覆盖重排列、空表、复合键、嵌入的零字节、三种保留方式和输出限制。另用 SQLite 的 UNION ALL 与分组窗口核对合并行、重复标记和保留顺序。其余 SQLite 对照覆盖全表和多列汇总、单键与复合键连接、笛卡尔积和多列排序，逐行比较次序及内容。

[时间连接测试](test/asof.xl)覆盖时间上下界、重复时刻、空表和错误参数。另用 SQLite 枚举同组候选并按时间差排名，核对 80 条乱序输入在三种方向、两种等值策略和三种容差下的 1,440 行结果。

运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check dataframe` 在仓库外生成候选包。脚本从归档解包后运行以上用例和本文十段 xlang 示例，比较两次构建摘要并生成验收记录。验证结束后自动清理临时目录。[时间窗口测试](test/time_window.xl)覆盖相同时间、空窗口、整数极值和 4,097 行逆序数据。Python 在全表和复合分组上逐窗重算，核对 5,652 个按行窗口结果和 7,336 个按时间窗口结果。Windows 和 Linux 共用同一组预期值。

Python 还将打乱顺序的 907 条测量记录按二元组建表，逐字段核对 126 行宽表、1,134 行长表和跳过缺失值的 793 行长表。

另用 Python 的 `csv` 模块生成 2,051 行带 BOM 的输入，逐字段核对 JIT 和 AOT 导出的 TSV，并比对完整字节。包括 293 个缺失值、空字符串、逗号、双引号、制表符、内嵌换行和大于 64 KiB 的字段。
