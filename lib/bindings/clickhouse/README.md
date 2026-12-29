# ClickHouse 2.1.0

纯 xlang 源码包。通过 [ClickHouse HTTP 接口](https://clickhouse.com/docs/interfaces/http) 执行 SQL、按批写入和读取查询结果。运行时只依赖标准库和可访问的 ClickHouse 服务。旧版的原生协议编号、设置速查及 VarUInt 工具仍可用。

## 快速运行

在仓库根目录，将 `XLANG_PACKAGE_PATH` 设为 `lib/bindings` 的绝对路径。假设本机 ClickHouse 在端口 8123 提供 HTTP，用户为 default，密码存放在仅当前用户可读的 UTF-8 文件。无密码时可用空文件。运行示例只查询内置表函数，输出 66。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/clickhouse/examples/sum.xl -- 8123 D:/private/local-clickhouse.txt
```

在允许建表的本机测试库中，可按下例写入和查询。请将表名换成未使用的名字。重复执行同一条 INSERT 可能产生重复行。

```xl
import clickhouse

func main(...) as int
    auto db = clickhouse.Client(password=string.trim(file.readText(string(arg[1]))))
    try
        db.execute("CREATE TABLE xl_counts (station String, n UInt64) ENGINE=MergeTree ORDER BY station")
        db.insert("xl_counts", [{"station":"南站", "n":7}, {"station":"南站", "n":8}])
        auto rows = db.query("SELECT sum(n) AS total FROM xl_counts WHERE station={s:String}", {"s":"南站"})
        println(string(rows.get(0, "total")))
    finally
        db.close()
    end
    return 0
end
```

## 逐行加入，分批写入

需要控制单次请求大小时，可使用 `db.batch(table, maxRows=1000, maxBytes=8388608)`。以下代码假定已经连接目标库，表 `xl_counts` 包含 `station String` 和 `n UInt64` 两列。

```xl
auto writer = db.batch("xl_counts", maxRows=500, maxBytes=1048576)
for i in range(1200)
    writer.append({"station":"南站", "n":i})
end
writer.flush()
println(writer.confirmedRows())
```

[可运行范例](examples/load.xl)接收端口、密码文件和表名。在专用测试库 `xl_test` 内先准备空表，列为 `id UInt32, site String, reading Decimal(24, 2)`。运行一次会写入 11 行，分为 4、4、3 行三次提交。各批次独立提交，前面已写入的批次不会随之后的错误回滚。

- `append(row)` 立即编码一行非空字典，以后修改该字典不影响缓冲内容。新行将超出行数或字节上限时先提交当前批次，再加入新行。单行过大或格式不正确时，保留之前的批次且不发送。字节预算包含 INSERT 语句、UTF-8 数据和换行符，不能超过 8 MiB。
- `flush()` 提交余下的行并返回本次确认的行数，空批次返回 0。处理完输入必须显式调用。释放对象或关闭客户端不会触发发送。`pendingRows()` 和 `pendingBytes()` 返回待提交行数和请求体长度，空批次均为 0。`confirmedRows()` 只统计收到成功回执的行数。
- 请求失败时，`needsReview()` 返回 true，原批次保留，`append` 和 `flush` 暂停。若失败发生在追加新行触发的提交中，该新行尚未加入。先查表确认结果，再决定如何处理。确认可以重发时调用 `retry()` 提交相同内容，直接重试可能造成重复写入。调用 `discard()` 只会清空本地批次并返回丢弃的行数，不会撤销服务端写入。详见[异常恢复测试](test/batch.xl)。

## 接口与边界

- `Client(host, port, user, password, database, tls, timeoutMs)` 默认使用 127.0.0.1、8123、default 用户、空密码、default 数据库、明文和 30000 毫秒。明文仅可用于回环 IP。其他地址需提供带信任根和验证器的 `TlsClientContext` 及相应的端口，使用 host 校验名称。凭据通过请求头传输，限可打印 ASCII 且首尾不能有空白。每个请求独立建连，顺序使用同一客户端，使用后调用 `close()`。
- `query(sql, parameters)` 使用 JSONCompact，保留默认输出格式。不要在语句中改用其他格式。`execute(sql, parameters)` 用于无结果的命令。两者均允许省略参数。SQL 模板由调用者提供，使用 `{id:UInt64}`、`{title:String}`、`{table:Identifier}` 等服务端类型占位符。字典值为字符串或整数。参数经过转义与百分号编码后随 URL 传递，可能出现在服务端访问日志中。请勿将密钥等敏感数据作为查询参数。URL 最长 8 KiB。
- `insert(table, rows)` 将非空字典数组编码为一次 JSONEachRow 请求。数据库名、表名、参数名仅接受字母、数字、下划线，首位不能是数字。按列名传值，精确大整数和 Decimal 可用十进制文本。字段转换、缺省值和约束由服务端处理。
- `Result` 提供 `rowCount()`、`columnCount()`、`column(i)`、`columnType(i)`、`value(row, i)` 和 `get(row, name)`。序号从 0 起，同名取首列。保留 JSON 中的数组与 null。请求服务端将 64 位整数和 Decimal 作为文本输出，避免浮点精度损失。不要用浮点数中转这些值。
- 请求体最多 8 MiB，响应体最多 16 MiB，整批驻留内存。大批次应主动分批，查询可加 LIMIT。请求启用 `wait_end_of_query`，校验 HTTP 状态、异常标记、列描述、行宽及行数。参数错误抛 `ValueError`，服务异常或无效结果抛 `IOError`，关闭后调用抛 `RuntimeError`。连接异常或回执丢失时写入结果可能不确定，客户端不自动重试，请核实表内数据。
- `settingDefault` 仅返回旧接口的静态参考值。实际设置请查 system.settings。VarUInt 按原有 64 位位模式往返，无效十六进制、非规范编码、尾随数据、溢出和截断会被拒绝。

## 真实服务回归

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check clickhouse --fetch
```

使用 Windows x64、Python 3.12+、7-Zip 和 QEMU。默认从 `D:/linux` 读取 `qemu/qemu-system-x86_64.exe`、`qemu/share` 和 CorePure64-16.2.iso，可用 `--vm` 与 `--seven` 指定路径。校验镜像和 ClickHouse 25.8.9.20 LTS 发布包摘要，在无宿主磁盘、限制外联的临时 Linux 内存环境中启动服务，端口仅转发到本机回环地址。首次下载之后可省略 `--fetch`。QEMU、服务端及其镜像不随扩展包分发。

检查包括静态检查、JIT、AOT、旧版示例、MergeTree 表读写、独立 Python 十进制回读和异常响应。测试对端另外核对按字节切分的请求、丢失回执后的暂停和显式重试的内容。验证结束后自动清理临时目录。当前验证范围是 Windows x64 客户端与 Linux 服务的本机 HTTP 互通。远程 TLS、其他客户端平台、原生 TCP、压缩和流式查询仍需专项验证或开发。
