# PostgreSQL 客户端

使用 PostgreSQL 官方 [libpq](https://www.postgresql.org/docs/current/libpq.html)。`postgresql.connect(connectionInfo)` 建立连接并将客户端字符编码设为 UTF-8。`Connection.query(sql, parameters)` 使用 `PQexecParams` 执行单条语句。参数是 `array<string?>`，`null` 表示 SQL NULL。可以使用 `BEGIN`、`COMMIT` 和 `ROLLBACK` 执行事务，并用 `transactionStatus()` 查询 libpq 的状态。

`Connection.withTransaction(body)` 把连接传给同步回调。返回 `true` 提交，返回 `false` 回滚，抛出异常会先回滚再传递异常。已在事务中时只管理本层保存点，同名外层保存点仍可使用。SQL 失败后即使回调返回 `true`，也会回滚并报错。延迟约束等提交错误会带上 SQLSTATE。`examples/transactions.xl` 演示多件商品一起预留，任意一件缺货便撤销本单全部扣减。设置 `XLANG_PG_CONNINFO` 后用 `xl run` 运行，数据只写入临时表。

调用前需读完已有结果并退出管线。回调仅使用已完成的同步操作，禁止并发使用该连接、手动结束事务、改动托管保存点或留下未完成的 COPY。作用域内会阻止关闭、重置、发起异步查询及进入管线。库无法撤销用户直接执行的 `COMMIT`。断线、协议状态异常或清理失败时应丢弃连接，提交结果不明时先核对业务数据。

`PQTRANS_*`、`PGRES_*`、`PQ_PIPELINE_*`、`PG_DIAG_*`、版本特性及限制宏可直接按 SDK 名称使用。旧名称保留。`atooid(text)` 遵循所在平台的 `strtoul` 十进制前缀转换，拒绝内嵌 NUL，不能用于严格校验用户输入。

查询结果复制为语言对象，可在连接关闭后读取。`Result.ok()`、`status`、`sqlState` 和 `errorMessage` 保留命令或查询的诊断。使用 `cell(row, column)` 按零基索引读取可空文本值。参数数组在调用期间投影为 C 指针列表。C 适配只调整 `PQexecParams` 的参数位置，并填入原生文本格式默认值。

`query` 仍是同步文本快照入口。需要原生结果、二进制参数或流式操作时，使用
`execute`、`executeParams` 或 `executePrepared`。它们返回独立持有 `PGresult` 的
`QueryResult`。用 `close()` 提前释放，用 `cellBytes()` 读取精确长度的字段。
二进制字段使用 PostgreSQL 的服务端类型格式，空值和空字节串分别返回 `null` 和
`b""`。文本访问要求客户端编码为 UTF-8。

`Parameter(text, oid?)` 提供文本参数，`Parameter.binary(bytes, oid?)` 提供二进制参数。
两者均可传入 `null` 表示 SQL NULL。带类型的执行入口将参数转为 libpq 的
指针、长度、格式和类型数组，发送前保留源数据。预处理语句和游标入口提供
`prepare`、`describePrepared`、`describePortal`、`closePrepared`、
`closePortal` 及其异步版本。

`Connection.start()` 配合 `connectPoll()` 建立非阻塞连接。可用
`pollSocket()` 等待可读或可写，截止时间使用 `clockMicroseconds()` 同一时钟的绝对值。
连接成功后可用 `setClientEncoding("UTF8")` 确认文本编码。异步查询用
`sendQuery`、`sendParams` 或 `sendPrepared` 提交，并用 `flush`、
`consumeInput`、`busy` 和 `getResult` 驱动结果处理。单行和分块模式须在
提交请求后、开始读取结果前启用。开启流水线时，每个查询的结果边界可返回
`null`，完成同步点以 `PIPELINE_SYNC` 结果表示。调用方按请求顺序读完结果。

`COPY` 使用 `putCopyData`、`putCopyEnd`、`getCopyData`。读接口保留 libpq 的
原始返回码。正数对应字节数，零表示异步数据尚未到达，-1 表示数据读完，-2
表示错误。数据结束后继续读取最终命令结果。写接口中的零表示本次数据未排队，
调用方可在 socket 可写后重试。一个连接由一个调用方独占驱动。

`nextNotification()` 取出已缓冲的 LISTEN/NOTIFY 通知，可先用 `consumeInput()`
接收 socket 上的数据。取消请求使用独立的 `CancelRequest`，支持阻塞派发、
非阻塞轮询和复用。取消是否生效由被取消查询的结果确认。

## 按字节范围读取大对象

[运单附件](examples/label_attachment.xl)将标签头、二进制标志和货号分三次写入一个大对象，
再跳过前六个字节，分两次读回货号 A-17。它需要一个允许创建大对象的测试数据库。运行完回滚外层事务。

- `storeLargeObject(source)` 创建并返回大对象 OID。回调以 `bytes` 提供下一块，空块会跳过，
  返回 `null` 表示结束。写入失败、短写或回调抛错都会回滚本次操作。
- `streamLargeObject(oid, sink, chunkSize=65536, offset=0, limit=-1)` 从指定字节偏移开始。
  默认读到文件尾，非负 `limit` 限制交付的总字节数。每次回调取得独立的非空字节串，最后一块可短于缓冲区。
  读到末尾或达到限额返回 `true`，接收函数返回 `false` 时立即停止并返回 `false`。回调已产生的外部效果由应用负责。
- 两个方法需要阻塞模式并关闭流水线。没有事务时自动开始并提交一次事务，已有事务中使用保存点。
  保存点释放后，大对象仍受外层事务控制。成功写入且提交后会一直保留，不再需要时请在事务中用 `unlinkLargeObject` 清理。
  回调内不能用同一连接查询或关闭连接。连接中断时需另行核对服务端的提交结果。
- [读写测试](test/object_stream.xl)覆盖空对象、嵌入零、尾块长度和超过 4 GiB 的稀疏偏移。
  [失败测试](test/object_stream_errors.xl)覆盖回调重入、写入途中抛错以及外层事务能否继续使用。

## 用 COPY 分块导入和导出

运行 [入库 CSV 范例](examples/receipts_csv.xl) 前设置 `XLANG_PG_CONNINFO`，指向允许创建临时表的测试库。
程序把两块 CSV 写入临时表，第二行跨越两块。随后由服务端按商品汇总，导出两行并核对 11 件货物。
断开连接后临时表自动删除。

- `writeCopy(sql, source)` 接受一条 `COPY … FROM STDIN`。每次从 `source()` 取得一个
  `bytes`，返回 `null` 时提交结束标记。空字节串不会结束输入。回调抛错时通知服务端取消本次导入，
  清理剩余响应并传播原异常。
- `readCopy(sql, sink)` 接受一条 `COPY … TO STDOUT`。每次把一块独立持有的字节交给
  `sink(bytes)`。返回 `false` 停止回调，绑定仍会读取并丢弃余下数据，可能等待服务端完成。
  返回值为是否完成交付和最终 `QueryResult`。二进制格式含协议头尾，请保留完整字节流。
- 两种操作都需要检查结果的 `status()`。成功时为 `PGRES_COMMAND_OK`，用
  `affectedRows()` 读取服务端报告的行数。服务端拒绝语句或数据时保留原始错误结果。
  在 `withTransaction` 内可以使用这两个同步方法，SQL 错误仍会使当前事务进入失败状态。

仅支持无待处理操作的阻塞连接。回调期间不能再次使用或关闭同一连接。
按单语句扩展查询协议执行，执行后才能确认是否进入预期的 COPY 方向。
请传入可信的 COPY 语句，普通语句在方法报错前可能已经产生副作用。
方向不符时终止输入或读完输出。遇到双向复制或无法恢复的传输错误时关闭连接。
非阻塞、流水线及复制协议需要单独管理，原有低层接口保持可用。

## 限时查询与取消

[可售库存](examples/stock_deadline.xl) 在当前会话创建临时库位表，用参数传入货号，
把两个库位的可售库存相加。按下文配置 `XLANG_PG_CONNINFO` 后运行，应输出
`Available A-17 x 22`。

```xlang
auto sent, rows = db.executeTimed("SELECT $1::int", 5000, [postgresql.Parameter("22")])
```

`executeTimed(sql, timeoutMs, parameters=[], resultFormat=TEXT_FORMAT, cancelTimeoutMs=5000)`
对空闲连接发出一条参数化语句。两个时限均为 1 至 2147483647 毫秒。
请求完整发出后，若等待读取的时间用尽，就在独立连接上发送取消请求。
取消握手和读完原查询剩余响应共用第二个时限。

- `sent` 表示已完成客户端取消请求，查询仍可能先完成。读取 `rows.status()` 和
  `rows.diagnostic(postgresql.DIAG_SQLSTATE)` 判断执行结果。
  服务器的 `statement_timeout` 也可产生 `57014`，此时客户端可能没有发出取消请求。
- 返回最后一个 `QueryResult`，包括提交时才发现的约束错误。读取完整响应后恢复原阻塞模式。
  结果可在连接关闭后读取。大结果会保存在内存中，按批处理请用 `visitChunks`。
- 事务中、流水线中或有查询待处理时拒绝调用。不要传入事务控制语句或 COPY。
  开始发送后，若写入超时、取消或收尾失败、进入 COPY 或未回到空闲状态，会关闭连接并抛错。
  此时写入是否生效须另行核对，不能直接重试。
- 这是 socket 等待时限。参数处理、底层调用和回调本身可能占用额外时间。
  连接由当前调用独占。

## 成批提交多条参数化语句

[到货批次](examples/order_batch.xl) 在连接的临时表里登记两箱货物，然后汇总库存。设置 `XLANG_PG_CONNINFO` 后运行，预期输出 `Received A-17 x 23`。账号需要建临时表的权限。

```xl
auto batch = db.runPipeline([
    postgresql.PipelineQuery("SELECT $1::text", [postgresql.Parameter("A-17")]),
    postgresql.PipelineQuery("SELECT 14 + 9")
], 5000)
try
    if batch.ok() then println(batch.results[1].cell(0, 0) ?? "") end
finally
    batch.close()
end
```

- 使用已读完结果的空闲连接。每个 `PipelineQuery(sql, parameters=[], resultFormat=TEXT_FORMAT)` 对应一条扩展协议语句，支持空值、二进制参数及 `BINARY_FORMAT`。空列表直接返回空批次。所有语句共用一个同步点，服务端通常在同一隐式事务中执行。
- `results` 与请求顺序一致。失败语句保留错误和 SQLSTATE，后续被跳过的语句状态为 `PIPELINE_ABORTED`。即使之前的写入返回 `COMMAND_OK`，整批也可能回滚。提交时才发现的错误单独保留在 `syncError`，应先检查 `batch.ok()`。它只在没有同步错误且所有语句都返回命令或元组成功时为真。
- 收到同步结果后恢复原先的阻塞模式。普通 SQL 错误仍会返回批次，连接可继续使用。各结果独立持有数据，连接关闭后仍可读取。`batch.close()` 关闭所有结果，包括已从数组取出并保留的同一对象。
- `timeoutMs` 默认 30000，取值为 1 至 2147483647。发送与等待共用一个期限。超时、连接异常或协议中断会关闭连接并抛出异常。超时不保证服务端没有执行或提交，请先核对业务状态再决定是否重试。
- 避免在批次中发送事务控制语句或 COPY。托管事务、已有管线或未读完的查询会在发送前被拒绝。需要多个同步点时直接使用底层接口。方法会同时保留全部结果，大结果集可使用 `visitChunks`。

## 逐行读取和复用预处理语句

[库位盘点](examples/bin_totals.xl)在同一连接上只准备一次查询，传入两个库位编号，逐行累加数量。使用测试库的 `XLANG_PG_CONNINFO` 运行，输出 `A17 11 B21 4`。查询的数据来自 `VALUES`，无需创建表。

- `visitRows(sql, visitor, parameters=[], resultFormat=TEXT_FORMAT)` 为普通参数化查询开启 libpq 单行模式。`visitPreparedRows(name, visitor, parameters=[], resultFormat=TEXT_FORMAT)` 使用已准备的语句名。这两种方法都把状态为 `SINGLE_TUPLE` 的结果交给回调，每次一行。
- `visitPreparedChunks(name, chunkSize, visitor, parameters=[], resultFormat=TEXT_FORMAT)` 为预处理语句开启分块模式。即使每次只取一行，回调看到的状态仍是 `TUPLES_CHUNK`。
- 三种方法与 `visitChunks` 使用相同的借用、停止和清理规则。空结果不进入回调。应检查最终结果中的错误，再使用累加值。读取结束后语句仍保留在连接上，可重复调用，或用 `closePrepared(name)` 显式释放。

## 按批读取查询结果

[补货范例](examples/replenishment.xl)用参数指定目标库存，每批只处理两行。设置测试库的 `XLANG_PG_CONNINFO` 后运行，结果为三种商品补货 19 件。数据来自查询中的固定记录，无需建表。

`Connection.visitChunks(sql, chunkSize, visitor, parameters=[], resultFormat=TEXT_FORMAT)` 使用扩展查询协议发送一条语句。请使用没有待取结果的阻塞连接，退出管线和托管事务。批大小必须为正，限制的是每个结果的行数，单行数据仍可能很大。二进制格式用 `cellBytes` 读取。

- 回调接收短期有效的 `QueryResult`。退出回调时自动关闭，需跨批保留时在回调内调用 `copy()`，用完关闭副本。回调中不能关闭或再次操作本连接。
- 返回值的第一项表示回调是否始终允许继续，第二项是调用者拥有的最终 `QueryResult`。即使收到了数据，仍须检查最终的 `status()`，出错时可用 `diagnostic(PG_DIAG_SQLSTATE)` 和 `errorMessage()`。用完关闭最终结果。
- 返回 false 停止投递，仍读完后续结果，后续 SQL 错误会保留在最终结果中。回调抛出异常时也先清理响应再传出异常。两者都可能等待服务器执行结束，不会取消语句或回滚已产生的副作用。
- 请使用专门的 COPY 方法处理 COPY。误传 COPY 或发送后无法启用分批模式时，为避免遗留未完成的协议状态会断开连接。

## Large Object、连接选项与转义

在显式事务中用 `createLargeObject()`、`openLargeObject()` 和
`closeLargeObject()` 操作服务端对象。描述符由 libpq 管理，只在所属连接的
当前事务内有效。默认的 `seekLargeObject()`、`tellLargeObject()` 和
`truncateLargeObject()` 使用 64 位偏移或长度，后缀为 `32` 的方法保留对应
旧接口。`readLargeObject()` 写入调用者提供的 `Buffer`，其当前长度是读入上限，
返回实际字节数，未写入的尾部保留。写操作接受 `bytes` 或 `Buffer`。
`importLargeObject()` 和 `exportLargeObject()` 读写客户端文件。

`connectParams()` 与 `Connection.startParams()` 接收按顺序排列的键和值数组，
可选择展开首个 `dbname` 值。用 `defaultConnectionOptions()`、
`parseConnectionOptions()` 和 `Connection.connectionOptions()`
读取 libpq 的全部选项描述字段。返回值是独立快照，保留 `null` 和空字符串的
差别。连接参数与快照可能包含认证字段。

`escapeLiteral()` 和 `escapeIdentifier()` 返回带引号的 SQL 记号。
`escapeString()` 返回状态和不带外层引号的正文。`escapeBytea()` 返回适用于
当前连接的 bytea 文本，`unescapeBytea()` 将服务端 bytea 文本还原为字节。
无连接的旧版入口使用 `Legacy` 后缀。

## 等待订单通知

[订单发货](examples/dispatch_notice.xl)使用同一个 `XLANG_PG_CONNINFO` 创建两个连接。仓库先订阅以进程号结尾的频道，订单端在事务中发送订单编号。提交后仓库收到 `Dispatch order-71`。范例无需建表，断开连接后订阅自动结束。

- `listen(channel)` 和 `unlisten(channel)` 将频道作为一个完整标识符引用，保留大小写、空格和引号。传入原名即可。`notify(channel, payload="")` 用参数绑定调用 `pg_catalog.pg_notify`。频道不能为空，频道和内容都不能含 NUL。名称和载荷长度遵守服务器限制。
- 订阅变更和发送都受事务控制。提交前不投递，回滚后取消。同一事务内频道和内容都相同的通知会合并。通知不持久化，建议发送记录编号，接收后再查询业务表。
- `waitNotification(timeoutMs)` 要求连接空闲且不处于流水线或事务中。先检查已有队列，再调用 libpq 的 socket 轮询，超时返回 `null`。参数范围为 0 至 2147483647 毫秒，0 只检查当前可用的消息。等待期间不会调用 `getResult`，也不改变阻塞模式。连接或轮询失败时抛出异常。
- `nextNotification()` 仅查询 libpq 已收到的消息，适合已有事件循环的应用。两种调用都返回独立的频道、内容和发送端进程号。请勿从多个线程同时操作一个连接。

## 通知处理、事件和传输诊断

`setNoticeReceiver()` 接收 `NoticeView`，可读取结果状态、SQLSTATE 等诊断字段和
格式化消息。`setNoticeProcessor()` 接收已经格式化的文本，在默认接收器启用时处理
服务端通知。传入 `null` 恢复该钩子的默认处理。旧钩子的闭包保留至连接和相关结果
全部释放，已有结果及其副本可以继续使用原来的通知钩子。

`registerEvents()` 为一个连接登记一个 xlang 闭包，接收注册、连接重置与关闭、
结果创建、复制和销毁六种事件。libpq 以 C 函数地址识别注册。需要多个原生过程时，
使用 `registerNativeEvent()`，并使原生代码和传入的数据指针在连接及相关结果存活
期间保持有效。原生 `PGEventProc` 和 `passthrough` 可按 libpq 的声明使用。
`eventData()` 和 `nativeEventData()` 及其写入方法传递借用指针，调用方管理这些指针。

`NoticeView` 和 `EventView` 在本次回调期间有效。用它们读取回调参数或设置实例数据。
同一连接及参与事件的结果拒绝从托管回调中再次进入或关闭。`callbackFailures()`
统计从托管回调抛出的异常。结果创建时拒绝该事件会停止为该结果登记当前事件处理程序。
`makeEmptyResult()` 生成的结果可用同一连接调用 `fireResultCreateEvents()`。
`QueryResult.copy()` 接受 `PG_COPYRES_*` 位组合，可控制复制的属性、元组、事件和通知钩子。

`sslInUse()`、`sslLibrary()`、`sslAttributeNames()` 和 `sslAttribute()` 查询 libpq 的
TLS 状态与属性。`sslHandle()`、`sslStruct()` 和 `gssContext()` 返回借用句柄，仅在
对应传输上下文有效时使用。`gssEncryptionInUse()` 和 `usedGSSAPI()` 分别查询传输加密
和认证使用情况。`setErrorVerbosity()` 和 `setErrorContextVisibility()` 返回上一个设置，
`verboseErrorMessage()` 单独格式化已有结果的诊断。

## 构造和修改结果

`postgresql.makeEmptyResult()` 创建独立的结果，`Connection.makeEmptyResult()` 还继承
连接的通知钩子和事件登记。用 `ResultAttribute` 指定名称、来源表和列、格式、类型、
长度及修饰值。`setAttributes()` 只在结果尚无列时设置列定义。libpq 可能在分配失败后
留下部分定义，此时返回 `false`，结果保留相关输入名称的存储直至关闭。

`setCell()` 和 `setCellBytes()` 写入现有的行或在行尾追加一行。新行的其他列初始为
SQL NULL。值传入 `null` 表示 SQL NULL，也可写入空文本、空字节串或含 NUL 的二进制值。
读取文本列时，`cell()` 依照 `PQgetlength` 复制完整内容。[扫描标签](examples/scanner_labels.xl)
在本地结果集中检查三条扫码记录，将带内嵌 NUL 的记录送交复核，避免把两个条码误当成一个。
这不改变文本参数和 `setCell()` 对内嵌 NUL 的限制。发送任意字节请使用二进制参数。
libpq 将值复制到结果内，非法行列和原生分配失败返回 `false`。文本接口接受 UTF-8。
有连接事件时，可在填充结果后用同一连接调用 `fireResultCreateEvents()`。

`allocateMemory()` 返回结果持有的原生存储。调用方可在结果打开期间使用该指针，
`close()` 会释放存储。零大小只保留上游的指针返回语义，没有可写字节。`insertedOid()`
和 `insertedOidText()` 提供 libpq 的数值及旧文本查询。旧文本查询遵循 libpq 的线程限制。

## 服务探测和编码查询

`ping()` 使用连接字符串探测服务，`pingParams()` 使用有序的连接选项，并支持展开
`dbname`。两者返回 `PQPING_OK`、`PQPING_REJECT`、`PQPING_NO_RESPONSE` 或
`PQPING_NO_ATTEMPT`，可用来检查服务是否接受连接。调用可能等待连接超时。

`Connection.login()` 对应旧版 `PQsetdbLogin`，省略的参数交由 libpq 使用其默认值。
它保留原生客户端编码和失败的连接对象，可通过 `status()`、`errorMessage()` 和
`clientEncoding()` 查询值。`tty()` 提供兼容接口。`libraryIsThreadSafe()` 查询库的
线程能力，运行时仍须由单一调用者驱动同一连接及可修改的结果。

`encodingId()`、`encodingName()` 和 `validServerEncoding()` 查询 libpq 自己的编码表。
`environmentEncoding()` 读取 `PGCLIENTENCODING` 对应的编码 ID。
`multibyteLength()`、`boundedMultibyteLength()` 和 `displayWidth()` 处理首字符的字节数
或显示宽度。少于四字节的输入在调用前补零，`boundedMultibyteLength()` 遇到首个零字节
结束。三个接口沿用上游对输入前缀的解释。

## 旧版取消与 COPY 兼容接口

`legacyCancelRequest()` 创建独立的 `LegacyCancelRequest`。`dispatch(buffer)` 阻塞派发，
成功时保留缓冲区原样，失败时在给定容量内写入以 NUL 结尾的诊断。空缓冲区丢弃诊断。
用 `close()` 释放请求对象。`requestCancelLegacy()` 直接在连接上执行，失败时写入连接
诊断，须由连接的单一调用者操作。旧版派发使用 libpq 的明文取消路径，`cancelRequest()`
提供继承原连接加密要求的现代接口。最终是否取消成功，以原查询的结果为准。

`getCopyLineLegacy()` 返回 `0` 表示读到行尾，`1` 表示缓冲区装满，`-1` 表示读取失败。
文本行在缓冲区内以 NUL 结尾，读到完整的 `\.` 行表示 COPY OUT 已结束。若曾收到 `1`，
先合并同一行的片段。`getCopyLineAsyncLegacy()` 返回实际字节数、`0` 表示需等待更多输入、
`-1` 表示 COPY OUT 结束或发生错误。异步读的输出按返回字节数使用。

`putCopyLineLegacy()` 和 `putCopyBytesLegacy()` 成功返回 `0`，无法写入返回 `-1`。
在 COPY IN 写完后用 `endCopyLegacy()` 结束并检查完成状态。锁定的两套 libpq 在 COPY OUT
读取结束时已从 COPY 状态切换，随后调用 `endCopyLegacy()` 会返回 `1`。用 `getResult()`
读取 COPY 的最终结果并处理命令串中后续的结果。

## 协议跟踪与文本结果输出

`OutputStream.open()` 返回文件打开状态和可空的流，可选择覆盖或追加。标准输出、标准错误
和 `borrowNative()` 得到借用流。原生借用要求 `FILE*` 来自与 libpq 匹配的 C 运行库，外部
所有者须使流存活至最后一次使用。Windows 构建按 libpq 的 stdio 导入选择并校验桥接库的
C 运行库，文件路径使用 UTF-8。

`Connection.trace()` 将协议消息写入输出流。连接持有流，替换、`untrace()` 或连接关闭后
释放；跟踪期间流拒绝显式关闭。用 `setTraceFlags()` 控制时间戳和回归输出，附加新流时会
重置选项。跟踪可能记录 SQL 和数据值。`flush()` 和 `close()` 报告 stdio 写入或关闭错误，
`Connection.close()` 后可用输出流的 `status()` 检查写入状态。

`QueryResult.print()` 使用 `PrintOptions` 设置表头、对齐、旧表格样式、HTML、展开、分页、
字段分隔符、HTML 表格属性、标题和替换列名。`displayTuples()`、`printTuples()` 保留对应的
旧版参数。三个方法接收文本结果。原生函数将部分格式化失败写入标准错误，方法返回参数及
文件流状态。HTML 内容按 libpq 的规则输出。

## 密码管理与 TLS 私钥口令

`Connection.encryptPassword(password, user, algorithm)` 返回 libpq 生成的密码验证值。
`algorithm` 为 `null` 时使用服务器的 `password_encryption` 设置，查询该设置可能阻塞。
显式传入空字符串会由 libpq 拒绝。失败返回 `null`，连接保留原生诊断。
`encryptPasswordLegacy()` 提供无需连接的旧 MD5 接口。验证值应按凭据保管。

`Connection.changePassword(user, password)` 使用 libpq 引用角色名并替换密码。方法
返回拥有原生结果的 `QueryResult`，可查询 SQLSTATE。若 libpq 在执行命令前失败，
方法返回 `null`，可通过连接的 `errorMessage()` 读取诊断。

`Connection.defaultSslKeyPassword(buffer)` 在缓冲区的实际长度内调用 OpenSSL 默认钩子，
返回写入的字节数，结尾的 NUL 另占一个字节。为输出预先调用 `buffer.resize()`。
`Connection.withSslKeyPasswordHandler(handler, action)` 为操作期间的 TLS 握手安装托管钩子。
处理函数通过 `view.writePassword(bytes)` 写入不含 NUL 的口令，或使用 `view.useDefault()`，
并返回对应的字节数。异常、失败或返回长度不符时，桥接库以空字符串报告失败。
`SslKeyPasswordView` 仅在回调中有效。需要查看连接配置时，可显式调用
`sslKeyPasswordOptions(view)`，返回的配置快照可能包含凭据。同一连接在握手回调中
拒绝重入或显式关闭。

`sslKeyPasswordHook()` 和 `setSslKeyPasswordHook()` 读写 libpq 的进程级原生函数指针。
由调用方保证原生函数代码和数据的生命周期，并在没有其他线程并发加载 TLS 私钥时
安装或恢复钩子。托管作用域允许同一线程按嵌套顺序执行，退出时恢复上一钩子，
并为已进入的回调保留闭包。托管作用域内的直接设置会返回 `false`。

## OAuth 认证数据

`Connection.withAuthDataHandler(handler, action)` 在操作期间安装进程级 OAuth 认证钩子。
处理函数返回正值表示已处理，负值终止认证，`0` 交给之前的钩子。用
`view.useDefault()` 可直接交回 libpq 默认流程。钩子可以同线程嵌套，安装和恢复须在
没有其他线程并发进入 OAuth 认证回调时进行。`authDataHook()`、`setAuthDataHook()`
和 `defaultAuthDataHook()` 提供对应的原生操作，原生函数指针及其资源由调用方管理。

根据 `view.kind()` 区分设备授权提示和 Bearer 请求。提示提供访问 URI、用户码、
可空的完整 URI 和有效秒数。Bearer 请求提供发现文档地址和可空的 scope。
`authDataOptions(view)` 提供可选的连接配置快照，其中可能含凭据。
`OAuthDataView` 只在本次回调内有效。

即时获得的令牌可用 `view.setToken(bytes)` 提交，调用成功后向钩子返回正值。
需要异步获取时调用 `Connection.startOAuthFlow(view, poll, cleanup)`。
`poll` 回调可返回 `POLLING_READING` 或 `POLLING_WRITING`，同时用
`view.setPollSocket()` 指定待就绪的原生套接字。连接端仍用 `pollSocket()` 和
`connectPoll()` 驱动握手。得到令牌时提交字节并返回 `POLLING_OK`，失败则返回
`POLLING_FAILED`。关闭连接时会清理仍在等待的请求。异步闭包由请求独立持有，
可以在初始钩子作用域结束后继续轮询，清理回调在 libpq 不再需要请求时执行。

## 协作线程锁

`registerThreadLock(handler)` 安装进程级原生 `pgthreadlock_t` 并返回上一函数。
传入 `null` 会恢复 libpq 自带的互斥锁。调用方应在启动并发认证或首次加载可捕获该钩子
的模块前完成配置，并保证已交出的原生代码在使用期间存活。

`callThreadLock(handler, acquire)` 可供应用的 Kerberos 或 libcurl 初始化代码共用
同一个原生互斥锁。它原样传递 `c_int`，非零表示加锁，`0` 表示释放，
空函数指针返回 `0`，调用完成返回 `1`。在同一线程上成对调用，并让临界区覆盖需要
协作的外部代码。libpq 的同一连接仍由单一调用者驱动。

## 带容量的快速路径调用

`Connection.fastPathInteger(functionOid, arguments)` 返回查询结果、整数值和线上字节数。
`Connection.fastPathBytes(functionOid, arguments, output)` 返回查询结果和线上字节数，
并把成功的二进制结果写入调用方提供的 `Buffer`。用 `resize()` 指定缓冲区的有效容量。
成功时，长度 `-1` 表示 SQL NULL，长度 `0` 表示空字节串。应先检查
`QueryResult.status()`，失败时可查看结果诊断或连接诊断。

`FastPathArgument.signed16()`、`signed32()` 和 `binary()` 对应上游 2 字节整数、
4 字节整数和二进制参数三种表示。`binary(null)` 表示 SQL NULL，
空字节串则通过 `binary(b"")` 提供。

使用与目标平台匹配的 PostgreSQL 18.6 或 18.7 源码，在源码根目录应用
`patches/bounded-fast-path.patch` 后构建 libpq 和匹配的公开头。补丁通过新增的
`PQfnBounded` 复用原生快速路径，原有 `PQfn` 保持 C ABI 兼容。
若服务器返回的合法结果超过容量，libpq 报告失败并使连接失效，缓冲区保留原样。

## 构建与范例

`tools/stage_postgresql_extlib.py` 接收同一次构建的 libpq 动态库、开发头文件及许可文件。使用 `--dependency` 提供目标环境需要的额外动态库。生成后，将包根加入 `XLANG_PACKAGE_PATH`，并用 `XLANG_PG_CONNINFO` 提供测试数据库连接串。

```powershell
release/win_x64/xl.exe run lib/bindings/postgresql/examples/query.xl
```

Linux 使用 `release/linux_x64/xl`。在本地测试实例中运行，预期输出 `PostgreSQL query ok`。

`python tools/check_native_extlib.py postgresql --cli release/win_x64/xl.exe --package-root build/pg-packages` 验证语义检查、JIT 和带同批 libpq 的独立 AOT 程序。测试在当前连接中创建临时表，并覆盖参数转义、SQL NULL、事务失败和回滚、SQLSTATE、编码边界以及连接关闭后读取结果。

`examples/prepared_copy.xl` 演示二进制参数和 COPY。扩展执行测试还覆盖非阻塞
连接与重置、分行分块、流水线错误恢复、通知和两种取消模式。
`examples/large_object.xl` 演示事务中的大对象读写。配套测试使用稀疏大对象
验证超过 4 GiB 的偏移，并验证文件往返、连接选项和转义。
`examples/notices.xl` 演示服务端通知与结果事件。`test/observer_lifetime_native.c`
使用匹配的 libpq 头和库测试拒绝注册、并行登记不同原生过程，以及连接释放后通知钩子的存活期。
`examples/result_construction.xl` 演示离线构造结果。`test/result_construction_native.c`
验证描述符布局、长度边界和分配失败处理。
`examples/probe.xl` 演示服务探测与首字符测量。可在整包检查命令前加
`python lib/bindings/postgresql/test/ping_fixture.py`，以覆盖拒绝连接、无响应和
`LATIN1` 环境默认值。`test/encoding_bounds_native.c` 将短字节串放在内存页边界验证读取范围。
`examples/legacy_copy.xl` 演示旧版 COPY 写入。`test/legacy_native.c` 验证旧版接口的原生
缓冲区和长度边界。
`examples/output_trace.xl` 将协议跟踪和表格分别输出到标准错误与标准输出。
`test/stdio_native.c` 在匹配的 C 运行库中与直接调用 libpq 的输出比较，并检查只读流的失败。
`examples/credentials.xl` 演示生成 SCRAM 验证值。`test/credentials.xl` 用
`XLANG_PG_SCRAM_TEST_DATABASE` 指定同一测试实例内启用 SCRAM 的隔离数据库。
主连接需要创建、修改和删除测试角色的权限。测试会尝试用新旧密码分别登录，
并在结束时删除临时角色。用 `XLANG_PG_TLS_TEST_CONNINFO` 指定要求客户端证书的测试连接，
并用 `XLANG_PG_TLS_TEST_CERT` 和 `XLANG_PG_TLS_TEST_KEY` 指定证书和加密私钥。
测试私钥使用脚本内的固定测试口令。原生程序 `test/credentials_native.c` 与匹配的
libpq 和 `native/pg_credentials.c` 一起构建，验证函数指针往返、嵌套、回调所有权及输出边界。

`examples/oauth.xl` 使用 `XLANG_PG_OAUTH_CONNINFO` 和 `XLANG_PG_OAUTH_TOKEN`
中的连接配置和令牌。回归用例使用 `test/oauth_validator.c` 在 PostgreSQL 18 的
隔离实例中验证令牌。用对应版本的服务器开发头构建该共享模块，将其名字配置到
`oauth_validator_libraries`，为数据库和登录角色 `xlang_oauth_fixture` 增加
`hostssl` OAuth 规则，发行者设为 `https://xlang-fixture.invalid`，scope 设为
`xlang-fixture`。由测试服务进程读取 `XLANG_PG_OAUTH_FIXTURE_EXPECTED`，测试客户端
从本地环境取得相同的随机令牌，使用 `sslmode=verify-full` 和 `require_auth=oauth`。
`test/oauth_native.c` 与 `native/pg_oauth.c` 一起构建，验证设备提示、原生钩子、
跨作用域清理以及 Windows 和 Linux 的套接字 ABI。

`examples/thread_lock.xl` 展示如何取得 libpq 默认锁并配对调用。
`test/thread_lock_native.c` 与匹配的 libpq 和 `native/pg_binding.c` 一同构建，
验证原生指针往返、精确整数参数和多线程互斥。若配置只接受 GSSAPI 的隔离连接，
可用 `XLANG_PG_GSS_TEST_CONNINFO` 指定连接参数，并用 `XLANG_PG_GSS_TEST_MODE`
声明预期登录结果 `success` 或 `failure`，验证握手路径对回调的配对调用。

`examples/fast_path.xl` 用 `regprocedure` 查询函数 OID 并执行整数快速路径。
`test/fast_path.xl` 覆盖二进制、空值、SQL 错误和容量不足。`test/fast_path_native.c`
与同批 libpq 和 `native/pg_binding.c` 一同构建，比较原生整数结果并验证容量边界。
