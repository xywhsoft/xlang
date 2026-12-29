# MySQL 客户端

使用 [MariaDB Connector/C](https://mariadb.com/docs/connectors/mariadb-connector-c) 连接 MySQL。连接默认使用 `utf8mb4`。一个连接同一时刻只允许一个调用。首次打开连接时，绑定会串行初始化 Connector/C。

## 注册模块中的静态插件

[发货终端自检](examples/terminal_plugins.xl)默认只检查网络传输。传入
`--provider` 和提供模块的绝对路径后，程序会分别注册扫描枪和标签机使用的跟踪插件，
再核对它们的主版本。示例模块仅演示注册和初始化，无需连接服务器或操作设备。

```xlang
auto result = mysql.registerClientPlugin("xl_scan", mysql.MARIADB_CLIENT_TRACE_PLUGIN, modulePath)
auto scanner = result.plugin
if scanner == null then throw RuntimeError result.message end
println(scanner.name, scanner.major)
```

- 只传入可信的本机代码。Windows 使用带盘符的绝对 DLL 路径，Linux 使用绝对路径。
  打开模块时系统会执行其初始化代码。名称和类型的限制与查询接口相同。
- 用匹配的 Connector/C 头文件编译模块，包含 [mysql_client_plugins.h](include/mysql_client_plugins.h)。
  将指向各插件完整描述结构的指针放入静态数组，使用 `XL_MYSQL_CLIENT_PLUGINS(arrayName)`
  导出插件表。每个模块支持 1 到 4096 项，名称与类型的组合必须唯一。
  插件的字符串、回调以及数据须随模块一起存活。参见[跟踪插件样例](test/plugin_provider.c)。
- 注册函数按名称和类型选择一个描述结构，首次注册调用驱动的零参数初始化。
  同名同类型已注册时返回原插件的快照，即便提供模块不同。需要特定版本时请核对返回值。
  已采用的模块驻留至进程结束，没有单独卸载接口。正在执行初始化时，不要再次进入驱动。
  同线程嵌套调用这三个插件接口会抛出 `RuntimeError`。
- 路径格式不合法时抛出 `ValueError`。打开失败、插件表无效或重复匹配、未找到指定项
  的 `errorCode` 分别为 -1、-2、-3，`sqlState` 为空。驱动拒绝初始化时返回驱动的错误码和诊断。
  工具 `tools/check_mysql_plugins.py` 会在独立临时目录中编译测试模块并运行范例的插件分支。

## 客户端插件查询和加载

[检查发货台的套接字驱动](examples/socket_driver.xl)使用连接器内置的 `pvio_socket`，不需要服务器。
`findClientPlugin(name, kind, directory="")` 先按名称和类型查询进程内已注册的插件。
**未注册时 Connector/C 会尝试加载本地代码。** 默认搜索本扩展的原生库目录。
指定目录时使用可信的绝对路径，Windows 使用带盘符的路径。

```xlang
auto result = mysql.findClientPlugin("pvio_socket", mysql.MARIADB_CLIENT_PVIO_PLUGIN)
auto plugin = result.plugin
if plugin != null then
    println(plugin.name, plugin.major, plugin.minor, plugin.patch)
else
    println(result.errorCode, result.sqlState, result.message)
end
```

- `loadClientPlugin(name, kind, directory, option=null)` 显式加载，必须提供目录。省略选项时传零个参数。
  提供字符串时向初始化回调传一个 `const char *`，只在初始化期间有效。空字符串与省略参数不同。
  仅向明确支持这种参数的插件传值。插件已注册时再次加载会返回 SDK 的错误，仍可使用查询取得原插件。
- `ClientPlugin` 保存名称、类型、接口版本、三段版本号、作者、说明和许可证的副本。局部客户端关闭后仍能访问。
  驱动按进程管理注册表，同名同类型插件命中先前的注册，不会因指定新目录而重新加载。
- 支持认证、远程 I/O、网络传输、跟踪、连接和压缩六种插件类型。名称用 1 到 255 个 ASCII 字母、数字、
  下划线或连字符，不含路径和文件扩展名。名字、目录或参数含零字节时抛出 `ValueError`。
  SDK 的文件名缓冲区为 512 字节，路径过长或 Windows 本机代码页不能无损表示目录时也会拒绝。
- 只加载自己信任的插件。传入的插件和依赖项会在当前进程中执行。插件初始化失败、类型不匹配和文件不存在时，
  `plugin` 为空，可读取 `errorCode`、`sqlState` 和 `message`。

## 逐条读取归档日志

[提交位置检查器](examples/archive_commits.xl)统计文件内的 XID 事件，在整份日志通过校验后才输出最后一个 XID 的结束偏移。直接运行会创建一份临时样本并清理。独立程序可在命令行追加 `audit-file 文件路径` 读取自己的归档。

```xl
auto reader = mysql.BinlogReader.openFile(filename, maxEventBytes=67108864)
try
    while true
        auto event = reader.next()
        if event == null then break end
        if event.kind == mysql.BINLOG_XID_EVENT then
            println(event.nextOffset)
        end
    end
finally
    reader.close()
end
```

- 使用已写完的明文 v4 文件。打开时读取文件长度和 4 字节签名，第一次 `next()` 校验格式描述。文件模式每次只读取一条事件，按 19 字节公共头中的长度检查剩余空间和单条上限，再读取正文。默认上限为 64 MiB，包含头和校验尾，可指定 19 至 4294967295 字节。不要在读取期间改写文件。
- `offset()` 和 `nextOffset` 是文件内从零起算的字节偏移，区别于事件头中的服务端位置 `nextPosition`。事件出错时偏移和校验模式保持不变。到达文件末尾后重复读取均返回 `null`。调用 `rewind()` 从偏移 4 重新校验。文件长度仍取打开时的值。
- `BinlogReader(bytes)` 和文件读取器都会解析轮转事件。此时 `rotationPosition` 是下一文件内的 64 位位置，`rotationFile` 保留原始文件名字节，不含 CRC32。读取器不会自行打开日志中指定的文件。其他事件的这两个字段分别为 0 和空字节串。
- 可重复调用 `close()`。关闭后 `next()` 和 `rewind()` 会报错，先前返回的事件仍可用。直接调用 `readBinlogEvent` 只检查帧和公共头，不解析轮转字段。
- 这里使用 xlang 的二进制文件接口与包内的帧解析器，不依赖服务器。Connector/C 的原生文件模式仍未通过。该读取器不追随追加写入，也不提取离线行镜像。

## 按表读取行变更

[发货台账](examples/shipment_changes.xl)只处理 `xl_shipments.dispatch` 表。两笔入库分别增加 3 件和 7 件，第一笔随后改成 4 件，第二笔被删除。范例从新日志的开头读取，输出 `Shipment changes 4 net units 4`。

```xl
auto log = db.openBinlog(checkpoint, "xl_shipments", "dispatch")
try
    while true
        auto event = log.next()
        if event == null then break end
        for change in event.changes
            auto row = change.after
            if row != null then println(int(row.cells[1].integer)) end
        end
    end
finally
    log.close()
end
```

- 两个名字都省略时只读取事件头。指定时必须同时给出库名和表名，按字节精确匹配，各自最多 256 字节。传入的名称用于本地筛选，服务端仍发送原始日志流。
- 从包含表映射的完整语句边界开始读取。匹配的行事件会在 `changes` 中给出表 ID 和操作。插入只有 `after`，删除只有 `before`，更新同时给出两者。其他事件或没有匹配映射时返回空数组。事件不等同于事务提交，实际同步需另外处理提交、回滚和断点。
- `cells` 按列顺序从 0 起编号。先判断 `isNull`，再按 `typeCode` 选择值。整数提供同一位宽的有符号解释 `integer` 和无符号解释 `positive`，调用者根据表定义选择。浮点使用 `real`，变长字符串和二进制数据使用 `data`。空字节串与 SQL NULL 的 `isNull` 不同。
- 支持带非空列元数据、完整行镜像且所有列均可解码的表。支持整数、YEAR、FLOAT、DOUBLE、VARCHAR、VARBINARY 和驱动以 BLOB 报告的列。固定长度字符、日期时间、DECIMAL 等类型暂未接入。若缺列、缺少更新后镜像或驱动拒绝提取，流会关闭并报错。仅有定宽整数的表可能没有列元数据。
- 行和值在下一次读取以及流关闭后仍可使用。调用 `close()` 释放未读完的流和表映射。
- 在全新临时 MariaDB 实例上启用 ROW、FULL 和 CRC32，运行[建表与订单数据](test/binlog_rows.sql)。按下一节配置文件名和未使用的副本 ID。验证工具设置 `XLANG_MYSQL_BINLOG_ROWS=1` 后也会执行行测试，另需预留 818 至 820 号副本 ID。测试会读取整份短日志，请使用独立实例。

## 从服务端统计订单提交

[订单提交统计](examples/watch_commits.xl)读取最多 4,096 个事件。它只统计 XID 提交记录，不输出 SQL、行数据或客户信息。若命中事件上限，结果仅代表已经读取的部分。只读事务、使用其他方式提交的事务和 DDL 不一定有 XID 事件。

使用开启二进制日志的隔离测试服务器和专用连接。账号需要能读取复制流，测试环境使用 MariaDB 的 `REPLICATION SLAVE` 权限。在常规连接参数之外，设置 `XLANG_MYSQL_BINLOG_FILE` 为现存的日志名，`XLANG_MYSQL_REPLICA_ID` 为没有其他副本使用的正整数。可选的 `XLANG_MYSQL_BINLOG_REPORT=1` 会打印事件数和提交数。范例从位置 4 开始，初始文件之后若发生轮转，服务器仍可发送后续文件的事件。

```xl
auto checkpoint = mysql.ReplicationCheckpoint(file, 4, replicaId)
auto stream = db.openBinlog(checkpoint)
try
    auto event = stream.next()
    if event != null then println(event.nextPosition) end
finally
    stream.close()
end
```

- `Connection.openBinlog(checkpoint)` 先验证参数和连接状态。文件名最多 512 字节，标志只接受非阻塞和行注释两位，拒绝半同步。事务、禁用自动提交、未读的流式结果和未关闭的预处理语句会阻止接管。此时仍可使用原连接。
- 检查通过后，流接管连接。所有指向原连接的引用均失效。即使打开失败也不会把已进入复制协议的连接交还 SQL。服务端可能到第一次读取时才报告错误。
- 客户端强制启用 `MARIADB_RPL_BINLOG_DUMP_NON_BLOCK`，与服务器协商校验策略并启用驱动校验。读到当前日志末尾时服务器结束发送，不等待未来的写入。网络读写仍是同步操作。
- `BinlogStream.next()` 返回独立的 `ReplicationEvent`。事件包含 `kind`、`timestamp`、`serverId`、`length`、`nextPosition`、`flags` 和 `transactionId`。只有 XID 事件填入事务号。服务端合成的事件可能没有下一位置，不应把每个事件的位置直接写回检查点。
- 正常结束立即释放复制句柄和连接，重复读取返回 `null`。发生读取错误时释放资源并抛出 `RuntimeError`。显式 `close()` 可重复调用，此后读取会抛错。已取出的事件不依赖连接。
- [连接检查](test/binlog_idle.xl)可使用普通测试连接。[真实流](test/binlog_stream.xl)和[错误与中止](test/binlog_fault.xl)需要开启行模式、包含 InnoDB 提交且少于 4,096 个事件的专用测试日志，并为测试预留副本 ID 814 至 816。运行验证工具时设置上述文件名才会启用真实流测试和范例。请不要对生产服务器运行这些用例。

## 核验订单日志

[订单审计](examples/audit_orders.xl)使用带 CRC32 的 v4 字节串。读完全部事件后才返回最后一次提交的边界。
样本中事务 137 在第 157 字节处结束，随后的停止事件也需要通过校验。

```xlang
auto reader = mysql.BinlogReader(image)
while true
    auto event = reader.next()
    if event == null then break end
    if not event.checksumVerified then throw ValueError "Expected a checksum" end
    println(event.kind, event.nextOffset, event.checksum)
end
```

- `BinlogReader` 持有传入的字节串。首次 `next()` 从偏移 4 开始，要求镜像第一条事件为带校验算法字段的 v4 格式描述。
  支持 19 字节公共头和至少 98 字节的描述负载。格式描述本身始终校验 CRC32。
  计算时忽略格式描述头中的使用中标志，不修改原始数据。
- `checksumsEnabled` 表示描述指定后续事件携带 CRC32。`checksumVerified` 表示本条已验证。
  若后续事件未启用校验，仍可读取其公共头，`checksumVerified` 为假，`checksum` 为 0。
  不能仅用数值 0 判断校验是否存在。
- `offset()` 给出下一条事件的起点。到达文件末尾后重复读取仍返回 `null`。
  截断、校验失败、未知校验算法或加密起始事件会抛出 `ValueError`，读取位置保持不变。
  已返回的事件可独立使用。读取器不解析行内容，也不判断每种事件的业务字段是否有效。

## 读取订单日志的提交位置

[订单续读](examples/resume_orders.xl)使用一段带文件签名的 v4 测试数据。两个 XID 事件分别结束在
31 和 58 字节处，最后一个 STOP 事件结束在 77 字节处。范例只在读到提交时保存位置，
从 58 继续时读到 STOP。整个过程不连接服务器。

- `readBinlogEvent(image, offset=4)` 读取未加密的 v4 文件镜像中的一条事件。
  从文件开头传入完整字节串。偏移量以字节计，从 0 起算。起始 4 字节是文件签名。
  刚好抵达末尾时返回 `null`。签名、偏移、事件长度或 XID 大小不正确会抛出 `ValueError`。
  调用方应使用上一个事件的 `nextOffset` 继续，函数不会从头扫描来确认任意偏移是否为事件边界。
- `BinlogEvent` 保留类型、时间戳、源服务器 ID、事件长度和标志。
  `nextPosition` 是头部记录的服务器位置，允许为 0。`nextOffset` 是下一个事件在这份镜像里的偏移。
  在轮转、截取或位置为 0 时，不能直接用前者在当前文件中寻址。
  只有 `BINLOG_XID_EVENT` 读取 64 位无符号 `transactionId`。允许额外 4 字节校验尾部，
  不验证校验值。其他非零事件类型仅检查公共头和声明长度，未解码行、压缩数据或 SQL。
- `ReplicationCheckpoint(filename, position, replicaId, flags=0, semiSync=false)`
  在本地创建 Connector/C 复制句柄，写入并读回五项设置，再释放句柄。结果可独立保留。
  文件名非空且无 NUL，位置为 4 到 4294967295，副本 ID 为 1 到 4294967295。
  标志限 0 到 65535。两个锁定版本以 16 位保存标志，故传入高位常量
  `MARIADB_RPL_IGNORE_HEARTBEAT` 会报错。该快照不持久化进度，也不会启动复制。
- 锁定的 Windows 客户端在独立测试中打开本地复制日志时异常退出。文件路径仍使用上面的内存读取器。
  服务端事件读取另见[订单提交统计](#从服务端统计订单提交)。行数据的适用范围见[按表读取行变更](#按表读取行变更)。半同步以及副本应用数据尚未验收。

## 包裹标签和动态列

[包裹标签](examples/parcel_labels.xl)在离线环境下把货位和数量打包，关闭原对象后再从字节串恢复。补货后 B5 有 23 件，按每箱 12 件需要 2 箱。程序在缺少动态列支持时用普通字段计算箱数。可用 `mysql.dynamicColumnsAvailable()` 查询当前构建。锁定的 Windows Connector/C 3.4.11 支持动态列，Linux 3.4.9 客户端没有相关导出，创建对象、比较列名和转换字段会抛出 `RuntimeError`。

```xlang
auto label = mysql.DynamicColumns()
try
    auto qty = mysql.DynamicField("units", mysql.DYN_INT)
    qty.integer = 18
    label.replace([qty])
    auto stored = label.packed()
    label.restore(stored)
    qty.integer = 23
    label.update([qty])
    auto item = label.get("units")
    assert item != null and item.integer == 23
finally
    label.close()
end
```

- 命名列使用 `DynamicColumns()` 和 `DynamicField(name, kind)`。编号列使用 `DynamicColumns(false)` 和 `numberedField(number, kind)`，编号范围是 0 至 65535。批次的键类型应与容器一致。用 `named()`、`count()`、`names()`、`numbers()` 查看格式和顺序。非空命名列不能按编号列出。`compareDynamicNames(a, b)` 先比字节长度，再比内容，返回负一、零或一。
- `replace(fields)` 用新集合替换全部字段，`update(fields)` 批量增删改。省略值类型或传 `DYN_NULL` 表示删除。一个批次内不允许重复键。批次失败时保留原数据。空的替换批次清空所有列，空更新保留原值。`has(key)` 判断是否存在，`get(key)` 对缺失值返回 `null`，`unpack()` 按客户端顺序返回字段副本。
- `packed()` 可配合预处理语句的 `bindBytes` 保存，`restore(data)` 识别两种格式。空字节串沿用当前键类型。字段与字节串均可在更新和关闭后独立使用。对同一对象串行操作，结束时调用 `close()`，允许重复关闭。
- `DYN_INT`、`DYN_UINT`、`DYN_DOUBLE` 分别读写 `integer`、`positive`、`real`。`DYN_STRING` 使用 `data` 字节串与 `charset` 排序规则编号，默认 33，二进制为 63。命名列可以用 `DYN_COLUMNS` 保存嵌套列，写入时复制 `child` 或已打包的 `data`，读回时用 `data`。最多嵌套八层。
- `DYN_DATE`、`DYN_TIME`、`DYN_DATETIME` 用整数 `date`、`time`、`micros` 分别表示 YYYYMMDD、HHMMSS 和微秒。只有时长可以设置 `negative`。日期按客户端的分量范围检查，业务日历规则由调用方另行校验。该客户端没有可用的动态列十进制值类型。
- `field.convertTo(kind)` 支持 `DYN_INT`、`DYN_DOUBLE`、`DYN_STRING`。用 `status` 区分成功和 `DYN_TRUNCATED`，结果存入 `integer`、`real` 或 `data`。转有符号整数的文本限 ASCII 和至多 18 个数字，数值转换会拒绝超出客户端安全转换范围的值。
- `checkStatus()` 原样返回检查状态。3.4.11 会把零整数存为零字节，后面还有列时可能因偏移相同返回 -1。`restore` 会另外检查目录和类型长度，并在此情况下逐项解包。`jsonBytes()` 保留客户端的文本格式，包括浮点值的引号，仅接受排序规则 33 的字符串。客户端不会完整转义所有键名，不应将其输出直接当作任意输入下的标准 JSON。
- 单列名上限为 16383 字节，名称合计和列数分别限制为 65535，打包字节串最多 536870911 字节。更新会在写入前合并计算旧值与本批次的容量，接近限制时可用 `replace` 提交最终集合。格式、类型或范围问题抛出 `ValueError`，分配失败和已关闭对象抛出 `RuntimeError`。

## 用预处理语句更新补货卡

[补货卡](examples/restock_card.xl)把货号 B17 和库存 14 作为动态列传给 MariaDB。
服务器用 `COLUMN_GET` 读取数量，再用 `COLUMN_ADD` 更新为 21。程序检查货号未变。
只执行查询，无需创建表。若客户端缺少动态列导出或服务器不是 MariaDB，
范例改用两个整数参数计算同一件数。

- `Statement.bindDynamic(index, value)` 和 `AsyncConnection.bindDynamic(index, value)`
  绑定当时的二进制副本。绑定后可以修改或关闭原对象。`null` 绑定为 SQL NULL。
- `Result.dynamicCell(row, column)` 与 `Row.dynamicCell(column)` 返回独立的
  `DynamicColumns`，读取 SQL NULL 时返回 `null`。每次读取都产生新对象，用完后调用
  `close()`。空字节串表示零列。无效载荷抛出异常，原结果仍可读取。
- `DynamicColumns.fromPacked(data)` 用于解包已有字节串。这三个读取入口都接受
  可选的 `namedWhenEmpty`，默认使用命名键。编号列为空时可传 `false`。
  非空编码自带键类型。缺少动态列支持时，SQL NULL 仍可读写，解包非空值或空字节串
  会抛出 `RuntimeError`。
- 在提供动态列的客户端和 MariaDB 测试实例上运行 [联机测试](test/dynamic_sql.xl)时，
  设置 `XLANG_MYSQL_REQUIRE_DYNAMIC_SQL=1` 可要求实际执行双向动态列查询。

## 用 TLS 检查调度数据库

[开班检查](examples/dock_health.xl)创建 TCP 连接，确认协商到的密码套件非空并执行 `ping()`。对专用测试库设置已有的 `XLANG_MYSQL_HOST`、`XLANG_MYSQL_PORT`、`XLANG_MYSQL_USER`、`XLANG_MYSQL_PASSWORD`，再将 `XLANG_MYSQL_TLS_CA` 设为受信任 CA 文件的绝对路径。

```xlang
auto tls = mysql.TLSOptions(caFile)
auto db = mysql.connect(host, port, user, password, tls=tls)
try
    assert (db.tlsCipher() ?? "") != "" and db.ping()
finally
    db.close()
end
```

- `connect`、`connectStart` 和两个连接类的构造函数都在末尾增加可选参数 `tls`。省略时沿用原有驱动设置。传入 `TLSOptions` 时要求非空主机和 CA 文件，不接受套接字路径。连接失败或未协商到 TLS 时不会报告就绪。
- `TLSOptions(caFile, certificateFile="", keyFile="", caDirectory="", cipherList="")` 可另传客户端证书和私钥文件，两者须成对提供。附加 CA 目录、证书和密码套件的支持由 Connector/C 的 TLS 后端决定。文件名不接受内嵌零字节。
- 连接开始时驱动复制参数。异步操作等待期间更改原配置不会修改进行中的连接。等连接就绪且已取走结果后再读 `tlsCipher()`，忙时抛出 `RuntimeError`。异步失败请检查 `errorCode()` 和 `errorMessage()`。
- 绑定在连接前调用 [mysql_ssl_set](https://mariadb.com/docs/connectors/mariadb-connector-c/api-functions/mysql_ssl_set)，并显式启用[服务端证书验证](https://mariadb.com/docs/connectors/mariadb-connector-c/api-functions/mysql_optionsv)。锁定的 Windows Connector/C 3.4.11 在本地连接上采用专门的校验规则，回环测试只验证了对指定 CA 的信任。远程主机名、双向 TLS 和各平台后端兼容性需要单独验收。
- `tools/check_native_extlib.py mysql --mysql-tls-only` 配合 `--cli`、`--package-root` 和 `--receipt` 复测本组。可将 `XLANG_MYSQL_TLS_OTHER_CA` 设为无关 CA 文件的绝对路径，额外检查两种连接都会拒绝它。测试期间不要连接生产库。

## 收集服务器诊断和刷新状态

[服务检查](examples/service_report.xl)默认只检查连接和读取服务器统计。
需要服务器日志中的诊断信息时，可在专用测试实例上设置
`XLANG_MYSQL_DUMP_DEBUG=1` 后运行。诊断内容由服务器写入自己的日志，
客户端只收到命令结果。生产环境请先核实权限与日志策略。

- `Connection.dumpDebugInfo()` 发出诊断请求，`refresh(options)` 请求
  刷新指定的全局状态。`reload()` 等价于 `refresh(mysql.REFRESH_GRANT)`。
  成功返回 `true`，失败返回 `false`。下一条命令前检查 `errorCode()`、
  `sqlState()` 和 `errorMessage()`。读取行或有未处理的回复时不能发送。
- `AsyncConnection` 的同名方法只发起操作。等待 `pending()` 结束后，
  用 `errorCode()` 检查结果。这些操作不产生行集。之前的行集和后续结果组
  必须已处理完毕。服务器拒绝操作后可以用 `ping()` 检查连接。
- 锁定的 Connector/C 只将一个字节发给服务器。`refresh` 拒绝超出
  0 到 255 的掩码，避免高位丢失。SDK 的 `REFRESH_GRANT`、`REFRESH_LOG`、
  `REFRESH_TABLES`、`REFRESH_HOSTS`、`REFRESH_STATUS`、`REFRESH_THREADS`、
  `REFRESH_SLAVE` 和 `REFRESH_MASTER` 都是服务器级选项。实际支持情况和所需权限
  取决于服务器。部分选项会重置复制状态或删除二进制日志。请勿把未知掩码传给服务器。
- 常规测试不执行诊断转储和全局刷新。对一次性实例使用
  `tools/check_native_extlib.py mysql --mysql-maintenance-only allow`
  才会实际发送诊断和 `REFRESH_STATUS`，要求两项都成功。
  参数 `deny` 也会发送这两个请求，要求服务器拒绝。两个模式都需要正常的
  MySQL 测试连接配置。它们不会尝试修改权限，也不会操作复制或二进制日志。

## 同一连接交给下一位操作员

[收银台交接](examples/counter_handoff.xl)先放入 9 件商品并保存小票号，在同一连接上重新登录，再建立同名临时表。下一位操作员只能看到新放入的 2 件和 3 件。预期输出为 `Next operator 5 items`。

- 在专用测试实例上运行。默认用当前账号重新登录。要验证两个不同账号之间的交接，请同时提供 `XLANG_MYSQL_NEXT_USER` 和 `XLANG_MYSQL_NEXT_PASSWORD`。两者都需要在测试库 `mysql` 中建立临时表的权限。范例通过 `CURRENT_USER()` 比较服务端身份，不打印账号和凭据。
- `Connection.changeUser(user, password, database="")` 成功返回 `true`，会话变量和临时表随旧会话清除。省略数据库时不选择默认库。切换后按需重新设置字符集和其他会话选项。
- `AsyncConnection.changeUser(...)` 启动异步切换，等待方式与异步查询相同。桥接层复制参数并保留到操作结束或关闭，不产生可领取的查询结果。等待结束后检查 `errorCode()`。
- 参数含 NUL 时抛出 `ValueError`。请先提交或回滚事务、开启自动提交、取完所有结果并关闭行流和预处理语句。状态不允许时抛出 `RuntimeError`，不会向服务端发送切换请求。
- 同步返回 `false` 或异步出现服务端错误时，先读取 `errorCode()`、`sqlState()` 和 `errorMessage()`，然后关闭连接。不要假设仍属于原账号，也不要把失败的连接交给下一位操作员。

## 读取离线文本行的字段长度

[拣货单](examples/pick_ticket.xl)从已保存的四列文本行中依次取出库位、数量、
备注和标签。备注是 SQL NULL，标签是空字节串。范例不连接数据库。

- `mysql.readTextField(row, offset=0)` 返回独立的可空字节串和下个字段的偏移量。
  偏移量从零开始。字段允许包含零字节，字节串不做字符集转换。
  输入是完整的文本行负载。调用者负责去掉协议包头，区分行和其他消息。
- `mysql.readFieldLength(row, offset=0)` 只读取长度前缀。`next` 指向字段数据，
  读到 SQL NULL 时指向下一个前缀。`isNull` 区分 NULL 和零长度。
  `value` 是完整的无符号 64 位长度，NULL 时为零。`driverValue` 保存
  `mysql_net_field_length` 返回的原始无符号长整数。锁定版驱动遇到
  `0xfe` 会前进九字节并只返回低 32 位，判断字段大小时请使用 `value`。
- 负偏移、缺少长度字节和保留标记 `0xff` 抛出 `ValueError`。
  读取整个字段时若剩余负载不足也会抛出 `ValueError`，分配失败抛出
  `RuntimeError`。两种调用都不读取或修改连接状态。

## 为下一班次建立新会话

运行 `xl run examples/shift_change.xl`。范例在当前会话中保存班次编号，显式重连后
检查服务端连接编号发生变化，旧班次的会话变量为空，并读取下一班次的装箱数量。
需要允许同一客户端短时间同时打开两个连接。

- `Connection.reconnect()` 使用驱动持有的原连接参数建立新会话，成功返回 true。
  服务端临时表、会话变量和本次连接上的设置不能当成可保留的数据。
  锁定版本的驱动会设置原客户端字符集，应用应重新应用所需的会话设置。
- 有未读结果、行流、未关闭的预处理语句、活动事务或关闭了自动提交时会抛出
  `RuntimeError`。先处理未完成的工作，再显式调用。连接已经关闭后不能重连。
- 驱动失败返回 false，立即读取 `errorCode()` 和 `errorMessage()`，关闭该连接。
  重连不重放 SQL，也不会为之后的查询开启自动重试。
  需要清除会话状态且保留连接编号时，可用 `resetConnection()`。

## 逐行计算装箱数量

[装箱计划](examples/carton_plan.xl)运行一条固定 SQL，过滤零件数为零的订单，按每箱容量向上取整。
连接条件与下方查询范例相同，只需执行 SELECT。结果为 `A17 x 3, B21 x 2`。

- `Connection.queryText(sql)` 对应 `mysql_query`。返回首组结果快照，读完其他结果组，并报告后续错误。
- `AsyncConnection.queryText(sql, buffered=true)` 调用 `mysql_query_start` 和 `mysql_query_cont`。
  绑定保留独立的命令副本，直到驱动完成。传入 `false` 可在等待后逐行调用 `fetchRow`。
  把每行取走或调用 `discardRows`，再用 `takeResult` 收尾。有后续结果时继续调用 `nextResult`。
- 两种 `queryText` 都要求整条 SQL 可表示为以零字节结尾的 C 字符串。中间出现零字节时抛出 `ValueError`。
  原有 `query` 保留按长度发送的路径。外部输入和二进制值请使用预处理参数。返回的列值按长度复制，可包含零字节。

## 每个工作线程单独管理客户端

[标签容量范例](examples/label_workers.xl)在两个工作线程分别读取字符集信息。标签正文最多 240 字节，
若按每个字符的最大字节数预留空间，latin1 可放 240 个字符，utf8mb4 可放 60 个。范例不需要数据库服务。

- `mysql.withDriverThread(task)` 在调用线程同步执行无参函数。最外层先初始化全局客户端库，
  再调用 `mysql_thread_init`。初始化失败时抛出异常，不执行任务。正常返回或抛出异常时，
  最外层退出都会调用 `mysql_thread_end`。嵌套调用只调整当前线程的深度。
- `mysql.driverThreadDepth()` 返回当前原生线程的嵌套层数。工作线程不会继承创建者的层数。
  这两个接口不创建线程，不结束进程级客户端库，也不移动或关闭连接、语句及结果集。
  每个线程应自行建立连接并在任务结束前释放资源，避免并发使用同一连接。
- Windows 锁定的 MariaDB Connector/C 3.4.11 中，线程初始化函数直接返回成功，
  结束函数为空。封装仍按驱动约定配对调用。原生测试单独模拟初始化失败，验证可重试与嵌套清理。

## 检查客户端缓冲区与查询流量

[标签批量估算](examples/driver_profile.xl)离线读取 `mysql.driverInfo()`，按每张标签 64 字节估算 64 张的发送量。快照包含 Connector/C 的线程安全和嵌入式构建标志、客户端全局的最大包大小和初始网络缓冲区长度。发送时还要考虑协议开销、会话选项和服务端限制。即使 `threadSafe` 为真，单个连接仍需串行使用。

[装箱单查询](examples/query_budget.xl)用同一连接比较读取 8 KiB 全文和仅查询字节数的传输成本，检查汇总请求与回复合计是否在 1 KiB 内。运行条件与查询范例相同。将环境变量 `XLANG_MYSQL_METRICS` 设为 `1` 可在两个范例中打印具体数值。

- `Connection.metrics()` 和 `AsyncConnection.metrics()` 复制最近一次服务器回复中的状态、服务器能力、MariaDB 扩展能力、客户端能力和驱动的底层收发字节计数。此调用不发送命令。用 `inTransaction()`、`readOnlyTransaction()` 和 `autoCommitEnabled()` 检查状态位。显式事务和自动提交标志可以同时存在。
- `bytesRead`、`bytesSent` 属于当前传输连接。握手、协议、缓冲和压缩会影响数值。只对同一条连续连接取差值。扩展能力位与普通能力位分别保存。
- 在查询和结果组处理完毕后采样。连接关闭、同步行游标未释放、异步仍在等待或尚未取走结果时，读取抛出 `RuntimeError`。快照不持有连接，关闭后仍可读。
- 事件循环中，`waitTimeoutSeconds()` 返回 Connector/C 为本轮等待提供的初始超时秒数，向上取整。`timeoutMs()` 返回扣除已用时间后的剩余毫秒数。未请求超时事件时两者均为 `-1`。

## 在不同字符集和 SQL 模式下处理标签

[回读标签](examples/print_label.xl)在同一个连接中设置 utf8mb4、处理单引号和反斜杠，
再从服务器读取原文 `O'Brien \ 机架 7`。运行条件和下方查询范例相同。

- `db.escape(bytes)` 使用当前连接的字符集和服务器返回的 SQL 模式，不添加外围引号。
  切换 `NO_BACKSLASH_ESCAPES` 后，单引号会写成两个单引号，零字节仍是零字节。
  结果按长度复制。保持同一连接及设置，并通过 `setCharacterSet` 切换字符集。
  普通用户输入和含零字节的二进制列建议直接用预处理参数。标识符不适用此接口。
- `mysql.escapeDefault(bytes)` 对应独立于连接的 `mysql_escape_string`，
  只适合复现驱动默认转义规则，不能据此推断会话的转义结果。
- `mysql.convertCharset(data, source, target, capacity)` 离线调用一次
  `mariadb_convert_string`。例如，`mysql.convertCharset(b"Caf\xe9", "latin1", "utf8mb4", 5)`。
  容量、返回的 `consumed` 和 `data.length` 均以字节计。成功时 `ok` 为 true。
  失败时保留已转换的前缀及原始 `errorCode`。若 `outputFull` 为 true，可扩大容量后用原输入重试。
  字符集名未知、内含零字节或容量为负会抛出 `ValueError`。
- 当前 Windows 驱动没有启用 iconv，返回 `unsupported=true`。需要处理这种情况并保留原始数据。
  启用 iconv 的构建沿用上游目标编码的转写规则，转换成功也可能损失原信息。

## 给连接标记应用和批次

运行 [batch_tags.xl](examples/batch_tags.xl) 可离线准备两批标签，分别输出 `Receiving B-14` 和 `Packing B-15`。传给已有的连接代码时，可使用以下写法。

```xl
auto tags = mysql.ConnectionAttributes()
tags.add("app", "warehouse")
tags.add("batch", "B-14")
auto db = mysql.connect(host, port, user, password, attributes=tags)
tags.close()
try
    for entry in db.connectionAttributes()
        if entry.name == "batch" then println(entry.value) end
    end
finally
    db.close()
end
```

- `add(name, value)` 添加非空文本，同名键、空串及内嵌零字节抛出 `ValueError`。修改值可先 `remove(name)` 再添加。删除不存在的键不报错。`clear()` 清空所有项。`entries()` 返回独立快照，顺序由驱动决定。
- `connect` 和 `connectStart` 都在开始握手前复制属性。异步调用返回后即可修改或关闭原配置，等连接成功并结束等待后再读 `connectionAttributes()`。使用过程中请串行访问同一对象。
- 客户端按编码后的键、值及长度前缀计算总字节数。锁定的 Connector/C 拒绝超过 65535 字节的添加请求，绑定抛出 `RuntimeError`。请为驱动自动补入的字段留出空间，避免使用以下划线开头的名称。只写入可以发送给数据库的标记。
- 快照来自客户端选项表。服务端能否记录完整属性取决于服务端能力及其配置。参见[两种连接的测试](test/attribute_sessions.xl)。

## 从内存导入到货记录

[到货单 CSV 范例](examples/inbound_csv.xl)向会话临时表导入三行，再按货号求和，得到 AV-10 共 13 件、AV-12 共 4 件。运行前确认连接器和测试实例都允许 `LOAD DATA LOCAL INFILE`。范例使用现有连接参数，不改动服务端设置。

- `db.localInputEnabled()` 查询客户端的本地输入开关。服务端仍可拒绝请求，执行结果以 `Result.ok()`、`errorCode` 和 `errorMessage` 为准。
- `db.loadLocal(sql, name, data)` 同步执行一条由调用方提供的可信 `LOAD DATA LOCAL INFILE` 语句。把语句中的输入名称同时传入 `name`。例如语句中写 `'inbound.csv'`，第二个参数就是 `"inbound.csv"`。名称只用于按字节匹配。本次调用的读取回调只消费 `data`，不会根据名称打开文件。数据可为空、跨多个传输缓冲区，也可含有零字节。
- 每次调用只接受一次名称匹配的请求。名称不符、重复请求或没有读取数据的普通语句会返回失败结果。不要混用多条语句，输入名称匹配只约束数据读取，不能撤销服务端已执行的 SQL。检查受影响行数和警告，按实际存储引擎和事务决定是否提交。
- 先关闭尚未读完的结果。同一连接上的调用必须串行。读取回调和数据只在本次同步操作中有效，查询结束或失败都会恢复原来的回调和用户数据。异步接口和任意文件读取回调不在此接口的范围内。

### 只允许显式提供的输入

[入库检查](examples/intake_gate.xl)先禁止普通 SQL 读取本地文件，再用 `loadLocal` 向临时表写入两条收货记录，共 17 件。
使用同一连接处理下一份数据时，限制仍然生效。

- 同步和异步连接均支持 `blockLocalFiles()`。它为该连接安装四个处理函数，拒绝普通 SQL 的本地文件请求。
  不改变服务端配置、连接协商的能力位或其他连接。为需要此限制的每个新连接单独设置。
- `localFilesBlocked()` 只报告本绑定安装的拒绝处理函数是否在用。
  返回 `false` 不保证文件可读，`localInputEnabled()` 也不能代替这项检查。
- 同步 `loadLocal`、`loadLocalStream` 仅在本次调用中使用传入的数据，返回后恢复先前的处理函数及用户数据。
  [同步测试](test/local_policy.xl)检查名称不匹配、回调异常、拒绝后继续查询和重置连接。
- `restoreLocalInputDefaults()` 显式恢复 Connector/C 的默认处理函数及客户端上下文。
  若协商和服务器允许，普通 SQL 此后可读取本地文件。只在确实需要该行为且信任对端及 SQL 时使用。
  它会替换当前处理函数，不保留第三方回调。
- 在连接空闲时切换或查询。读取回调中、等待应答、结果仍受连接管理或连接关闭后调用会抛出 `RuntimeError`。
  [异步测试](test/async_local_policy.xl)包含等待、已送出未接收和已完成未取走的结果。
  三个设置和查询调用不产生网络操作。

### 按需提供本地输入

[分批收货](examples/crate_feed.xl)将三个货箱的记录送入会话临时表，核对共 21 件。与上面的 CSV 范例共用测试环境。

- `db.loadLocalStream(sql, name, read)` 在执行期间同步调用 `read(capacity)`。返回 1 到 `capacity` 字节或以 `null` 结束。单个记录可以跨块，零字节会原样传输。空块或过长的块会抛出 `ValueError`。
- 读取期间不要在同一连接上执行操作或关闭连接。回调中可以关闭已有的预处理语句，底层释放操作延迟到读完本次查询响应。回调抛出的异常会传回调用方，结束后恢复原来的回调和用户数据。
- 中断读取时服务端可能已经写入部分记录。需要整批提交时，请先导入临时表，确认行数、值和警告，再按业务规则写入目标表。
- [分块边界测试](test/local_chunks.xl)覆盖空输入、满容量写入和嵌入的零字节。[恢复测试](test/local_chunk_errors.xl)检查名称不符、回调中断和同一连接上的重试。

## 异步分步查询

[可发货数量](examples/async_warehouse.xl)用两个异步连接分别查询库存与预留数量。
两条连接各自提交请求并启动读取，轮流处理事件，最后计算可发货数量 42。

1. 调用 `AsyncConnection.sendQuery(sql)`。只要 `pending()` 为真，就继续用
   `wait` 或 `pollEvents` 和 `resume` 驱动当前操作。
2. 发送完成后检查 `errorCode()`。成功后 `awaitingReply()` 为真，即使当前已无待处理的事件，
   这条连接仍由原查询占用。不能再次发送、执行预处理语句或开始正常关闭。
3. 调用 `readQueryResult(buffered=true)` 后再次驱动事件。缓冲读取完成后用
   `takeResult()` 取回结果。传入 `false` 时用已有的流式接口逐行读取或丢弃剩余行。
   有额外结果集时继续执行 `nextResult()`。
4. 读取启动前的分配失败会保留待读响应，可以再次调用 `readQueryResult()`。
   若决定放弃整个连接，`close()` 会中断未完成的 I/O，不能据此判断服务端操作是否已经执行。

### 放弃本次刷新并关闭连接

[库存预览](examples/stock_preview.xl) 模拟读取耗时两秒的库存。用测试库运行
`xl run examples/stock_preview.xl`，发送成功后只为回复留一次 50 毫秒的轮询。
若仍需等待，就关闭这条连接，显示上次的库存 `Cached availability 42`。
把 `SLEEP(2)` 改为 `SLEEP(0)` 可以试验及时返回时显示的实时库存 45。
连接、发送、结果复制和清理耗时均不包含在这次轮询内。

- 在创建连接的线程、两次驱动操作之间调用 `AsyncConnection.cancelAndClose()`。
  它调用 `mariadb_cancel` 请求中断传输，随后收回挂起的操作、结果和所有命名语句，
  关闭整个连接。已复制出来的 `Result` 可以继续使用。不要并发调用或继续投递旧事件。
- 返回值是驱动原始整数。锁定版 3.4.11 的套接字实现调用 `shutdown` 后固定返回
  `-1`，不能据此判断中断是否生效。已关闭时返回 `1`。再次 `close()` 安全。
  普通退出仍可用 `close()`，正常异步断开用 `startClose()` 并驱动到结束。
- 这不会发送服务器端 `KILL QUERY`。服务端可能继续执行，事务状态也不能由此推断。
  需要后续查询时重新连接。写入超时应先核对业务结果，不能直接重试。

## 分开发送查询和读取结果

[汇总两个仓库的库存](examples/warehouse_totals.xl)在两条连接上各发送一次查询，再反向读取。
示例只使用内联数据，需要两条可用的测试连接，输出 `North 19 South 23 total 42`。

`Connection.sendQuery(sql)` 返回一个 `PendingQuery`。发送过程仍可能等待网络，
调用方可以在读取响应前处理其他工作。需要接入事件循环时使用下文的非阻塞接口。
一条连接只能有一个待处理的查询或活动游标。同一连接被占用时，再次查询、重置或执行
预处理语句会被拒绝。独立连接可以各自保留一个待处理的查询。

- `sent()` 只说明发送阶段是否成功。即使发送成功，服务端仍可能在读取时返回 SQL 错误。
- `readResult()` 返回第一组结果并处理后续响应，后续错误也会反映在结果状态中。
  `readAll()` 保留每一组结果，适合存储过程。读取失败时检查结果中的错误码、SQLSTATE 和消息。
- `readRows(buffered=false)` 把响应交给 `Rows`，可以流式读取、切换结果集或选择缓冲后定位。
  此时关闭原查询不会关闭游标。调用 `Rows.finish()` 或 `Rows.close()` 后才能复用连接。
- `finish()` 丢弃所有行并返回最终诊断。`close()` 也会排空响应，但忽略诊断。
  放弃未读查询时，这些操作和析构都可能等待服务器。它们不取消服务器上的查询。
- 每个响应只能领取一次。重复关闭安全。显式关闭连接后，未领取的请求会失效。
  `isOpen()` 可用于检查请求是否仍可读取。

## 批次结束后重置连接

[清空发货批次](examples/dispatch_session.xl)设置本批配送区域，读取后重置当前连接，再确认下一批看不到之前的会话变量。范例只使用当前会话，不需要建表。应使用独立测试连接，重置会结束未提交事务并丢弃临时表等会话状态。

- `Connection.resetConnection()` 成功返回 true，服务器拒绝时返回 false，可读 `errorCode()` 和 `errorMessage()`。先关闭活动行流和所有预处理语句，保留它们调用会抛出 `RuntimeError`。重置后，使用前重新设置应用依赖的会话变量。
- `Connection.serverStatistics()` 复制服务器返回的原始统计行。命令失败会抛出异常。统计项和格式随服务器版本而异。
- `AsyncConnection.resetConnection()` 和 `requestStatistics()` 通过现有等待或事件循环接口完成。首先取走之前的结果，读取完所有结果组，并在重置前关闭所有已准备的语句。完成后检查 `errorCode()`。统计命令开始时清空上次结果，成功后 `lastStatistics()` 返回快照，其他命令不会覆盖它。尚未请求、请求未完成或请求失败时返回 `null`。

## 直接执行和执行前检查

[运费报价](examples/freight_quote.xl) 通过绑定参数查询临时费率表，西区四件包裹的运费为 19。只读取 SQL 内联数据，不创建业务表。运行时沿用本页的测试连接设置。

- `db.executeDirect(sql, parameters)` 和 `executeDirectAll` 采用 Connector/C 的直接执行接口。数组中的元素依次绑定到占位符，可以是文本、空串或 SQL NULL。SQL 和文本都不能包含零字节。二进制数据请改用可重用语句的 `bindBytes`。
- 驱动会根据服务器能力和连接配置决定是否合并准备与执行。不能假定每台服务器都能减少一次往返。调用前明确参数数量，逐项匹配占位符。需要复用时仍可通过 `prepare` 准备一次、多次执行。
- `statement.resultFields()` 在执行前就能复制结果列的名称、原表、类型等信息。写入语句无结果列时返回空数组。只在没有活动游标时读取，副本可在语句关闭后继续使用。`parameterCount()` 返回占位符数量，锁定驱动没有返回参数描述的实现，`parameterFields()` 因此返回 `null`。
- `executeDirectAll` 会保留前面已成功的结果以及随后发生的错误。`executeDirect` 读取首个结果，收尾时也会报告后续错误。[多结果集测试](test/direct_groups.xl) 需使用测试存储过程。
- `tools/check_native_extlib.py mysql --mysql-direct-only` 可单独复测参数、结果列和报价范例，使用独立测试账户与临时表。它不依赖存储过程夹具。

## 字符集与连接信息

[离线估算标签批次](examples/label_payload.xl) 根据客户端字符集的最大编码宽度，计算 4096 字节净载荷能容纳多少条最长 32 个字符的标签。范例保留二进制标记开头的零字节。实际入库时另计行格式、长度字段和协议开销。

- `mysql.characterSetInfo("utf8mb4")` 按名称查询客户端内置表，`mysql.characterSetInfo(8)` 按排序规则编号查询。无需连接服务器。未知项返回 `null`，名称含 NUL 或编号超出无符号 32 位范围时抛出 `ValueError`。驱动可能把别名或兼容编号映射到标准条目。
- `db.characterSetInfo()` 读取当前会话的编号、状态、字符集名、排序规则和每字符最小、最大字节数。快照中 `codePage` 和 `encoding` 由客户端内置表补充。目录、编码与注释允许为空，驱动提供的空字符串会保留。切换字符集、执行其他语句或断开连接后仍可读取快照。
- `db.serverName()` 读取驱动识别的服务端产品名，网络连接说明见 `db.hostInfo()`。`db.isMariaDB()` 采用驱动对服务端版本的判断。`db.tlsCipher()` 返回协商的密码套件，驱动未提供时返回 `null`。
- `db.lastInfo()` 复制上一条命令的附加说明，例如多行插入的统计。请在下一个命令前读取，无说明时返回 `null`。所有连接方法都要求会话已打开且没有未关闭的行游标。
- `mysql.hexString(data)` 将字节编码为大写十六进制，保留嵌入的零，不附加 SQL 引号或前缀。数据库写入仍应使用参数绑定。

## 查询与事务

| 调用 | 用途 |
| --- | --- |
| `db.query(sql)` | 同步执行单条 SQL。 |
| `db.executePrepared(sql, parameters)` | 一次性预处理查询或更新，接受 `array<string?>`。沿用旧接口的 C 字符串规则，内嵌 NUL 会抛出 `ValueError`。 |
| `db.prepare(sql)` | 返回可重用的 `Statement`。检查 `ready()` 后绑定参数和执行。 |
| `db.autocommit(false)`、`db.commit()`、`db.rollback()` | 控制事务。返回 `false` 时立即读取连接的 `errorCode()`、`sqlState()` 和 `errorMessage()`。 |
| `db.ping()`、`db.selectDatabase(name)`、`db.setCharacterSet(name)` | 检查连接，选择数据库，设置连接字符集。 |
| `mysql.clientInfo()`、`mysql.clientVersion()` | 读取 Connector/C 版本。服务器版本、协议、主机、线程和字符集由连接的同名信息方法提供。 |

`query`、`executePrepared` 和 `Statement.execute` 生成独立的 `Result` 快照。`ok()`、`errorCode`、`sqlState`、`errorMessage` 表示执行结果。
`affectedRows`、`insertId` 和 `warningCount` 取自首个结果。`cell(row, column)` 从零开始，返回可空字节串，
区分 SQL NULL、空串和二进制 NUL。预处理查询由 Connector/C 将数值、日期和时间转为文本。
`fields` 保存列名、原始列名、表名和原始表名、数据库、目录、字段类型、标志、字符集编号、精度和长度。
字段类型和标志见 `src/fields.xl`。Windows 的 3.4.11 SDK 提供 `MYSQL_TYPE_VECTOR`，Linux 的 3.4.9 缺少该枚举。
这三个方法调用存储过程时只返回首组结果，后续结果自动清理。后续错误会使整个快照失败并丢弃数据行。

## 确认当前连接是否可见

[检查会话可见性](examples/session_visibility.xl)读取当前连接 ID，在服务器允许查看的会话中
查找该 ID。成功时只输出 `Current session visible`。返回的列可能包含账号、来源和正在执行的
SQL，避免把整份结果写入日志。检查自己的连接无需查看其他账号的会话。

- `db.listProcesses()` 发送固定的 `SHOW PROCESSLIST`，返回 `Result` 快照。第一列是连接 ID。
  可见范围取决于服务器的授权，列数和字段内容随服务器而异。行数据可以在关闭连接后读取。
- `db.listProcesses(true)` 使用 Connector/C 已弃用的 `mysql_list_processes`，仅供兼容旧协议。
  本地 MySQL 8.4.13 拒绝旧命令，返回 `1047` 和 `08S01`。MariaDB 10.11.18 两种调用均成功。
  请检查 `ok()`、`errorCode` 和 `sqlState`，调用不会自动改发另一条请求。
- 有未读的分步查询、流式行集，或连接已关闭时，两种调用都会抛出 `RuntimeError`。
  先读完或关闭相应句柄后才能复用连接。

## 检查库表和导入列

[导入检查](examples/check_import.xl)创建一张临时发货表，读取必填列、数量类型和计量单位默认值，关闭连接后再核对导入约束。

- `Connection.listDatabases(pattern="%")` 和 `listTables(pattern="%")` 返回当前账号可见的数据库和所选数据库的表。用 `Result.cell(i, 0)` 读取名称。列表受到账号权限和服务器对临时表的可见性规则影响。
- 普通查询和预处理语句的字段不包含列的默认值。即使返回的数据是数据库插入行时自动填入的值，`Field.defaultValue` 仍为 null。需要列默认值时使用同步或异步的 `listFields`。
- `listFields(table, pattern="")` 请求当前库中表的列，结果在 `fields` 和 `columnNames` 中，行数为零。服务器未提供默认值时 `Field.defaultValue` 为 null，空字符串对应长度为零的字节串。返回值不一定是建表时显式指定的值。例如测试用的 MySQL 8.4 对未写 DEFAULT 的整型主键返回文本 0，同时设置 `NO_DEFAULT_VALUE_FLAG`。驱动通过以零结尾的文本传递默认值，无法还原嵌入的零字节。一般查询不返回列默认值。
- `Field.typeName`、`formatName` 是 MariaDB 额外返回的类型和格式名称，缺失时为 null。它们是独立的字节副本。通用类型仍读取 `fieldType`。
- 模式支持 `%` 和 `_`。库名和表名模式分别最多 232、235 字节，不接受单引号和反斜线。字段查询要求表名非空，表名加模式最多 126 字节。所有参数拒绝零字节。超出锁定驱动的输入范围会抛出 `ValueError`。
- 请先关闭活动行游标。连接已关闭或游标占用时抛出 `RuntimeError`，服务端查询错误通过 `Result.ok()`、`errorCode`、`sqlState` 和 `errorMessage` 检查。Connector/C 已将库表枚举函数标为过时，依赖这些函数的代码应保留对应版本的驱动。

## 多结果集

`db.queryAll(sql)`、`db.executePreparedAll(sql, parameters)` 和 `stmt.executeAll()` 按服务器返回顺序
提供 `array<mysql.Result>`，包括过程结束时不带列的状态结果。逐个检查 `ok()`。
如果过程先返回数据再报错，数组会保留成功的各组快照，末项记录失败信息。示例见
[多结果集测试](test/multiple.xl)。连接默认关闭分号分隔的多语句执行。存储过程可以直接返回多个结果集，不必开启这个选项。

只有需要在一次请求里执行多条固定 SQL 时，才调用 `setMultiStatements(true)`。同步版返回布尔值，异步版需要像 `ping()` 一样等待并检查 `errorCode()`。同步版用 `queryAll` 逐个检查结果，异步版循环使用 `takeResult()`、`moreResults()` 和 `nextResult()`。第二条语句也可能失败，第一条语句的成功结果仍可读取。请在消费完全部结果后调用 `setMultiStatements(false)`。不要把用户输入拼进 SQL，带参数的单条语句请使用预处理接口。

[同步开关](test/multi_switch.xl) 和 [异步开关](test/async_multi_switch.xl) 演示开启、读取、关闭和错误恢复。连接有待收回复或未消费的结果时拒绝切换。

## 逐行读取与定位

[分批打印装运标签](examples/shipment_pages.xl)每页最多读取两行，输出 `2 sheets A17 B21 / C04`。

- `Rows.readPage(limit)` 接受正整数。返回本组内最多指定行数的副本，不预读下一行，也不切换结果组。
  行大小仍取决于列值。每次读取后检查 `ok()`，空页表示本组没有更多可读的行。最后调用 `finish()` 检查后续组的错误。
- `inputComplete()` 返回文本结果的 `mysql_eof` 标志。流式读取刚好填满最后一页时，驱动可能还没读到结束包。
  缓冲结果从第一行读取之前就为真，定位到开头也不会变。不要用这个值判断还有没有行。
  预处理语句的 `MYSQL_RES` 只表示元数据。预处理结果、无列的语句和出错结果均返回 `null`，关闭后再调用会抛出异常。

[报表范例](examples/read_pages.xl) 演示两种读法。`db.rows(sql)` 按需取下一行，`read()` 返回
`Row?`。每行的 `values` 为可空字节串数组。返回 `null` 后检查 `ok()`、`errorCode()`、`sqlState()`
和 `errorMessage()`。`nextResult()` 丢弃当前组未读行，再移至下一组。返回 `false` 时同样检查错误。
`affectedRows()`、`insertId()` 和 `warningCount()` 读取当前组开始时的状态。
`columnCount()` 和 `field(i)` 可按下标访问字段，`seekField(i)`、`fieldPosition()` 和 `nextField()`
提供独立的列遍历位置。已读的行与字段副本在再次取数、切换结果集和关闭连接后仍然有效。

`db.rows(sql, buffered=true)` 将当前结果集缓存于驱动，支持 `rowCount()` 与从零开始的 `seek(i)`。
`mark()` 保存下次读取的位置，包括末尾。`restore()` 可反复恢复，切换结果集后标记失效。
未缓存的流不能定位。两种模式都会独占连接。读取期间请勿在同一连接执行其他命令，
已打开的语句可关闭，原生关闭操作会推迟到游标释放后。`Rows` 持有连接，显式关闭连接则立即使游标失效。

### 预处理语句的结果游标

[报价比较](examples/compare_offers.xl) 绑定最高可接受的价格，在按价格排序的结果中保存第二行位置，定位到最后一行读取入选上限后返回第二行。示例只查询内联数据，无需建表。

- 完成参数绑定后调用 `stmt.rows()`，返回与 `db.rows` 相同的 `Rows`。驱动缓冲当前结果集，xlang 在调用 `read()` 时逐行复制。大结果仍占用驱动内存。
- `rowCount()` 和 `seek(i)` 访问当前结果集，编号从 0 开始。读到末尾仍能恢复此前的书签。调用 `nextResult()` 后清除旧书签，先检查 `ok()` 再区分结束和错误。
- 游标独占连接。此时不能重绑、重置、重新执行语句或开始其他查询。可先关闭语句，游标继续可读。显式关闭连接后游标立即失效，已经读取的字段和行仍可使用。
- 绑定缺失等执行错误可以通过游标查询。需要获知未读结果的错误时调用 `finish()`，该方法会释放游标并更新语句诊断。仅需回收资源时可在 `finally` 中调用 `close()`。

用 `try` 和 `finally` 保证 `rows.close()`，提前退出时它会读完并丢弃其余结果，可能等待服务器响应。
需要检查丢弃期间的错误时，调用 `rows.finish()`，它会关闭游标并返回只含诊断的 `Result`。
`close()` 可重复调用。`finish()` 只能在游标打开时调用。

## 会话变化

在服务器启用相应跟踪后，完成 SQL 并关闭游标，随即调用 `db.sessionChanges(kind)`。
返回 `array<bytes>` 副本，按驱动顺序保留长度。`SESSION_TRACK_SYSTEM_VARIABLES` 依次给出变量名和值。
其余类型为 `SESSION_TRACK_SCHEMA`、`SESSION_TRACK_STATE_CHANGE`、`SESSION_TRACK_GTIDS`、
`SESSION_TRACK_TRANSACTION_CHARACTERISTICS` 和 `SESSION_TRACK_TRANSACTION_STATE`。
下一条命令可能覆盖驱动的历史状态。用 SQL `USE` 跟踪库名变更，Connector/C 的 `selectDatabase`
走独立命令，不能保证产生跟踪项。[会话测试](test/session_changes.xl) 使用 MySQL 8.4。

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

## 异步批量入库

[入库范例](examples/async_arrivals.xl) 在临时表中按库位汇总三张到货单。库位 A 共 16 件，B 共 4 件。
连接完成后用 `db.supportsBatch()` 检查服务端能力。不支持时可在发送数据前选择逐行执行。

1. 用 `prepare` 或 `prepareNamed` 准备写入语句，等待完成。每条命名语句有独立的批次。
2. 绑定参数并用 `addBatch()` 保存一行。它只复制数据。失败时立即读取连接的 `sqlState()` 和 `errorMessage()`。
3. 调用 `executeBatch()` 后，按 `pending()` 驱动等待。即使参数错误或服务器不支持而立即结束，也须用 `takeResult()` 取走结果。等待期间或有未领取结果时，不能清空批次或切换语句。
4. 执行成功或失败后仍可查询 `batchSize()`。用 `clearBatch()` 清空行，或用 `execute()` 执行最后一次单行绑定。分块长数据需要先完成单行执行或 `resetStatement()`。
5. 用事务保护多行写入。断开连接不会告知客户端服务器是否已经提交，不能凭通信错误自动重发。取消等待时关闭整个异步连接。

## 按固定行距写入传感器读数

[传感器范例](examples/sensor_rows.xl) 在临时表中保存设备名、整数读数和可空二进制标签。
在测试库执行 `xl run examples/sensor_rows.xl`，输出每台设备的最高读数和非空标签数。

```
A 22 2
zone-2 14 0
```

`Statement.executeRowBatch(maxBytes=67108864)` 和 `AsyncConnection.executeRowBatch(maxBytes=67108864)`
使用和 `executeBatch()` 相同的输入队列、参数类型、指示值和服务器能力检查。
同步调用返回 `Result`，异步调用完成后用 `takeResult()` 取结果。支持批量协议时，
驱动使用 `STMT_ATTR_ARRAY_SIZE` 和 `STMT_ATTR_ROW_SIZE` 读取连续行。异步等待期间不能修改队列。
范例会先检查 `supportsBatch()`，只在服务不支持批量协议时选择单行执行。

每列按本批最长值预留空间，适合长度相近的记录。`maxBytes` 只限制临时行数组，
含长度、指示值、对齐和跳过行的空间，默认 64 MiB。它不限制原队列、驱动分配和传输数据。
参数范围为 1 到 4294967295 字节，越界抛出 `ValueError`。超过预算返回 SQLSTATE `22001`，
分配失败返回 `HY001`。这两种准备错误发生在发送之前，原队列保留，可调整预算或改用
`executeBatch()` 的回调方式。执行阶段发生错误时需先检查事务状态，避免重复入库。

## 批量入库

[入库范例](examples/bulk_stock.xl) 使用临时 InnoDB 表，按货号汇总为 `clips 50` 和 `pens 18`。用本节前面的连接环境变量运行 `xl run examples/bulk_stock.xl`，账号需要在示例数据库中建临时表的权限。

1. 为不返回结果列的 INSERT、UPDATE 或 DELETE 创建同步 `Statement`。先查 `supportsBatch()`。仅支持 MariaDB 批量协议的服务端能够执行 `executeBatch()`，不支持时返回 SQLSTATE `HYC00`。范例在事务开始前选择批量或逐行方式，不会重放报错的批次。
2. 为每个参数绑定值，调用 `addBatch()` 保存这一行。它返回布尔值，失败时查看 `sqlState()` 和 `errorMessage()`。之后可以只修改发生变化的参数。每列第一次绑定实际值后，其类型和有无符号必须保持一致。首行缺参数返回 `07001`，类型冲突返回 `07006`。失败不改变已有队列。
3. `bindNull(i)` 写入 SQL NULL，`bindDefault(i)` 请求列默认值，`bindIgnore(i)` 用于更新时保留原字段。`addBatch(true)` 记录一条整行跳过标记，计入 `batchSize()`。只有跳过标记的队列不能执行。默认值与忽略标记仅适用于批量操作。分块长数据未完成时请先执行单行或 `reset()`。
4. `executeBatch()` 使用 Connector/C 的数组大小和原生参数回调发送一次批量请求。所有行都由语句持有，文本和二进制按长度复制，执行期间不调用 xlang 代码。检查返回的 `Result`。提交与回滚由调用方管理，受影响行数可能与输入行数不同。
5. 队列在执行成功、失败或 `reset()` 后仍保留。用 `clearBatch()` 释放所有行，或直接关闭语句。清空队列不会清除当前单行绑定。大批量导入时分批清理，避免长时间保留全部数据。

`test/bulk.xl`、`test/bulk_errors.xl` 在普通 MySQL 上核对不支持分支。在 MariaDB 上设置 `XLANG_MYSQL_REQUIRE_BATCH=1` 以强制验证协议路径。可用 `tools/check_native_extlib.py mysql --mysql-bulk-only` 单独运行六项批量验收，自动设置该变量。原生测试程序加 `--bulk-only` 可单独核对批量路径和分配失败，默认仍运行完整原生回归。

## 非阻塞连接

`connectStart(host, port, user, password, ...)` 返回 `AsyncConnection`。参数与 `connect` 相同，
`timeout` 以秒计，同时设置连接、读和写的驱动超时。创建连接、发送命令和断开均可立即完成。
在创建连接的线程上使用它，每次先检查 `pending()`。使用数字地址可避开可能同步执行的域名解析。
参见 [双连接报表](examples/async_reports.xl) 和 [外部事件循环测试](test/async.xl)。

```xlang
while db.pending()
    db.wait(50)
end
if db.errorCode() != 0 then throw RuntimeError db.errorMessage() end
db.query("SELECT 42 AS value")
while db.pending()
    db.wait(50)
end
auto result = db.takeResult()
if not result.ok() then throw RuntimeError result.errorMessage end
```

| 调用 | 行为 |
| --- | --- |
| `events()`、`pollSocket()`、`timeoutMs()` | 返回等待掩码、借用的套接字和剩余驱动超时毫秒数。空闲时掩码为 0，套接字或期限不可用时返回 -1。每次推进后重新获取，禁止关闭借用的套接字。 |
| `pollEvents(ms)`、`resume(mask)` | 前者只等待，后者将已就绪的非零事件交给驱动。可接入自己的事件循环。掩码使用 `MYSQL_WAIT_READ`、`MYSQL_WAIT_WRITE`、`MYSQL_WAIT_EXCEPT` 和 `MYSQL_WAIT_TIMEOUT`，仅在驱动期限到达后报告超时。 |
| `wait(ms)` | 一轮等待及推进，返回操作是否结束。传入 0 立即轮询。轮询区间结束不会取消查询或缩短驱动超时。完成后检查 `errorCode()`、`sqlState()` 和 `errorMessage()`。 |
| `query(sql)`、`takeResult()` | 缓存一组文本结果，调用方只可取一次。快照保留字段、二进制列、NULL、受影响行及错误，关闭连接后仍可使用。 |
| `moreResults()`、`nextResult()` | 取走当前组后再启动下一组，逐组等待和取回。包括过程末尾的状态包和后续错误。未取完前不能开始另一条查询。 |
| `ping()`、`selectDatabase(name)`、`setCharacterSet(name)`、`autocommit(on)`、`commit()`、`rollback()` | 启动对应操作，使用同一套等待和诊断方法。 |
| `startClose()`、`close()` | 前者从空闲状态开始正常断开，仍须推进。后者可以重复调用，也可以中断正在等待的 I/O 并回收连接。中断客户端连接不保证服务器上的语句未执行。 |

默认按组缓存文本查询结果。处理大表时可像[逐行统计范例](examples/stream_report.xl)一样使用下列步骤。

1. 用 `query(sql, buffered=false)` 或 `nextResult(false)` 启动流式读取，等待完成并检查错误。
   无行集的语句直接取回状态。返回行集时，`streaming()` 为真，用 `streamFields()` 复制字段信息。
2. 每次 `fetchRow()` 后等待完成，检查错误。`rowReady()` 为真时，用 `takeRow()` 取走独立的行快照。
   只有取走后才能请求下一行。也可调用 `discardRows()` 丢弃当前行及本组剩余行，仍须等待操作结束。
3. 读到组尾或丢弃完成后，`takeResult()` 返回状态和诊断，已读的行不会重复保存在结果中。
   用 `moreResults()` 检查下一组。各组可独立选择是否缓存。处理过程中直接关闭会断开连接。

预处理语句仍使用同步连接。

### 异步检查导入列

[送货单范例](examples/delivery_columns.xl) 先建立一张会话临时表，再核对商品编号、数量、装卸区的列名和顺序，连接关闭后表会自动移除。

`AsyncConnection.listFields(table, pattern="")` 发起字段查询。等待操作结束后，即使表不存在，也需要用 `takeResult()` 取出结果或错误快照。字段信息保存在 `fields` 和 `columnNames`，无匹配列时返回空列表。表名和匹配模式的 UTF-8 数据合计最多 126 字节，都不能含零字节。底层为这两个参数保留独立副本，调用方无需在等待期间保留字符串。

### 非阻塞预处理语句

[补货清单范例](examples/async_restock.xl) 在临时表中复用带参数的写入语句，再按库存阈值逐行读取结果。
每个 `AsyncConnection` 可以持有多条预处理语句，同一时刻只有一条语句处于选中状态。准备、发送长参数、执行、重置和关闭都通过
`pending()`、`wait()` 或 `resume()` 推进。与连接操作一样，结束后应检查 `errorCode()`。
参数绑定只操作本地缓冲区，无需等待。

1. 调用 `prepare(sql)` 并等待。语句空闲可用时 `statementReady()` 为真。
   通过 `parameterCount()` 获取参数个数。占位符从 0 编号，绑定方法与同步 Statement 相同，
   包括数字、文本、二进制、时间和 NULL。语句在准备失败时自动释放，可以直接重新准备。
2. 对已绑定的文本或二进制参数可重复调用 `sendLongData(index, bytes)`。
   先绑定所有参数，每个分块都要等操作完成。首块发送成功后参数锁定，直到执行或者 `resetStatement()` 成功。
   重置会清空分块数据，保留正常绑定。
3. `execute()` 完成后使用 `takeResult()`。传入 `execute(false)` 可按上述逐行步骤读取。
   存储过程逐组调用 `nextResult(buffered)`，每组可分别选择读取方式。要先处理最后的状态包或错误，
   才能重新绑定或发起新命令。结果和行的副本可以在关闭连接后继续使用。
4. 通过 `closeStatement()` 释放语句后可准备另一条 SQL。`startClose()` 会依次关闭语句和连接。
   需要中断正在等待的 I/O 或丢弃未处理的数据时，可以直接 `close()`。

### 交替执行多条语句

[库存预留](examples/async_pick.xl)使用临时表演示事务提交与回滚。`reserve` 在余量足够时扣减，
`balance` 查询同一商品的剩余数量。两条语句均只准备一次，各自保留商品编号参数。

- `prepareNamed(name, sql)` 成功后选中新语句。名称区分大小写，允许中文，拒绝空名称、零字节或重名。
  创建失败不会移除旧语句。原有 `prepare(sql)` 要求尚无语句，它创建的未命名语句使用空串作为选择键。
- `selectStatement(name)` 在本地切换语句，各自保留绑定参数和已发送的长参数片段。每次网络操作都要先等待结束。
  缓存结果必须取走，流式结果必须读完或丢弃并取走状态，存储过程还需逐组处理至末尾。
- 空闲时 `statementCount()` 返回保留的语句数。`statementName()` 在没有语句或忙碌时返回 `null`。
  `closeStatement()` 只关闭选中的语句，成功后回到最近使用的另一条语句。`startClose()` 依次关闭所有语句再关闭连接。
  `close()` 可以中断未完成的操作。不要从多个线程同时操作同一连接。

## 构建与测试

使用 `tools/stage_service_extlib.py mysql` 构建候选。范例需要独立测试数据库，它从 `XLANG_MYSQL_HOST`、`XLANG_MYSQL_PORT`、`XLANG_MYSQL_USER`、`XLANG_MYSQL_PASSWORD` 和 `XLANG_MYSQL_SOCKET` 获取连接设置。`examples/query.xl` 预期输出 `MySQL query ok`。`test/integration.xl` 使用临时表覆盖参数、二进制结果、错误和回滚。

Linux 的 Connector/C 若将 `caching_sha2_password` 或 `sha256_password` 编译为独立插件，请在打包时用 `--plugin` 提供同批次的插件文件。连接从扩展库的原生目录加载这些插件。

`examples/prepared_query.xl` 演示参数复用。运行 `python tools/check_native_extlib.py mysql --cli <xl> --package-root <候选根目录>` 检查示例和测试的静态检查、JIT 和独立 AOT。
运行服务测试时，先在隔离实例里用 `SELECT @@character_set_database` 核对所选测试库的默认字符集。建议使用 `utf8mb4`。`test/prepared.xl` 等用例创建的临时表继承库的字符集。即便客户端连接使用 UTF-8，临时表的文本列也需要能保存中文。不要为运行测试改动已有业务实例。Windows 客户端要求 TLS 时，请给临时服务配置可验证的证书。

普通测试需要测试账号在 `mysql` 库创建临时表。在全新隔离实例中执行一次 `test/procedures.sql`，设置 `XLANG_MYSQL_PROCEDURES=1` 可追加存储过程测试。该脚本会创建专用数据库和两个过程。

开发树中的 `native/statement_test.c` 单独编译并链接相同的 Connector/C 库，测试桥接层分配失败、提前退出和关闭顺序。
Linux 将测试程序和插件放在同一目录。`tools/check_mysql_api.py --sdk-root <mysql.h 所在目录> --output <报告>` 使用 Clang 检查直接声明和常量。生成的头文件目录通过 `-I` 提供，交叉检查 Windows x64 时使用 `--target x86_64-w64-windows-gnu`。
