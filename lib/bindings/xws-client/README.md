# xws-client

`import "xws-client" as websocket` 使用原生 HTTP 客户端建立 WebSocket 连接。普通和 TLS 握手由上游在同一个网络 Worker 上完成，升级成功后由 `xws` 接管传输。

示例命令从配套 SDK 根目录运行。

`Client.connect` 接收 URL 或可自定义 Header 的 `Client.request(url)`。`Client.defaults()` 提供原生超时和连接配置。子协议列表保留原生 HTTP 列表语法，压缩协商由 `EnableDeflate`、`RequireDeflate` 和 `Deflate` 配置。

在调用方等待 `ConnectAttempt.waitFor`，检查 `result()` 与 `raiseCause()`，并分别取走连接与 HTTP 响应。取消尝试调用底层 HTTP Call，关闭尝试会取消未完成的握手并清理未取走的引用。消息的起始、分块与结束回调在连接 Worker 上运行，回调视图只在本次调用内有效。保留消息时可调用 `copy()`。

```sh
./xl run extlibs/xws-client/examples/connect_over_loopback.xl
```

示例输出 `101 tea`，演示握手和首帧同一次到达、回调收到消息、异步返回文本和正常关闭。完成回调可读取握手状态和原生错误。消息回调抛出的错误会中止连接，关闭回调可读取该错误。

```sh
./xl run extlibs/xws-client/examples/send_fragments.xl
```

示例输出 `hello, WebSocket`。客户端在消息结束回调内用 `xws.WriterView` 发送文本分片，回环对端检查首帧、Continuation 和 FIN 后再拼接正文。

## 自行发送握手请求

[检查升级响应](examples/verify_upgrade.xl)使用 `Client.prepare(url, config, protocols)` 生成完整请求，并从 `Sec-WebSocket-Key` 头取得核对响应所需的值。`Client.prepare(request, config, protocols)` 返回副本，保留原请求的自定义头。两种调用都由调用者关闭新请求。

`Client.check(response, key, config, protocols, visit)` 使用发送时的配置核对状态码、Accept、子协议和扩展协商。检查未通过时抛出错误，不会进入回调。通过检查后，函数返回回调的布尔结果。回调内可读取 `Handshake.protocol()`、`compressed` 和 `deflate()`。要在回调外使用子协议，请保存返回的字符串。

只判断名称时，可以直接在回调里调用 `reply.matchesProtocol("demo.v2")`。它按字节比较选中的子协议，区分大小写。没有选中任何子协议或传入空串时返回 `false`。回调返回后视图即失效。

[离线判断子协议](examples/check_subprotocol.xl)演示如何验证同一份 101 响应。运行 `./xl run extlibs/xws-client/examples/check_subprotocol.xl`，依次输出 `demo.v1 false` 和 `demo.v2 true`。握手校验成功后，应用可以拒绝一个已经协商成功的协议。

## 等待连接建立

以下两个范例都使用回环端口。它们适合握手后主动发送数据的场景。需要接收消息或观察关闭事件时，使用上文带事件回调的 `Client.connect`，这样握手时已经到达的首帧也会交给消息处理函数。

```sh
./xl run extlibs/xws-client/examples/connect_with_future.xl
./xl run extlibs/xws-client/examples/connect_synchronously.xl
./xl run extlibs/xws-client/examples/inspect_result.xl
```

[异步连接](examples/connect_with_future.xl)输出 `101 ready`。`Client.connectAsync` 接受 URL 或自定义请求。调用 `waitFor` 等待结束，检查 `state` 并用 `raiseCause()` 取得失败原因。超时后仍可继续等待或显式调用 `cancel()`。关闭 Future 释放当前引用。需要取消挂起的握手时应先请求取消。

[同步连接](examples/connect_synchronously.xl)输出 `online`。`Client.connectSync` 直接返回 `ConnectResult`。调用同步连接和阻塞等待时请避开网络 Worker。

[取出响应与连接](examples/inspect_result.xl)直接用 URL 发起同步连接，再分别取出 HTTP 响应和 WebSocket 连接。关闭握手结果后读取状态码与子协议，向回环对端发送消息。对端确认收到消息后才输出 `101 events.v1`。本例和[同步握手](examples/connect_synchronously.xl)都会在对端任务失败时读取 `server.error()`，将原因传回主线程。

## 观察和取走资源

- 成功后用 `future.info()` 取得当前快照，读取 `HasConnection` 和 `ResponseStatus`。尚未成功时该方法抛出错误。读取快照不创建结果句柄。
- `future.result()` 在未完成、失败或已取消时返回 `null`。成功时每次调用产生一个需要关闭的结果引用。`result.retain()` 可增加独立引用。
- 所有引用共享同一份连接和响应。分别调用 `takeConnection()`、`takeResponse()` 转移所有权，再次取走同一资源会得到 `null`。此后新快照的相应字段为 `false` 或 `0`，已有快照保持原值。
- 取走的连接和响应需要调用者各自关闭。未取走的对象由最后一个结果引用释放，Future 自身也会持有结果。

[性能范例](bench/future_workload.xl)在关闭网络引擎后，比较 Future 状态、结果获取、状态快照、结果保留和配置初始化。配套的 [C 对照](bench/future_reference.c) 和 [运行工具](../../../tools/check_xws_client_bench.py) 会核对两种执行顺序、静态与动态包选择、输出和堆计数。

## 接管已经验证的 HTTP 升级

[沿用握手连接](examples/attach_upgraded_stream.xl)演示自行发起 HTTP 请求、核对响应，再沿用同一连接发送消息。常规连接可以直接使用 `Client.connect`。

1. 用 `Client.prepare` 准备请求，保存 Key。调用 HTTP 客户端的 `submit`，在完成回调中将响应送入 `HttpCallResponseSlot`，将传输送入 `HttpUpgradeSlot`。
2. 取出响应，并用原 Key、协议列表和选项调用 `Client.check`。确认服务端的选择后，将协商结果填入客户端角色的 `ws.ConnectionConfig`。范例要求子协议为 `chat.v1` 且未启用压缩。
3. 对普通连接调用 `Client.attachTcp`，对加密连接调用 `Client.attachTls`。两个入口都接受可选的消息和关闭回调。接管只处理流，调用前必须完成握手校验。
4. 创建失败后原流仍在槽内，成功后只有连接持有该传输。若接管成功后语言句柄构造失败，适配器将中止连接。成功后使用标准的 `ws.Connection` 接口。关闭未取走传输的槽会中止该传输。

接管在传输所属 Worker 上执行。普通线程等待创建完成，同引擎的其他 Worker 不能阻塞等候。消息可能先于发起线程取得返回值到达。参见[早到帧和失败回滚测试](test/attach_contract.xl)。
