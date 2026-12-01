# RabbitMQ 客户端

使用 [rabbitmq-c](https://github.com/alanxz/rabbitmq-c) 的 AMQP 0-9-1 客户端。首版提供一个同步 TCP 连接及一个频道、独占队列声明、默认交换机发布、非自动确认取消息和显式确认。独占队列随连接关闭清理。二进制消息保留内嵌 NUL 和空载荷。

`get(queue)` 在队列无消息时返回 `null`，有消息时返回 `Delivery`。`ack(delivery.tag)` 在该连接的频道确认消息。取回的消息内容具有独立所有权。一次 `publish()` 完成意味着客户端已提交发送，broker publisher confirm 属于独立能力。

## 本地范例

用 `tools/stage_service_extlib.py rabbitmq` 构建候选并设置 `XLANG_PACKAGE_PATH`。启动一台仅供测试的本地 RabbitMQ，通过 `XLANG_RABBIT_PORT`、`XLANG_RABBIT_USER` 和 `XLANG_RABBIT_PASSWORD` 提供端口和测试凭据。`XLANG_RABBIT_QUEUE` 可为每次运行指定独占队列名。

运行 `xl run examples/message.xl`，预期输出 `RabbitMQ message ok`。`test/integration.xl` 另外检查空队列、空消息、UTF-8 字节及确认与关闭路径。
