# xws-client

`import "xws-client" as websocket` 使用原生 HTTP 客户端建立 WebSocket 连接。普通和 TLS 握手由上游在同一个网络 Worker 上完成，升级成功后由 `xws` 接管传输。

`Client.connect` 接收 URL 或可自定义 Header 的 `Client.request(url)`。`Client.defaults()` 提供原生超时和连接配置。子协议列表保留原生 HTTP 列表语法，压缩协商由 `EnableDeflate`、`RequireDeflate` 和 `Deflate` 配置。

在调用方等待 `ConnectAttempt.waitFor`，检查 `result()` 与 `raiseCause()`，并分别取走连接与 HTTP 响应。取消尝试调用底层 HTTP Call，关闭尝试会取消未完成的握手并清理未取走的引用。消息的起始、分块与结束回调在连接 Worker 上运行，回调视图只在本次调用内有效。保留消息时可调用 `copy()`。

```powershell
xl run lib/bindings/xws-client/examples/connect_over_loopback.xl
```

示例输出 `101 tea`，演示握手和首帧同一次到达、回调收到消息、异步返回文本和正常关闭。完成回调可读取握手状态和原生错误。消息回调抛出的错误会中止连接，关闭回调可读取该错误。

```powershell
xl run lib/bindings/xws-client/examples/send_fragments.xl
```

示例输出 `hello, WebSocket`。客户端在消息结束回调内用 `xws.WriterView` 发送文本分片，回环对端检查首帧、Continuation 和 FIN 后再拼接正文。
