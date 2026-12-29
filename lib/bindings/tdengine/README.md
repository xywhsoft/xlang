# TDengine 2.1.0

本包通过 [taosAdapter REST API](https://docs.tdengine.com/developer-guide/connectors-reference/rest-api/) 操作 TDengine 3.x。xlang 客户端只需标准库。服务端需同时运行 taosd 和 taosAdapter。

## 本机示例

假设本机 HTTP 端口为 6041，数据库 power 下已有子表 meter_west。将下面的用户、仅自己可读的 UTF-8 密码文件及库表名替换为实际值。示例只输出行数。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/tdengine/examples/count.xl -- 6041 reader D:/private/reader.txt power meter_west
```

以下示例适合有建表和写入权限的本地测试库，假定数据库时间精度为毫秒。传入测试账号、密码文件和当前整秒的 Unix 毫秒时间戳。

```xl
import tdengine

func main(...) as int
    auto db = tdengine.Client(string(arg[1]), string.trim(file.readText(string(arg[2]))), database="power")
    int start = int(arg[3])
    try
        db.execute(tdengine.createStable("meters", "ts TIMESTAMP, watts INT", "room NCHAR(32)"))
        db.createSubtable("meter_west", "meters", ["西区"])
        int count = db.insert("meter_west", [[start, 10], [start+500, 20], [start+1000, 30]])
        assert count == 3
        auto rows = db.rangeQuery("meter_west", start, start+1000)
        println(rows.rowCount())
        auto sums = db.aggregate("meter_west", "watts", "sum", 1000)
        println(string(sums.get(0, "metric")))
    finally
        db.close()
    end
    return 0
end
```

## 一次写入多个设备

[双表范例](examples/meters.xl)假定两张设备表都已存在，结构为 `(ts TIMESTAMP, watts INT, memo NCHAR(32))`，数据库使用毫秒时间戳。运行时依次传入本机端口、用户名、密码文件、库名、西站表名、东站表名及起始时间戳。范例会写入四条数据，请使用专用测试表和未用过的时间戳。

```xl
auto west = tdengine.TableRows("meter_west", [[start, 21, "西站"], [start+100, 27, null]])
auto east = tdengine.TableRows("meter_east", [[start+50, 31]], ["ts", "watts"])
int changed = db.insertMany([west, east])
```

- `TableRows(table, rows, columns=[])` 描述一张表的输入。`insertMany` 将所有表编码为一条 INSERT 语句，返回服务端报告的总影响行数。单表接口也可以指定列，例如 `db.insert("meter_east", [[start+150, "东站", 42]], columns=["ts", "memo", "watts"])`。
- 每张表可以使用不同的列。指定列时请将时间戳列放在首位，按列名顺序提供数据，省略的普通字段写入 NULL。不指定列时按建表顺序提供整行。客户端在发送前检查标识符、重复列、首项整数类型、各表行宽和整条 SQL 的字节数。实际列名、字段类型及时间精度由服务端校验。
- 按照 [TDengine 多表写入说明](https://docs.tdengine.com/tdengine-sql/data-write/insert/)，不同虚拟节点上的写入可能部分成功。出现错误或未收到回执时，先按表名和时间戳核对数据，再决定补写哪些行。客户端不会自动重发。

## 接口

- `Client(user, password, host, port, database, tls, timeoutMs)` 默认访问 127.0.0.1 的 6041 端口，超时 30000 毫秒，使用 HTTP Basic 认证。明文仅允许回环 IP。其他地址需传入有信任根与验证策略的 `TlsClientContext` 并指定 HTTPS 端口，使用 host 校验名称。每次请求单独建连，按顺序调用，结束后 `close()`。
- REST 请求无会话状态。通过构造参数 database 为每个请求设置数据库。省略时，请在 SQL 里写完整库表名。不要依赖 `USE` 延续到下一个请求。
- `query(sql)` 返回 `Result`，提供 `columnCount()`、`rowCount()`、`column(i)`、`columnType(i)`、`value(row, i)`、`get(row, name)`。下标从 0 开始，同名取首列。保留适配器的 JSON 类型和时间戳文本。若要精确整数时间戳可查询 `CAST(ts AS BIGINT)`。`execute(sql)` 校验写入或 DDL 的 affected_rows 并返回该整数。
- `createSubtable(table, stable, tags)` 按标签定义顺序传值。已存在的表不会改写标签。`insert(table, rows)` 一次提交一张表的多行，首列为数据库精度的整数时间戳，其余字段按表定义顺序填写。支持整数、有限浮点数、布尔值、文本和 null。表名、列名、库名限单个简单标识符。可使用 `quoteName(name)` 校验并引用。
- `rangeQuery(table, start, stop, timestamp="ts")` 按时间升序读取左闭右开区间。`aggregate(table, column, operation, intervalMs)` 使用显式毫秒单位，按窗口起点升序返回 window_start、metric。支持 COUNT、SUM、AVG、MIN、MAX、FIRST、LAST 和 STDDEV。传超级表名时会跨子表统计。
- 保留 1.x 的 SQL 文本、端口和编号函数。旧函数直接拼接受信 SQL 片段，旧的 `validDbName` 和 `validTableName` 只做兼容性检查。旧的 `interval` 保留原有无单位文本，执行时间窗口查询请用 `Client.aggregate`。不要把外部输入直接拼入 SQL。
- SQL 上限 1 MiB，响应上限 16 MiB，整批驻留内存。大查询请限制区间或分页，并留意 taosAdapter 端的行数限制。检查 HTTP 状态、JSON code、列信息、行宽和行数。服务端错误或异常回执抛 `IOError`，本地输入不合法抛 `ValueError`，关闭后调用抛 `RuntimeError`。写入中断时结果可能不确定，客户端不会自动重发。

## 复查

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check tdengine --fetch
```

Windows x64 验证使用 Python 3.12+、7-Zip、QEMU 及 CorePure64-16.2.iso。默认从 `D:/linux` 读取 `qemu/qemu-system-x86_64.exe`、`qemu/share` 和 ISO，可通过 `--vm`、`--seven` 修改路径。首次下载 Ubuntu Base 22.04.5 和 TDengine 3.3.6.13 服务包，后续可用已校验的缓存省略 `--fetch`。测试进程在临时 Linux 内存环境的 Ubuntu 用户空间内运行服务，只有本机回环端口转发，不挂载宿主磁盘。测试依赖不随扩展包分发。

覆盖旧接口、实际建表和读写、窗口聚合、半开区间、标签分组及异常回复，在 JIT 和 AOT 后独立读取两组时序数据。当前平台证据仅覆盖 Windows x64 客户端与本地 Linux 服务通过 HTTP 互通。其他客户端平台、远程 TLS、WebSocket 预处理和订阅仍需另行验证或开发。
