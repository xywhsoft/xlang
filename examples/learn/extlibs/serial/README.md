# 串口字节队列、短读写与回环

使用 Windows 或 Linux x64 发行目录中的 xlang 0.6.2 和 serial 1.0.0（ABI 1）。所有短课使用内存回环，无需设备。 [启动命令](../../README.md#开始运行)

## 先收发一个短消息

1. [通过串口回环收发文本](01_loopback_text.xl)
1. [在串口数据中保留零字节](02_loopback_bytes.xl)
1. [读取回环端口的名称与波特率](03_read_the_loopback_port_metadata.xl)
1. [核对文本写入后的 UTF-8 字节数](04_count_the_utf8_bytes_written_to_the_port.xl)

串口的读取上限、待收长度和写入返回值均以字节计。回环的端口名称与配置可以通过属性查看。

## 部分传输与分段解码

1. [先读一部分，再读取待收数据](05_read_part_of_the_queue_then_read_the_rest.xl)
1. [请求零字节并保留队列](06_request_zero_bytes_without_consuming_the_queue.xl)
1. [短写后只重试尚未发送的后缀](07_retry_the_remainder_after_a_short_write.xl)
1. [收齐跨读取边界的 UTF-8 字符](08_join_utf8_fragments_before_decoding.xl)

`readBytes` 返回实际收到的内容。需要按协议组帧时，可先把字节保存到缓冲区，再按消息边界解码。回环容量固定，队列满时用实际写入量决定怎样重试。

## 队列清理和读写边界

1. [丢弃旧队列后开始下一条消息](09_flush_unread_bytes_before_a_new_message.xl)
1. [离开端口作用域后读取已收到的缓冲区](10_keep_received_bytes_after_leaving_the_port_scope.xl)
1. [处理无效读长度并继续读取](11_recover_after_requesting_an_invalid_read_length.xl)
1. [处理空队列返回的零字节](12_read_an_empty_loopback_then_wait_for_data.xl)

`flush` 丢弃未处理的队列。读取返回的 `Buffer` 可以保留到端口对象离开作用域之后。实际设备还需要设备路径、访问权限以及能应答的对端。包内的 `extlibs/serial/examples/device.xl` 发送四字节 `PING`，等待 `PONG`。 [Windows 原版对照](../legacy-topics.md) · [Linux 原版对照](../legacy-linux.md)
