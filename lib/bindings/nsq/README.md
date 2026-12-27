# nsq 2.0.1

纯 xlang 同步客户端，通过 TCP 直接连接 nsqd。使用标准库的 NetEngine、TcpStream 和 NetLengthFramer，无需安装 Go 或原生扩展。需要一个可用的 nsqd 服务，默认地址为 127.0.0.1，TCP 端口为 4150。

## 第一次收发

在已设置候选包搜索路径的环境中，启动本机 nsqd，选用一个新的测试主题，运行 `xl run examples/delivery.xl -- 4150 my_test_topic`。示例创建主题和通道，发布一条消息并确认收到。使用既有通道会消费其中的消息。

```xl
import nsq

auto reader = nsq.Consumer("orders", "workers")
try
    auto writer = nsq.Publisher()
    try
        writer.publishBatch("orders", [b"one", b"two\0bytes"])
        for i in range(2)
            auto msg = reader.receive(5000)
            if msg == null then throw TimeoutError "等待订单超时" end
            println(msg.body.length)
            reader.finish(msg)
        end
        reader.stop()
    finally
        writer.close()
    end
finally
    reader.close()
end
```

## 发布

`Publisher(host="127.0.0.1", port=4150, timeoutMs=5000, maxMessageBytes=1048576, maxBatchBytes=5242880)` 创建独立连接。

- `publish(topic, data, delayMs=0)` 接收非空 bytes。正延迟使用 DPUB，单位为毫秒。传文本时使用 `string.bytes(text)`。
- `publishBatch(topic, messages)` 在一个 MPUB 请求中提交非空的字节数组列表。批量限制计入消息数量及每条消息前的四字节长度。整批在发送前进行大小检查。
- 发布成功表示收到了 nsqd 的 OK。超时或连接中断时，服务端可能已经接收了数据。客户端关闭这条连接，不会自动重发。再次发布前需调用 `reconnect()`，业务端应按自身的幂等策略处理不确定结果。

## 消费

`Consumer(topic, channel, host="127.0.0.1", port=4150, timeoutMs=5000, maxMessageBytes=1048576)` 连接后订阅。每个对象只交付一条尚未处理完的消息。多个工作者可各自使用同一主题、同一通道的独立连接。

| 调用 | 语义 |
| --- | --- |
| `receive(timeoutMs=-1)` | -1 使用构造时的超时，也可指定正毫秒值。首次发送 RDY 1，超时返回 null，保留已收到的部分帧和本次请求的剩余接收额度。帧未接收完整时若对端关闭连接，则抛出 IOError 并关闭会话。调用 `reconnect()` 后可重新接收。 |
| `finish(msg)` | 处理成功后发送 FIN。 |
| `requeue(msg, delayMs=0)` | 发送 REQ，要求立即或延迟重新入队。 |
| `touch(msg)` | 发送 TOUCH，延长当前消息的处理时间，仍受服务端最长处理时间限制。 |
| `stop()` | 无在途消息和待接收额度时发送 CLS，等待 CLOSE_WAIT 后关闭。 |
| `close()` | 可重复调用，直接关闭。未确认的消息可能要等服务端处理超时后才会重新交付。 |
| `reconnect()` | 丢弃旧连接的局部状态，重新建连和订阅。不会确认旧连接上的消息。 |

消息的 `body` 是独立的 bytes，`id` 是 16 位十六进制字符串，`attempts` 是投递次数，`timestampNs` 是服务端记录的 Unix 纳秒时间戳。确认、续期、重新入队都要传入本次 `receive` 返回的原对象。同一 ID 重投后，旧对象不能操作新投递。FIN、REQ、TOUCH 成功时协议没有应答，调用返回表示本地送出，异步错误可能在下一次读取时报告。

## 限制与兼容性

- 每个对象按顺序调用。正超时以毫秒计，默认消息上限为 1 MiB，批量为 5 MiB，均可配置至 64 MiB，服务端自己的限制仍然有效。应用层参数错误抛出 ValueError，在途状态错误抛出 RuntimeError。非法响应、断连、超限帧及发布超时会使连接失效，应在处理异常后重新连接。
- 读取时自动回复心跳。消费者没有后台读取线程，长时间不读取会被服务端断开，处理耗时工作应及时续期并持续消费。发布端在 IDENTIFY 时关闭空闲心跳。
- 保留 `cmdName`、`frameType`、`errorName`、`validTopic`、`validChannel`、`validMsgId`、`magic` 和 `featureSupported`。主题和通道采用 1 到 64 字节的 ASCII 名称，允许字母、数字、点、短横线和下划线，只允许末尾有一次 `#ephemeral`。辅助函数 `featureSupported` 沿用协议字段名称表，不能据此判断客户端已启用某项功能。
- 当前采用明文 NSQ V2 直连，限可信环境。尚未接入 nsqlookupd 发现、TLS、AUTH、压缩和多条并发在途消费。协议细节可参阅 [NSQ TCP 协议说明](https://nsq.io/clients/tcp_protocol_spec.html)。

## 复核

仓库根目录执行 `python -B tools/check_nsq_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild`。工具校验官方 nsqd 1.3.0 发行包的 SHA-256，只在仓库外解压测试服务，创建独立数据目录，使用回环地址和系统分配的 TCP、HTTP 端口。结束时停止本次服务。测试不会连接现有服务或安装候选包。

真实服务验证批量、延迟、二进制消息和重投，并通过 HTTP 统计核实最终状态。独立测试对端检查控制命令、心跳、分段读取、异常帧和确认丢失。Windows x64 是首个验收平台，Linux 仍待实测。
