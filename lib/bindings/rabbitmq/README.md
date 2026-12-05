# RabbitMQ 客户端

使用 [rabbitmq-c](https://github.com/alanxz/rabbitmq-c) 的 AMQP 0-9-1 客户端。TCP 连接建立后打开默认频道 1，也可在该连接上追加频道。独占队列随连接关闭清理。二进制消息保留内嵌 NUL 和空载荷。

`get(queue)` 在队列无消息时返回 `null`，有消息时返回 `Delivery`。`ack(delivery.tag)` 在该连接的频道确认消息。取回的消息内容具有独立所有权。一次 `publish()` 完成意味着客户端已提交发送，broker publisher confirm 属于独立能力。

## 连接选项与 TLS

`connectWithOptions(host, port, user, password, options, vhost)` 接收 `ConnectionOptions`。
它可分别设置建连、AMQP 握手和 RPC 超时，以及协商用的频道上限、帧上限和心跳。
超时单位为毫秒，`-1` 等待到操作结束或底层连接报错。心跳单位为秒。
`Connection.info()` 返回协商值和拥有独立寿命的客户端及服务端属性表。
`clientProperties` 可增加或覆盖客户端属性。能力表缺少 `consumer_cancel_notify` 时自动开启它。

给 `options.tls` 赋值后启用 TLS。默认检查 CA 链及主机名，允许 TLS 1.2 至 1.3，
使用 OpenSSL 的默认信任路径，也可用 `caFile` 指定 CA 证书。
双向 TLS 使用 `certificateFile`，并在 `keyFile` 和非空 `keyPem` 之间选择一个私钥来源。
加密私钥使用 `keyPassword`。文件和内存私钥均由 OpenSSL 在建连时加载。
通过 `SASL_EXTERNAL` 使用证书认证时，broker 需要配置 EXTERNAL 认证机制。
`tlsSupported()` 返回当前包是否编入 TLS 支持。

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
