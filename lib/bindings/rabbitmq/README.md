# RabbitMQ 客户端

使用 [rabbitmq-c](https://github.com/alanxz/rabbitmq-c) 的 AMQP 0-9-1 客户端。TCP 连接建立后打开默认频道 1，也可在该连接上追加频道。独占队列随连接关闭清理。二进制消息保留内嵌 NUL 和空载荷。

`get(queue)` 在队列无消息时返回 `null`，有消息时返回 `Delivery`。`ack(delivery.tag)` 在该连接的频道确认消息。取回的消息内容具有独立所有权。一次 `publish()` 完成意味着客户端已提交发送，broker publisher confirm 属于独立能力。

## 交换机与队列

- `declareQueue(name, passive, durable, exclusive, autoDelete)` 返回 `QueueInfo`，包含 broker 返回的实际队列名、就绪消息数和消费者数。用空名字请求 broker 分配。队列名由 xlang 持有，后续 RPC 或连接关闭后仍可访问。
- `purgeQueue(queue)` 和 `deleteQueue(queue, ifUnused, ifEmpty)` 返回 broker 确认清除的消息数。
- `declareExchange(exchange, kind, passive, durable, autoDelete, internal)` 支持 broker 提供的交换机类型。`deleteExchange(exchange, ifUnused)` 可要求交换机处于未使用状态。
- `bindQueue()` 和 `unbindQueue()` 的参数依次为队列、来源交换机和路由键。`bindExchange()` 和 `unbindExchange()` 的前两项依次为目的和来源交换机。
- `publishTo(exchange, routingKey, payload)` 发送二进制载荷。空交换机名表示默认交换机。消息按 broker 的路由规则异步进入队列。

以上方法使用调用者的频道。被动声明失败等 broker 频道错误会抛出带回复码的
`RuntimeError`，同一连接的其他频道仍可使用。当前拓扑方法向 broker 传递空 AMQP 参数表。
[RabbitMQ 交换机](https://www.rabbitmq.com/docs/exchanges) ·
[RabbitMQ 队列](https://www.rabbitmq.com/docs/queues)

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

## 本地范例

用 `tools/stage_service_extlib.py rabbitmq` 构建候选并设置 `XLANG_PACKAGE_PATH`。启动一台仅供测试的本地 RabbitMQ，通过 `XLANG_RABBIT_PORT`、`XLANG_RABBIT_USER` 和 `XLANG_RABBIT_PASSWORD` 提供端口和测试凭据。`XLANG_RABBIT_QUEUE` 可为每次运行指定独占队列名。

运行 `xl run examples/message.xl`，预期输出 `RabbitMQ message ok`。`test/integration.xl` 另外检查空队列、空消息、UTF-8 字节及确认与关闭路径。

运行 `xl run examples/routing.xl` 使用 topic 交换机和 broker 分配的队列。
`test/topology.xl` 验证绑定、通配符路由、空和二进制消息、队列计数、清除和条件删除。

运行 `xl run examples/channels.xl` 在同一连接上使用两个频道发送与接收。
`test/channels.xl` 检查频道上限、编号复用、作用域、重新入队和 broker 错误隔离。
将测试 broker 的 `channel_max` 设为 4，并给测试进程传入 `XLANG_RABBIT_CHANNEL_MAX=4`，
可以验证协商上限和分配耗尽后的行为。
