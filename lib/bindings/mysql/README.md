# MySQL 客户端

使用 [MariaDB Connector/C](https://mariadb.com/docs/connectors/mariadb-connector-c) 连接 MySQL。连接默认使用 `utf8mb4`。一个连接同一时刻只允许一个调用。首次打开连接时，绑定会串行初始化 Connector/C。

## 查询与事务

| 调用 | 用途 |
| --- | --- |
| `db.query(sql)` | 同步执行单条 SQL。 |
| `db.executePrepared(sql, parameters)` | 一次性预处理查询或更新，接受 `array<string?>`。沿用旧接口的 C 字符串规则，内嵌 NUL 会抛出 `ValueError`。 |
| `db.prepare(sql)` | 返回可重用的 `Statement`。检查 `ready()` 后绑定参数和执行。 |
| `db.autocommit(false)`、`db.commit()`、`db.rollback()` | 控制事务。返回 `false` 时立即读取连接的 `errorCode()`、`sqlState()` 和 `errorMessage()`。 |
| `db.ping()`、`db.selectDatabase(name)`、`db.setCharacterSet(name)` | 检查连接，选择数据库，设置连接字符集。 |
| `mysql.clientInfo()`、`mysql.clientVersion()` | 读取 Connector/C 版本。服务器版本、协议、主机、线程和字符集由连接的同名信息方法提供。 |

所有查询均生成独立的 `Result` 快照。`ok()`、`errorCode`、`sqlState`、`errorMessage` 表示执行结果。
`affectedRows`、`insertId` 和 `warningCount` 取自首个结果。`cell(row, column)` 从零开始，返回可空字节串，
区分 SQL NULL、空串和二进制 NUL。预处理查询由 Connector/C 将数值、日期和时间转为文本。
`fields` 保存列名、原始列名、表名和原始表名、数据库、目录、字段类型、标志、字符集编号、精度和长度。
字段类型和标志见 `src/fields.xl`。Windows 的 3.4.11 SDK 提供 `MYSQL_TYPE_VECTOR`，Linux 的 3.4.9 缺少该枚举。
存储过程只返回首组结果，后续结果自动清理。后续错误会使整个快照失败并丢弃数据行。大型结果需要预留完整快照的内存。

## 重用预处理语句

```xl
mysql.Statement stmt = db.prepare("SELECT CAST(? AS SIGNED) + 1, ?")
if not stmt.ready() then throw RuntimeError stmt.errorMessage() end
stmt.bindInt64(0, int64(41))
stmt.bindBytes(1, string.bytes("A\0B"))
mysql.Result first = stmt.execute()
stmt.bindInt64(0, int64(99))
mysql.Result second = stmt.execute()
stmt.close()
```

参数下标从 0 到 `parameterCount() - 1`。首次执行前需要为每个参数绑定值。缺失参数返回 SQLSTATE `07001`。
`bindNull` 绑定 SQL NULL。`bindInt64`、`bindUInt64`、`bindFloat`、`bindDouble` 和 `bindDecimal` 分别接受有符号和无符号整数、单精度和双精度浮点数、十进制字符串。
`bindText` 与 `bindBytes` 按实际长度复制输入，支持内嵌 NUL。`bindDate`、`bindDateTime` 和 `bindTime` 使用年月日或时分秒，秒以下单位为微秒。负时长使用 `negative=true`。

先绑定全部参数，再对文本或二进制参数重复调用 `sendLongData(index, bytes)`。分块只覆盖下一次执行的该参数。
发送期间不能重新绑定。调用 `reset()` 丢弃在途分块并保留原有绑定。
`setUpdateMaxLength(true)` 让 Connector/C 在缓存时更新 `fields[i].maxLength`。
`setCursorType` 和 `setPrefetchRows` 设置驱动属性。当前驱动支持无游标和只读游标，`execute()` 仍一次读取全部行。
准备、发送、属性设置、重置或执行失败时，可读取语句的 `errorCode()`、`sqlState()`、`errorMessage()`。执行诊断同时保存在结果对象中。

语句保留连接会话。显式关闭连接会立即关闭全部子语句，再次执行会抛出 `RuntimeError`。
连接和语句均可重复关闭。关闭后已有结果和字段仍可读取。

## 构建与测试

使用 `tools/stage_service_extlib.py mysql` 构建候选。范例需要独立测试数据库，它从 `XLANG_MYSQL_HOST`、`XLANG_MYSQL_PORT`、`XLANG_MYSQL_USER`、`XLANG_MYSQL_PASSWORD` 和 `XLANG_MYSQL_SOCKET` 获取连接设置。`examples/query.xl` 预期输出 `MySQL query ok`。`test/integration.xl` 使用临时表覆盖参数、二进制结果、错误和回滚。

Linux 的 Connector/C 若将 `caching_sha2_password` 或 `sha256_password` 编译为独立插件，请在打包时用 `--plugin` 提供同批次的插件文件。连接从扩展库的原生目录加载这些插件。

`examples/prepared_query.xl` 演示参数复用。运行 `python tools/check_native_extlib.py mysql --cli <xl> --package-root <候选根目录>` 检查示例和测试的静态检查、JIT 和独立 AOT。
普通测试需要测试账号在 `mysql` 库创建临时表。在全新隔离实例中执行一次 `test/procedures.sql`，设置 `XLANG_MYSQL_PROCEDURES=1` 可追加存储过程测试。该脚本会创建专用数据库和两个过程。

开发树中的 `native/statement_test.c` 单独编译并链接相同的 Connector/C 库，测试桥接层分配失败、提前退出和关闭顺序。
Linux 将测试程序和插件放在同一目录。`tools/check_mysql_api.py --sdk-root <mysql.h 所在目录> --output <报告>` 使用 Clang 检查直接声明和常量。生成的头文件目录通过 `-I` 提供，交叉检查 Windows x64 时使用 `--target x86_64-w64-windows-gnu`。
