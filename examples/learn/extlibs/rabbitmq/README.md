# 本机消息队列练习

[返回扩展库路线](../README.md)

准备 xlang 0.6.2、RabbitMQ 扩展 2.0.0，以及一台仅供练习的本机 RabbitMQ 消息代理。消息代理在 `127.0.0.1` 上接受 AMQP 0-9-1 连接。课程默认端口为 `5672`，默认使用消息代理的本机 `guest` 测试账户。若测试实例使用其他端口或账户，在当前终端设置 `XLANG_RABBIT_PORT`、`XLANG_RABBIT_USER` 和 `XLANG_RABBIT_PASSWORD`。凭据从环境读取。

从仓库根目录运行以下命令。从发行目录运行时，编译器路径改为 `./xl.exe` 或 `./xl`。

```powershell
./release/win_x64/xl.exe run examples/learn/extlibs/rabbitmq/01_empty_queue.xl
./release/win_x64/xl.exe run examples/learn/extlibs/rabbitmq/02_publish_and_ack.xl
```

```sh
./release/linux_x64/xl run examples/learn/extlibs/rabbitmq/01_empty_queue.xl
./release/linux_x64/xl run examples/learn/extlibs/rabbitmq/02_publish_and_ack.xl
```

## 发布和读取

1. [声明独占队列并识别空结果](01_empty_queue.xl)
1. [发布、读取并确认一条消息](02_publish_and_ack.xl)
1. [传递含零字节的正文](03_keep_a_zero_byte_in_a_message.xl)
1. [区分零字节消息与没有交付](04_distinguish_empty_body_from_no_delivery.xl)
1. [按发布顺序读取同一队列](05_read_messages_in_publish_order.xl)

第一课输出 `queue is empty`，第二课输出 `tea`。先试着把第二课的 `b"tea"` 改成 `b"coffee"`。一次成功的 `get` 返回正文和交付标签，正文长度可以为零。当前没有可交付的消息时，`get` 返回 `null`。

## 连接、队列和交付标签

1. [关闭连接后读取已取得的正文](06_keep_a_message_body_after_closing.xl)
1. [从两个连接核对独占队列的归属](07_use_an_exclusive_queue_from_its_owner.xl)
1. [关闭所有者后重新声明并核对队列内容](08_redeclare_an_exclusive_queue_after_close.xl)
1. [拒绝无效队列名并继续使用当前连接](09_recover_from_invalid_queue_name.xl)
1. [在各自的通道确认数值相同的交付标签](10_ack_equal_delivery_tags_on_their_own_channels.xl)

连接在 `finally` 中关闭，代理随后清理该连接拥有的独占队列。第八课用新连接声明同名队列，读回结果应为空。第十课用两个连接各自的交付标签确认消息。这里使用消费者确认，`ack` 告诉代理某条交付已经处理。 [RabbitMQ 消费者确认指南](https://www.rabbitmq.com/docs/confirms#consumer-acks)

第三至十课默认生成独占队列名。手动设置 `XLANG_RABBIT_QUEUE` 时，给并行运行的每个进程分配不同的简短名称。两端发行包里的 `extlibs/rabbitmq/examples/message.xl` 用一份程序演示含零字节正文的往返。 [Windows 原版对照](../legacy-topics.md)
