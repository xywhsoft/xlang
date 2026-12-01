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

第一课输出 `queue is empty`。独占队列刚声明时，`get` 返回 `null`。第二课输出 `tea`。`get` 返回正文和交付标签，`ack` 使用标签告诉消息代理这条消息已处理。两课在 `finally` 中关闭连接，代理会清理该连接创建的独占队列。

把第二课的 `b"tea"` 改成 `b"coffee"` 并重新运行，输出应随之改变。并行运行练习时，可为每个进程设置不同的 `XLANG_RABBIT_QUEUE`。练习结束后可关闭专用消息代理。
