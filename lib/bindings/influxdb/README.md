# influxdb 2.2.0

这个纯源码扩展连接 InfluxDB OSS 2.x 的 HTTP API，支持行协议批量写入、Flux 查询和按条件删除。客户端不依赖额外 DLL。服务端由使用者独立运行。

## 读写一个点

连接默认使用 127.0.0.1 的 8086 端口。当前为**明文 HTTP**，仅在本机或可信隔离网络使用。示例从受保护的本地文件读取令牌，组织和桶需已创建。运行前替换组织、桶和文件路径。示例会写入一条固定时间的记录。

```xl
import influxdb

func main(...) as int
    auto db = influxdb.Client("工厂", "sensors", string.trim(file.readText("token.txt")))
    try
        auto p = influxdb.Point("机房 温度", 1704067200000000001)
        p.tag("位置", "东区,1")
        p.floatField("摄氏度", 21.25)
        p.boolField("在线", true)
        db.write(p)
        string flux = "from(bucket: \"sensors\") |> range(start: 1704067200, stop: 1704067201)"
        for table in db.query(flux)
            for i, row in table.rows
                println(table.cell(i, "_time"), table.cell(i, "_field"), table.cell(i, "_value"))
            end
        end
    finally
        db.close()
    end
    return 0
end
```

[离线示例](examples/readings.xl) 可直接查看编码结果。[服务端用例](test/service.xl) 演示批量写入、聚合、选择性删除和失败后的查询。只在隔离的测试桶内运行服务端用例。

## 64 位无符号计数

设备累计计数可能超过有符号整数范围。[离线计数器示例](examples/counter.xl)展示如何从十进制文本读取计数并生成一行数据。

```xl
auto point = influxdb.Point("meter", 1704067210000000000)
point.uintField("pulses", uint64(18446744073709551615))
assert point.encode() == "meter pulses=18446744073709551615u 1704067210000000000"
```

`uintField(key, value)` 接收 `uint64`，按[行协议的无符号整数格式](https://docs.influxdata.com/influxdb/v2/reference/syntax/line-protocol/#uinteger)写入。范围为 0 到 18446744073709551615。输入来自文本时可用 `uint64.tryParse` 检查是否成功。已有字段应保持原类型，原来存有符号数时请继续用 `intField` 或选择新的字段名。

`table.uintValue(row, column="_value")` 将单元格按十进制读为 `uint64`，适用于 [Flux 的 unsignedLong 列](https://docs.influxdata.com/influxdb/v2/reference/syntax/annotated-csv/)。负数、超出范围、空值或小数均抛出 `ValueError`。读取过程中不使用浮点数。见[最大值、默认值和非法输入测试](test/unsigned.xl)。

## 把查询时间精确到纳秒

`table.timeNs(row, column="_time")` 将查询结果中的时间文本转为 Unix 纳秒。也可以指定 `_start`、`_stop` 或其他时间列。适合按时间对齐不同数据源，或直接传给默认纳秒精度的 `Point`。原始时区和小数位数仍可通过 `cell` 获取。

```xl
import influxdb

int t = influxdb.parseTimeNs("2024-01-01T08:00:00.000000001+08:00")
assert t == 1704067200000000001
assert influxdb.formatTimeNs(t - 1) == "2024-01-01T00:00:00Z"
assert influxdb.formatTimeNs(-1) == "1969-12-31T23:59:59.999999999Z"
```

[带时区的写入范例](examples/clock.xl)将设备时间编码为行协议。整数转换支持完整的有符号 64 位纳秒范围，这个范围描述的是转换函数，实际可写范围取决于服务端。

- `parseTimeNs(text)` 读取 [RFC 3339 时间](https://www.rfc-editor.org/rfc/rfc3339.html#section-5.6)，要求日期和时分秒间有 T，时区为 Z 或 ±HH:MM，T 和 Z 可用小写。小数部分可省略，存在时要求 1 至 9 位。非法日期、闰秒、超长小数、缺少时区、越界和空值抛出 ValueError。
- `formatTimeNs(timestamp)` 输出 UTC，以 Z 结尾，省略小数尾零。整秒与小数分别处理。负时间戳按前一秒加非负小数表示。
- [边界测试](test/timestamps.xl)覆盖两端的极值和相差一纳秒的溢出。[带注释 CSV 测试](test/time_rows.xl)对照 Python 生成的 1,024 行不同时区时间、纳秒整数与规范 UTC 文本。[数据库实测](test/service.xl)读取纪元之前、纪元零点、相邻纳秒和查询窗口上下界。

## 接口和限制

- `Point(measurement, timestamp=null)` 省略时间时由服务端定时。显式零表示 Unix 纪元，允许负数。`tag`、`intField`、`uintField`、`floatField`、`boolField`、`stringField` 接收原始值，`encode()` 返回一行。按添加顺序编码，不接受同名键、空标签值、非有限浮点数、换行、NUL 或以反斜杠结尾的标识符。一个点至少要有一个字段。详见[行协议](https://docs.influxdata.com/influxdb/v2/reference/syntax/line-protocol/)。
- `Client(org, bucket, token, host="127.0.0.1", port=8086, timeoutMs=5000)` 对每次请求使用独立连接和网络时间预算。使用完调用 `close()`，可重复关闭。请求体上限 4 MiB，响应体上限 16 MiB。
- `write(point, precision="ns")` 和 `writeBatch(points, precision="ns")` 支持 ns、us、ms、s。单位作用于整批的时间整数。客户端在发送前校验整批。服务端可能部分写入，连接中断也可能发生在写入生效之后。客户端不自动重试，重新发送前请先查验数据。
- `query(flux)` 使用组织和令牌执行调用方提供的 Flux，查询的桶由 Flux 指定。仅执行可信查询。返回 `array<FluxTable>`，无结果返回空数组。`parseCSV(text)` 可单独解析[带注释的 CSV](https://docs.influxdata.com/influxdb/v2/reference/syntax/annotated-csv/)，需要 datatype、group、default 和表头。支持共享表头、多结果、引号内换行及转义，遇到流内错误整次失败。最多 4096 列、100 万个单元格和 16384 张表，结果全量保存在内存。
- 每张表提供 `result`、`id`、`columns`、`types`、`groupColumns` 和 `rows`。用 `cell(行号, 列名)` 读取应用默认值后的文本，行号从 0 开始。保留时间和大整数的原始精度。`intValue`、`floatValue`、`boolValue` 的第二个参数默认是 `_value`。无符号整数请用 `uintValue`，保留原始格式时用 `cell`。
- `deleteRange(start, stop, predicate)` 要求 RFC3339 起止时间和非空筛选条件。请先查询确认影响范围。删除不可撤销。参数错误抛出 `ValueError`，已关闭的客户端抛出 `RuntimeError`，服务端拒绝或响应异常抛出 `IOError`，超时可能抛出 `TimeoutError`。
- 旧版 14 个辅助函数保留。旧 `line` 和 `lineNoTags` 接收预转义片段，非正时间仍表示省略。`fieldStr` 现在转义引号和反斜杠。`fieldFloat` 仍输出六位小数。旧的端点函数固定使用 my-org，客户端按传入的组织与桶构造实际请求。

## 隔离验证

在仓库根目录用 Python 3.12 或以上执行下列命令。工作目录放在仓库外。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check influxdb --fetch
```

验证器按 SHA-256 校验 [InfluxDB OSS 2.7.12](https://github.com/influxdata/influxdb/releases/tag/v2.7.12) 服务端，缓存后可省略 `--fetch`。每次在回环地址和新数据目录启动临时实例，生成一次性令牌。通过独立 Python HTTP 请求写入参考数据，检查 JIT 和 AOT 生成的实际记录与删除范围。另用本地 HTTP 对端检查错误流、截断、应答丢失及恢复。独立写入无符号最大值，读回四个边界计数并核对纳秒时间。最后比较两次独立构建的归档，清理验证目录。验证器不安装扩展或修改发布目录。
