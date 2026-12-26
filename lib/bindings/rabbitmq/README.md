# RabbitMQ 客户端

使用 [rabbitmq-c](https://github.com/alanxz/rabbitmq-c) 的 AMQP 0-9-1 客户端。TCP 连接建立后打开默认频道 1，也可在该连接上追加频道。独占队列随连接关闭清理。二进制消息保留内嵌 NUL 和空载荷。

`get(queue)` 在队列无消息时返回 `null`，有消息时返回 `Delivery`。`ack(delivery.tag)` 在该连接的频道确认消息。取回的消息内容具有独立所有权。一次 `publish()` 完成意味着客户端已提交发送，broker publisher confirm 属于独立能力。

## 上游接口与替代行为

使用仓库的 `tools/check_rabbitmq_api.py` 对照锁定的 rabbitmq-c 0.18.1 头文件和候选包。2.17.0 起，报告中的 `bindingRoutes` 为每个公开函数列出一个 xlang 入口和一个相关用例。直接导入的函数中也包括自动管理的资源操作，例如 `TableReader` 在读取下一张表时回收分配池。表中记录的是源码关联，运行结果需另查测试报告。

| 上游函数 | 用法和差异 |
| --- | --- |
| `amqp_error_string` | `errorString(code, true)` 按旧接口处理正数状态码，返回 xlang 管理的字符串。 |
| `amqp_set_sockfd` | `ProtocolConnection.fromTcp(fd, takeOwnership=true)` 成功后接管句柄。分配失败时保留调用方所有权并报告错误。默认复制句柄。 |
| `amqp_ssl_socket_set_key_buffer` | 在 `TlsOptions` 中指定 `certificateFile` 和 `keyPem`。适配层使用 OpenSSL 读取显式长度的 PEM，支持口令并核对证书和密钥。接受的密钥类型可能多于原接口。 |
| `amqp_ssl_socket_set_verify` | `TlsOptions.setVerify` 同时设置证书链和主机名校验。建立连接前仍可分别调整，默认两项都开启。 |

## 终止原因与队列健康检查

使用 `xl run examples/queue_health.xl` 检查队列。指定 `XLANG_RABBIT_HEALTH_QUEUE` 时，仅在独立频道上被动声明目标队列，不改变它的配置。未设置时会创建、检查并删除一个服务端命名的临时队列，分别演示存在和缺失。只有 404 会转为“队列不存在”，权限拒绝和连接错误继续抛出。服务地址和测试环境见下方范例说明。

服务端关闭频道或连接时，先捕获 `RuntimeError`，在主动 `close()` 前读取 `Channel.terminalFailure()`。此方法仅检查已处理的错误，不从套接字读取数据。没有记录时返回 `null`。返回的 `Failure` 是独立副本，可在连接销毁后继续读取。

- `AMQP_RESPONSE_SERVER_EXCEPTION` 保留 `closeMethod`、`replyCode` 和完整的 `replyText` 字节。用 `failedMethod` 与 `AMQP_QUEUE_DECLARE_METHOD` 等方法号比较。服务端未指出相关方法时其值为 0。
- `AMQP_RESPONSE_LIBRARY_EXCEPTION` 保留 `libraryError`，可传入 `errorString(int(code))`。旧式正数状态码用 `errorString(code, true)`。不接受超出有符号 32 位范围的参数及不能安全取反的最小负数。
- 独立频道自己的关闭原因优先于稍后的连接错误。连接错误可在其余频道查询。主动关闭后该句柄不可再查询。构造失败、参数校验、应用主动关闭和手动处理的协议帧没有此快照。

新增 SDK 同名枚举和协议常量。版本可用 `versionCode(0, 18, 1, 1)` 合成，四个分量均为 0 至 255。启用 TLS 时会在编译适配层时核对 186 个 SDK 数值，未启用时跳过 5 个 TLS 枚举。

## 从已有 TCP 套接字开始握手

[连接交接范例](examples/check_broker.xl) 使用回环地址的临时 RabbitMQ 服务。
设置 `XLANG_RABBIT_PORT` 后运行。应用先建立 TCP 连接，交给协议读取器发送 AMQP 头，
在 5 秒内接收频道 0 的 `connection.start`，最后分别关闭读取器和原始句柄。

`ProtocolConnection.fromTcp(descriptor)` 接受已连通、尚未读写协议数据的 TCP 套接字。
描述符须在 0 到 2147483647 之间。Windows 使用原生 SOCKET 值。不要传入 TLS、
已登录的连接或还在读写的流。默认复制描述符，两个句柄共享字节流和非阻塞状态，
不应分别发起握手。调用方仍负责关闭原句柄，关闭时不要对共享连接执行 shutdown。

若拥有一个独立的原生句柄，可用 `fromTcp(descriptor, takeOwnership=true)` 直接移交。
只有创建成功后才转移所有权，此后由连接在关闭或握手失败时释放。创建失败时仍由调用方负责。
不要直接移交 `socketDescriptor()` 返回的借用句柄。绑定会在移交前分配连接与 TCP 包装对象，
以替代上游分配失败时会终止进程的 `amqp_set_sockfd`。

## 分步登录、频道流控和批量字段表

[临时收件箱](examples/protocol_inbox.xl)在本机测试代理上先建立 TCP 连接，再登录并请求独占队列。
`ProtocolConnection(host, port, timeoutMs=5000)` 只打开 TCP，随后在以下两种方式中选一种。

- `login(user, password, vhost="/", handshakeTimeoutMs=5000, rpcTimeoutMs=5000, channelMax=0, frameMax=131072, heartbeat=0)` 使用 SDK 默认属性完成登录并打开频道 1。
  这个重载使用普通 TCP 和 PLAIN。需要加密传输或自定义属性时，使用原来的带 `ConnectionOptions` 的构造函数，配置 `TlsOptions`。
- `sendProtocolHeader()` 仅发送 AMQP 协议头，之后可用 `readFrame()` 接收 `connection.start`。后续握手和打开频道由调用者按协议完成。
  此时不能再调用自动登录。登录和发送协议头前会拒绝其他协议读写，参数校验失败可更正后再试，握手失败会关闭连接。
  `socketDescriptor()` 只供观察，连接对象始终拥有套接字。超时设为 -1 时允许无限等待。

`Channel.requestFlow(active)` 返回代理在 `channel.flow-ok` 中确认的状态。测试代理 RabbitMQ 3.10.8 接受 `true`，
请求 `false` 时返回 540 NOT_IMPLEMENTED 并关闭整条连接。需要暂时停止消费时可主动取消订阅。不要在生产连接上试探支持情况。

[批量字段表示例](examples/header_batch.xl)从本地连续编码的 AMQP 表读取重试记录。
`TableReader(bytes, offset=0)` 持有输入副本，`nextTable()` 在末尾返回 `null`，读取失败保持 `offset()` 不变。
已知记录边界时可用 `seek(offset)` 回读。解析用的内存池每次回收，已返回的嵌套字段可在下一次读取及 `close()` 后继续使用。

## 在现有连接上更新凭据

`Connection.updateSecret(bytes newSecret, string reason = "")` 在 0 号频道等待服务端确认。
适用于支持 `connection.update-secret` 的认证后端。应用负责取得续期所需的数据，生产连接请使用已验证对端的 TLS。
新值按二进制发送，允许空值和内含零字节。原因是最多 255 字节的文本，不允许内嵌零字节。两项长度再加 17 字节必须能放入协商的单个方法帧。
越界抛出 `ValueError`，不会发送请求。服务端拒绝、连接中断或 RPC 超时会抛出 `RuntimeError`。未收到确认时请停止领取任务，重新建立连接并检查任务状态。

`connectionFailure()` 在显式关闭前只复制整条连接的错误，没有错误时返回 `null`。即使默认频道之前已关闭，也可以执行上述操作。
`terminalFailure()` 仍优先返回当前频道自己的错误。保留的快照在连接销毁后仍可读取。
更新操作不会主动打印新值，记录日志时也应避免输出新值和未经检查的服务端回复。

在包目录下运行以下命令，Python 会为每次运行在本机随机端口启动临时协议端。只使用固定的演示数据，不读取真实服务的连接参数。

```sh
python test/update_peer.py worker xl run examples/renew_worker.xl
python test/update_peer.py test xl run test/update_secret.xl
```

[续期范例](examples/renew_worker.xl) 获得确认后被动查询任务队列，打印剩余任务数。
[协议测试](test/update_secret.xl) 逐字节核对请求字段，覆盖长度边界、跨频道分派、拒绝、断线和超时。这些测试没有验证实际 OAuth 服务的续期策略。

## 连接选项与 TLS

`connectWithOptions(host, port, user, password, options, vhost)` 接收 `ConnectionOptions`。
它可分别设置建连、AMQP 握手和 RPC 超时，以及协商用的频道上限、帧上限和心跳。
超时单位为毫秒，`-1` 等待到操作结束或底层连接报错。心跳单位为秒。
`Connection.info()` 返回协商值和拥有独立寿命的客户端及服务端属性表。
`clientProperties` 可增加或覆盖客户端属性。客户端默认声明 `consumer_cancel_notify`
和 `connection.blocked`。传入的 `capabilities` 表可单独将其中任意一项设为布尔值
`false`。合并不会改动原表，非布尔选项会使连接失败。

给 `options.tls` 赋值后启用 TLS。默认检查 CA 链及主机名，允许 TLS 1.2 至 1.3，
使用 OpenSSL 的默认信任路径，也可用 `caFile` 指定 CA 证书。
双向 TLS 使用 `certificateFile`，并在 `keyFile`、非空 `keyPem` 和 `engineKeyId` 中选择一个私钥来源。
加密私钥使用 `keyPassword`。文件和内存私钥均由 OpenSSL 在建连时加载。
通过 `SASL_EXTERNAL` 使用证书认证时，broker 需要配置 EXTERNAL 认证机制。
`tlsSupported()` 返回当前包是否编入 TLS 支持。

[部署前检查](examples/tls_preflight.xl)离线解析两个服务的 AMQPS 配置，检查业务虚拟主机和证书验证策略。
该范例不会连接服务器，也不会把连接地址写入日志。验证服务器身份时应保留对端和主机名检查。
`TlsOptions.setVerify(true)` 同时开启这两项检查，与旧版 `amqp_ssl_socket_set_verify` 的组合行为一致。

### 使用已有的 OpenSSL ENGINE 配置

仅在应用明确依赖传统 ENGINE 时使用以下接口。进程启动时先调用 `initializeTls()`，
再调用 `selectTlsEngine(name)`。只有返回 `AMQP_STATUS_OK` 后才能给连接设置
`certificateFile` 和 `engineKeyId`。标识交给已选引擎解析，不可同时设置 `keyPassword`、
`keyFile` 或 `keyPem`。引擎选择影响整个进程，必须使用可信配置。先完成选择再启动工作线程，
在所有连接关闭后再清空选择。避免其他原生代码同时修改同一个 SDK 的引擎设置。

SDK 未启用 ENGINE 时返回 `AMQP_STATUS_SSL_UNIMPLEMENTED`，找不到引擎时可返回
`AMQP_STATUS_SSL_SET_ENGINE_FAILED`。切换失败会清除本适配层的可用标记。
`selectTlsEngine(null)` 清空 SDK 的当前选择，不能保证撤销 OpenSSL 的全局默认设置。
`setTlsAutoInit`、`initializeTls`、`uninitializeTls` 调用 0.18.1 保留的兼容入口，
在这个版本中不会实际切换 OpenSSL 生命周期。无 TLS 的构建返回 `AMQP_STATUS_SSL_UNIMPLEMENTED`。

`test/tls_controls.xl` 检查无效选择、来源冲突和清空。`test/tls_engine_native.c` 只模拟引擎选择和
取钥返回值，使用真实 TLS 上下文验证缺失密钥时的失败路径。部署方仍需在目标设备上验证
实际引擎、证书与客户端握手。

构建 TLS 包时，给 `tools/stage_service_extlib.py rabbitmq` 传入 `--rabbitmq-tls` 和匹配的
rabbitmq-c、OpenSSL 头文件与库。Windows 包携带匹配的 OpenSSL DLL，Linux 使用系统的 OpenSSL 3 ABI。
[RabbitMQ TLS](https://www.rabbitmq.com/docs/ssl) ·
[RabbitMQ 认证机制](https://www.rabbitmq.com/docs/access-control#mechanisms)

## URI、运行期超时与关闭

`parseUri()` 返回主机、端口、用户名、虚拟主机和 TLS 标志，口令通过 `password()` 读取。
`ConnectionUri.defaults()` 读取 rabbitmq-c 的连接默认值。解析支持带方括号的 IPv6、转义分隔符以及
UTF-8 百分号转义。保留原生默认值和显式空用户名、空密码或空虚拟主机的区别。
连接参数通过 `ConnectionOptions` 传入，带查询项或片段的 URI 会返回解析错误。
无效 URI 的错误消息不包含原始 URI。

`connectUri(uri, options)` 根据 `amqp` 或 `amqps` 选择传输。省略配置的 `amqps` 使用默认的
证书验证设置，已有的 `ConnectionOptions` 在建连时保留原值。
`timeouts()` 按握手、RPC 的顺序返回当前超时，`setRpcTimeout(milliseconds)` 修改后续同步 RPC 的等待，
`-1` 表示无限等待。`socketDescriptor()` 返回当前连接借用的原生描述符，其有效期随连接结束。
`shutdown()` 发送 AMQP Connection.Close、等待 broker 响应并释放本地资源，频道和消费者随之失效。
`close()` 继续支持直接释放。
[RabbitMQ URI 规范](https://www.rabbitmq.com/docs/uri-spec) ·
[rabbitmq-c 0.18.1 URI 解析器](https://github.com/alanxz/rabbitmq-c/blob/v0.18.1/librabbitmq/amqp_url.c)

## 消息属性与投递信息

`publishWithProperties(exchange, routingKey, payload, properties)` 接收 `MessageProperties`。
`publishTrackedWithProperties()` 同时返回用于发布者确认的序号。
消息属性包含内容类型、内容编码、头表、投递模式、优先级、关联 ID、回复地址、过期时间、
消息 ID、时间戳、消息类型、用户 ID、应用 ID 和集群 ID。
属性可空，空字符串、空头表和数值零保留为显式设置。文本属性按字节计数，上限为 255 字节。

`get()` 与 `getAutoAck()` 返回的 `Delivery` 都包含交换机、路由键、队列剩余消息数、
重新投递标志和属性。自动确认结果的 `autoAcknowledged` 为真。
消息体、投递信息和头表均由 xlang 独立持有，可在连接关闭后使用。
[RabbitMQ 消息属性与投递信息](https://www.rabbitmq.com/docs/consumers#message-properties)

## 持续消费

`channel.consume(queue, tag, noAck, exclusive, noLocal, arguments)` 注册一个 AMQP 消费者。
空标签由 broker 分配，`Consumer.tag()` 返回实际值。参数表使用 `Field.table()`。
`channel.qos(prefetchCount, prefetchSize, globalLimit)` 设置预取，其中两个整数为协议的 16 位和
32 位无符号值。RabbitMQ 通常按消费者应用计数，支持范围和全频道设置由 broker 决定。
RabbitMQ 4.0.5 在经典队列上支持全频道预取，忽略 `noLocal`，并拒绝非零字节数预取。

`Consumer.poll(timeoutMs)` 等待下一条投递，超时返回 `null`。默认 0 毫秒只推进当前可读的输入，
分帧消息可以在下一次调用继续接收。同一连接上，消费者、发布确认和同步 RPC 共用输入。
收到其他订阅的投递时，绑定按频道和标签存入各消费者自己的队列。
`Delivery.consumerTag` 给出订阅标签，`hasRemainingMessages` 为假。使用该消费者所属频道
确认手动确认的投递。启用 `noAck` 时，broker 发送后即视为已确认，应用需及时处理本地投递队列。

`cancel()` 注销订阅，仍可读取已接收的投递。broker 删除队列等操作触发的取消也保留这些投递。
读完后，`poll()` 返回 `null`，`state()` 可区分 `CONSUMER_CANCELLED` 和
`CONSUMER_BROKER_CANCELLED`。连接或频道关闭时丢弃未收齐的消息并进入
`CONSUMER_CHANNEL_CLOSED`，读取完已接收的投递后再调用 `poll()` 会报告关闭错误。
`close()` 取消订阅并释放尚未取出的本地快照，随后状态为 `CONSUMER_CLOSED`。
取消订阅后，broker 上待确认的投递仍归原频道。关闭该频道会让 broker 重新入队。
[RabbitMQ 消费者](https://www.rabbitmq.com/docs/consumers) ·
[RabbitMQ 预取](https://www.rabbitmq.com/docs/consumer-prefetch) ·
[RabbitMQ 取消通知](https://www.rabbitmq.com/docs/consumer-cancel)

## 交换机与队列

- `declareQueue(name, passive, durable, exclusive, autoDelete)` 返回 `QueueInfo`，包含 broker 返回的实际队列名、就绪消息数和消费者数。用空名字请求 broker 分配。队列名由 xlang 持有，后续 RPC 或连接关闭后仍可访问。
- `purgeQueue(queue)` 和 `deleteQueue(queue, ifUnused, ifEmpty)` 返回 broker 确认清除的消息数。
- `declareExchange(exchange, kind, passive, durable, autoDelete, internal)` 支持 broker 提供的交换机类型。`deleteExchange(exchange, ifUnused)` 可要求交换机处于未使用状态。
- `bindQueue()` 和 `unbindQueue()` 的参数依次为队列、来源交换机和路由键。`bindExchange()` 和 `unbindExchange()` 的前两项依次为目的和来源交换机。
- `publishTo(exchange, routingKey, payload)` 发送二进制载荷。空交换机名表示默认交换机。消息按 broker 的路由规则异步进入队列。

以上方法使用调用者的频道。被动声明失败等 broker 频道错误会抛出带回复码的
`RuntimeError`，同一连接的其他频道仍可使用。`WithArguments` 版本允许传入 AMQP 字段表。
[RabbitMQ 交换机](https://www.rabbitmq.com/docs/exchanges) ·
[RabbitMQ 队列](https://www.rabbitmq.com/docs/queues)

## AMQP 字段表

`Field.table(keys, values)` 创建有序字段表，`Field.ofArray(values)` 创建字段数组。
字段保留 rabbitmq-c 的 18 种类型，包括不同宽度的有符号和无符号整数、浮点、十进制定点数、
时间戳、UTF-8、二进制、嵌套表、数组和空值。通过 `kind()` 读取类型，
用 `key()`、`element()` 和相应的 `as…()` 方法读取值。
表构造完成后不可变，子字段可独立持有。字段键按字节计数，上限为 255 字节。

[批量包裹标签](examples/parcel_headers.xl)先用 `encodedTableSize()` 汇总所需字节数，再在同一块 `Buffer` 中连续写入多张表。
每张表的长度包含四字节长度前缀，空表占四字节。先用 `resize()` 设置可写长度，再调用
`encodeTableInto(buffer, offset=0)`，返回下一张表的起始偏移。非表字段、偏移越界或空间不足会抛出
`ValueError`，已写的记录和目标缓冲区的其他字节都保持不变。此范例在本地运行，不连接消息服务。

`encodeTable()` 和 `Field.decodeTable(encoded, offset)` 使用 rabbitmq-c 编解码。
解码返回表和后续字节偏移，解码表独立持有键和值。字符串与二进制载荷保持显式长度。
`declareQueueWithArguments()`、`declareExchangeWithArguments()` 以及队列和交换机的
`bind…WithArguments()`、`unbind…WithArguments()` 在原有选项之外接收一个字段表。
[rabbitmq-c 字段类型](https://raw.githubusercontent.com/alanxz/rabbitmq-c/v0.18.1/include/rabbitmq-c/amqp.h)

## 多频道与确认

`connection.openChannel()` 返回自动编号的频道，也可以传入具体编号。
`channelMax()` 返回已协商的频道编号上限，`number()` 返回频道自己的编号。
`Channel` 提供相同的拓扑、发布、取消息和确认方法。`Connection` 上直接调用这些方法时使用默认频道。
频道关闭后可重用编号。原先的频道对象仍处于关闭状态，其 C 资源在释放对象时结算。
频道对象持有连接。显式调用 `connection.close()` 会使其所有频道失效。

`ackMultiple(tag)` 和 `nack(tag, true, requeue)` 按频道确认或拒绝截至该标签的消息，
标签为零时匹配该频道所有待确认消息。`reject(tag, requeue)` 拒绝一条消息。
这些调用提交 AMQP 帧，broker 稍后报告的频道错误会在后续同步操作处理。
一个连接内的频道共享 rabbitmq-c 的同步状态，同一时刻由一个线程操作。
[RabbitMQ 频道](https://www.rabbitmq.com/docs/channels) ·
[RabbitMQ 消息确认](https://www.rabbitmq.com/docs/confirms)

## 发布退回

`publishWithOptions(exchange, routingKey, payload, mandatory, immediate, properties)` 支持两个 AMQP
发布标志与可选属性。`publishTrackedWithOptions()` 还返回发布序号。
设置 `mandatory` 后，broker 可用 `Basic.Return` 退回无法路由的消息。
`pollReturn(timeoutMs)` 按频道读取 `ReturnedMessage`，超时返回 `null`。
退回记录包括回复码、回复文本、交换机、路由键、二进制消息体和原有属性，均可在频道释放后使用。

退回帧没有发布序号。需要关联业务消息时，可设置 `MessageProperties.messageId` 或
`correlationId`。RabbitMQ 先发送退回，再发送该次发布的确认。轮询任一结果时，绑定会保留另一种结果。
broker 关闭频道前已收到的完整退回仍可读取。RabbitMQ 4.0.5 对 `immediate=true` 返回协议错误。
[RabbitMQ 发布者](https://www.rabbitmq.com/docs/publishers) ·
[RabbitMQ 发布者确认](https://www.rabbitmq.com/docs/confirms)

## 连接阻塞与恢复

broker 可能在内存或磁盘不足时暂停读取发布连接。在收到阻塞通知后保留待发订单，
等恢复通知到达再继续。用以下命令在候选包目录中运行[订单暂停范例](examples/pause_orders.xl)。

```sh
python test/update_peer.py pressure xl run examples/pause_orders.xl
```

范例使用本机回环协议夹具。它在开启发布确认时报告磁盘告警，在确认订单前再发送
一对阻塞和恢复通知。预期输出为 `Orders paused` 和 `Order 42 confirmed after recovery`。
无需让真实服务器耗尽资源。

- `Connection.pollBlockNotice(timeoutMs=0)` 按接收顺序取一条通知。超时返回
  `null`。每条 `BlockNotice` 的 `blocked` 为真时表示阻塞，`reason` 保存原始字节，
  可以为空或包含零字节。恢复通知的 `blocked` 为假，原因长度为零。取出的对象在连接
  关闭后仍然有效。显式关闭会释放未读通知。
- `Connection.isBlocked()` 返回最近已分发的状态，初始为假。它不读套接字。
  等待消费消息、退回或发布确认也会分发通知。连着收到阻塞与恢复后，当前状态可能
  已经恢复，而通知队列中仍然有较早的阻塞记录。同步 RPC 暂存的帧在后续轮询时处理。
- 客户端没有后台读取线程。订阅通知时需定期轮询，避免未取出的记录累积。
  状态只能辅助安排发布，无法保证下一次写入一定成功。发布确认超时也无法判定
  是否需要重发。低层 `ProtocolConnection` 继续把这些方法作为普通协议帧交给调用方。
  回环测试覆盖帧交错，独立 broker 用于正常流量，未触发真实磁盘或内存告警。

## 一批消息的发布结果

[配送批次](examples/dispatch_batch.xl) 创建独占临时队列，发送三单。第三单的路由键没有
匹配的队列，设置 `mandatory=true` 后可从 `pollReturn` 取回正文。
预计输出 `3 accepted, 1 returned`。发布确认和路由结果要分别检查。

- `PublisherBatch(connection)` 打开专用频道并启用发布确认，调用方保留连接。
  `publish(exchange, routingKey, payload, mandatory=false, properties=null)` 返回本频道的序号。
  请为不同批次创建各自的对象，使用结束调用 `close()` 关闭频道。不要并发读写同一连接。
- `wait(timeoutMs)` 共用一次等待预算，范围为 0 至 2147483647 毫秒。0 只轮询可用回复。
  返回 `true` 说明所有序号都有回复，可能包含拒绝。超时后可查看 `pending()` 并继续等。
  没有确认的消息结果未知，断线或超时后直接重发可能重复投递。
- `rejected()` 统计被拒绝的消息数。`confirmation(sequence)` 返回第一条覆盖该序号的
  回复副本，尚未确认时返回 `null`。批量确认的 `sequence` 仍是原始上界。
  关闭后保留已记录的回复，未读退回消息应在关闭前取走。长时间运行时按批关闭并释放对象。
- 已自行管理频道的程序可以用 `ConfirmationTracker`，先以 `track` 登记连续正序号，
  再用 `apply` 处理同一频道的 `PublishConfirmation`。单条回复只结算对应序号，
  `multiple` 结算上界内尚未处理的序号，零上界代表当前所有未决序号。
  重复回复不会覆盖已有结论。越界或跳号会抛出 `ValueError`。

## 发布者确认与事务

在频道上调用 `enablePublisherConfirms()` 后，`publishTracked(exchange, routingKey, body)`
返回该次发送的序号。普通 `publish()` 和 `publishTo()` 同样消耗序号。
`pollConfirmation(timeoutMs)` 返回 broker 的序号、接受或拒绝状态及批量标志。默认超时为 0 毫秒，
超时返回 `null`。接收其他频道的确认时，绑定将其交给对应频道。broker 关闭频道前已收到的确认
仍可从该对象取出，显式关闭对象时释放剩余确认。
一次确认说明 broker 处理了发布。对于无匹配队列的消息，broker 也可能发送确认。
[RabbitMQ 发布者确认](https://www.rabbitmq.com/docs/confirms)

`beginTransaction()`、`commitTransaction()`、`rollbackTransaction()` 映射 AMQP 的
事务指令。事务模式持续到频道关闭，提交或回滚后可开始同一频道上的下一批操作。
发布和确认按 broker 的事务语义处理。每个频道在事务与发布者确认之间选择一种模式。
[RabbitMQ 事务语义](https://www.rabbitmq.com/docs/semantics)

## 恢复未确认投递

`recover(requeue)` 等待 `Basic.RecoverOk`，`recoverAsync(requeue)` 提交旧版异步恢复方法。
两者作用于当前频道全部未确认消息，默认要求重新入队。重新投递使用 broker 发来的新标签。
应用应使用重新投递的标签确认消息，已取到或已在本地排队的旧投递记录仍保留其原标签。
RabbitMQ 4.0.5 接受 `requeue=true`，并对 `requeue=false` 报告协议不支持。
[RabbitMQ 4.0.5 频道实现](https://github.com/rabbitmq/rabbitmq-server/blob/v4.0.5/deps/rabbit/src/rabbit_channel.erl)

## 离线方法和属性编解码

`examples/decode_publish.xl` 可以直接运行，无需连接 broker。它解析一段
`basic.publish` 的交换机、路由键和强制投递标记，随后编码并读取内容类型和投递模式。

`encodeMethod(methodId, fields)` 和 `decodeMethod(methodId, data, exact=true)`
读写方法的参数区，不包含类别号、方法号或帧头尾。`encodeProperties(classId, fields)`
和 `decodeProperties(classId, data, exact=true)` 读写含标志字的属性区。
方法和属性使用 `Field.table` 表示，键名对应锁定版 `framing.h` 的 C 成员名。
方法要求每个字段恰好出现一次，输入顺序不限。属性只传实际出现的字段，零值和空字符串
也会设置相应的标志。无参数方法传 `Field.table([], [])`。

| C 字段 | Field 构造函数 |
| --- | --- |
| `amqp_boolean_t` | `boolean` |
| `uint8_t`、`uint16_t`、`uint32_t`、`uint64_t` | 同宽 `u8`、`u16`、`u32`、`u64` |
| 方法的 `amqp_bytes_t` | `binary`，保留原始字节 |
| 属性的 `amqp_bytes_t` | `utf8`，保留计数长度 |
| Basic 的 `timestamp` | `timestamp` |
| `amqp_table_t` | `table` |

解码按 SDK 字段顺序返回独立快照。默认重新编码逐字节核对，拒绝多余字节和
非规范编码。`exact=false` 允许原生解码器接受的尾随字节，未知属性标志仍会报错。
字段种类不匹配、未知方法和无效数据会抛出异常。单次记录受原生有符号长度限制，
深层嵌套还受 `Field` 的深度限制。

用 `version()` 和 `versionNumber()` 查看运行时版本。`constantName`、
`isHardError`、`methodName` 和 `methodHasContent` 直接查询上游协议表。
打包工具从 rabbitmq-c 0.18.1 的 `framing.h` 生成 66 种方法、8 个类别的常量、
字段布局和 `test/method_catalog.xl`。其中 148 个方法字段和 14 个属性字段
全部参与往返。`test/wire_native.c` 另用原生结构对照，并注入内存分配失败。
以上为 AMQP 协议数据的离线操作，不包含网络帧调度和连接状态切换。

## 分块读写 AMQP 帧

[消息组装范例](examples/read_frames.xl) 离线解析单频道发布，读取路由键和消息长度，跳过心跳，
合并两个正文片段。用 `methodFrame`、`headerFrame`、`bodyFrame`、`heartbeatFrame` 生成含帧头尾的字节。
这些函数不写入套接字。正文需要调用方按协商的最大帧长自行分片。

`FrameDecoder.feed(block, offset=0)` 返回本次消耗的字节数和可空的 `Frame`。
每次至多读取一帧。累加消耗量后继续读同一块，块用尽后换下一块并将偏移清零。
帧不完整时保留解码状态。对空输入返回 0 和 null。调用 `finish()` 检查是否停在帧边界，
截断后仍可补入后续数据。协议错误后用 `reset()` 丢弃错误和缓存，重新开始一条流。

| 帧种类 | 快照字段 |
| --- | --- |
| `AMQP_PSEUDOFRAME_PROTOCOL_HEADER` | `data` 为开头的 8 字节协议头 |
| `AMQP_FRAME_METHOD` | `methodId` 和 `fields` 参数表 |
| `AMQP_FRAME_HEADER` | `classId`、64 位 `bodySize`、`fields` 属性表和 `data` 原始属性区 |
| `AMQP_FRAME_BODY` | `data` 正文片段，保留内嵌零和空片段 |
| `AMQP_FRAME_HEARTBEAT` | 频道号为 0 |

首帧解码完成后，可在帧边界调用 `tune(channelMax, frameMax)`。频道上限 0 表示 65535，
帧长下限为 4096，含 8 字节头尾。无需协议头也可从普通帧开始读取。
锁定的 rabbitmq-c 0.18.1 初始会先读取 8 字节，遇到普通帧却只复制 7 字节帧头。
适配层在这种情况下先向独立解析器输入本地协议头，使其按普通帧的正确边界读取。
返回的字段和字节均可跨帧及重置保留。调用方按频道管理消息顺序和累计正文长度。

## 直接访问协议帧和 RPC

[临时收件箱范例](examples/protocol_inbox.xl)先请求服务端命名的独占队列，再区分
`basic.get-ok` 和 `basic.get-empty` 两种正常响应。使用 `ProtocolConnection(host, port,
user, password, vhost, options)` 建立独立连接。登录后频道 1 已打开。可用相同的
`ConnectionOptions` 设置 TLS、握手和 RPC 超时。同一连接请在同一线程上依次操作。

- `rpc(channel, method, fields, replies)` 发送请求，等待指定的一个或多个方法。
  `replies` 不能空，字段表按锁定的 framing.h 成员名称和类型填写。
  服务端关闭频道或连接时会返回相应的关闭方法帧。读取字段并发送 close-ok 后，
  已关闭的频道需要重新打开。库调用失败会抛出异常。
- `sendMethod`、`sendHeader`、`sendBody` 和 `heartbeat` 分别发送方法、内容头、
  正文片段和心跳。调用方负责帧顺序、总长度和分片。带内容的 RPC 返回后继续读内容帧。
  见[发布确认和消息读取](test/protocol_delivery.xl)。
- `readFrame(timeoutMs)` 和 `waitConfirm(timeoutMs)` 默认等待 5000 毫秒，超时返回 null。
  0 立即轮询，-1 一直等待。`waitConfirm` 收到其他帧时报告异常，原帧仍可通过
  `readFrame` 获取。`waitMethod(channel, method)` 严格等待下一方法，SDK 不提供时限。
- 直接发起 `basic.consume` 后可以使用[整条消息读取](test/protocol_envelope.xl)。
  `readEnvelope(timeoutMs)` 返回投递和错误帧两个可空值。等待投递起始帧超时，两项均为空。
  收到其他类型帧时 SDK 放回原帧并报告异常。收到投递后 SDK 会继续读取整条正文，
  这一步不受首次等待的时限约束。手动确认和取消订阅由调用方负责。
- `socketDescriptor()` 仅供观察，不要关闭或自行读写它。关闭连接后已复制的帧、
  投递及属性仍可读取。连接没有高层自动分发，应用自行负责心跳及频道状态。
  需要自动分发的应用可直接使用 Connection 和 Consumer。

## 本地范例

用 `tools/stage_service_extlib.py rabbitmq` 构建候选并设置 `XLANG_PACKAGE_PATH`。启动一台仅供测试的本地 RabbitMQ，通过 `XLANG_RABBIT_PORT`、`XLANG_RABBIT_USER` 和 `XLANG_RABBIT_PASSWORD` 提供端口和测试凭据。`XLANG_RABBIT_QUEUE` 可为每次运行指定独占队列名。

运行 `xl run examples/message.xl`，预期输出 `RabbitMQ message ok`。`test/integration.xl` 另外检查空队列、空消息、UTF-8 字节及确认与关闭路径。

运行 `xl run examples/routing.xl` 使用 topic 交换机和 broker 分配的队列。
`test/topology.xl` 验证绑定、通配符路由、空和二进制消息、队列计数、清除和条件删除。

运行 `xl run examples/channels.xl` 在同一连接上使用两个频道发送与接收。
`test/channels.xl` 检查频道上限、编号复用、作用域、重新入队和 broker 错误隔离。
将测试 broker 的 `channel_max` 设为 4，并给测试进程传入 `XLANG_RABBIT_CHANNEL_MAX=4`，
可以验证协商上限和分配耗尽后的行为。

运行 `xl run examples/publisher.xl` 观察发送序号和确认。另有 `test/publisher.xl`
覆盖频道隔离、超时和错误关闭，`test/transactions.xl` 覆盖提交、回滚及重新入队。
发布者拒绝用例使用名为 `xlang-confirm-denied-` 开头的测试队列。
在测试 broker 上给这些队列设置消息上限 1 和 `reject-publish` 策略，
并设置 `XLANG_RABBIT_CONFIRM_OVERFLOW=1` 来启用该用例。
[RabbitMQ 队列溢出策略](https://www.rabbitmq.com/docs/maxlength)

运行 `xl run examples/arguments.xl` 声明带长度上限的队列。
`test/fields.xl` 检查各字段类型及嵌套结构的编解码，`test/arguments.xl` 验证
队列溢出、备用交换机和带参数的绑定。

运行 `xl run examples/properties.xl` 发布带内容类型与头表的消息，再以自动确认读取。
`test/properties.xl` 验证属性和路由信息往返、自动确认、重新投递以及关闭连接后的数据寿命。

运行 `xl run examples/consume.xl` 订阅队列、设置预取并手动确认消息。
`test/consumers.xl` 混合使用多个消费者、单条获取及发布确认，覆盖分帧投递、预取、
客户端和 broker 取消。原生 `test/consumer_frames_native.c` 检查帧间超时、快照寿命及分配失败。

运行 `xl run examples/returns.xl` 发布无法路由的消息，再分别读取发布确认和退回。
`test/returns.xl` 覆盖事务提交与回滚、跨频道分流及属性往返。
`test/recover.xl` 验证当前频道的同步与异步恢复、重新投递标签和 broker 的错误回复。

`test/connect_options.xl` 验证协商值、属性快照、取消能力及握手超时。
运行 `xl run examples/tls.xl` 使用 TLS 和证书认证收发消息。测试环境通过
`XLANG_RABBIT_TLS_PORT`、`XLANG_RABBIT_TLS_FIXTURE` 和 `XLANG_RABBIT_TLS_KEY_PASSWORD`
提供双向 TLS 端口、测试证书目录和测试私钥口令。`test/tls.xl` 验证加密私钥与证书失败路径。

运行 `xl run examples/uri.xl` 使用 URI 连接、调整 RPC 超时并正常关闭。
`test/uri.xl` 和 `test/uri_tls.xl` 覆盖转义、协议选择、运行期超时和关闭后的资源状态。
