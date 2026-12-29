# xws

`import "xws" as ws` 接入 XRT 的 WebSocket 连接扩展。连接配置、分片 Writer 和连接 Future 属于这个包。帧与 HTTP Upgrade 握手复用标准库，组管理由上游 `xws-group` 提供。

示例命令从配套 SDK 根目录运行。

## 设置连接预算

```sh
./xl run extlibs/xws/examples/configure_connection.xl
./xl run extlibs/xws/examples/configure_compressed_connection.xl
```

第一例设置客户端角色、线路帧、逻辑消息和发送队列预算，输出 `client 65536 16384 5000`。第二例将已有的压缩协商结果填入连接配置，限制解压输出，输出 `deflate 12 65536`。

`ControlReserve` 在发送预算中为控制帧留出空间。客户端帧的掩码占用额外线路字节。异步队列预算与线路发送预算分别生效，超时以毫秒为单位。显式子协议只在同步校验时借用。

`xws-client` 完成握手后可取出 `xws.Connection`。在调用方可提交 `textAsync`、`binaryAsync` 和 `closeAsync`，并用 `waitAsync` 等待可写、排空或关闭。提交 Future 的完成表示传输受理，排空使用单独的等待。最后用 `close()` 释放当前引用。

## 在 Worker 上发送分片

消息回调中的 `ConnectionView` 可直接提交短消息。`withWriter(opcode, callback)` 在同一 Worker 上打开一条出站文本或二进制消息，`withCompressedWriter` 使用已协商的 `permessage-deflate`。回调内调用 `WriterView.write` 发送非最终分片，再调用 `finish` 结束消息。文本的 UTF-8 验证跨分片进行，`finish()` 可以发送空的最终分片。

`finish` 成功后立即释放原生 Writer，回调内可继续打开下一条消息。`WriterView` 在回调返回时失效。回调离开时仍有已发分片且消息未结束，原生连接以 1011 关闭，关闭提交失败时中止连接。原生 `AGAIN` 保留当前 Writer 状态，可在回调期间重试。

运行 [回环发送示例](../xws-client/examples/send_fragments.xl)。

`ConnectionView.sendTake` 和 `WriterView.writeTake`、`finishTake` 接管整个非空 `Buffer`。原生受理后，源缓冲区及其别名都变空，可以重新填装。失败和背压保留原来的数据与容量。对于空的最终分片，调用 `finish()`。掩码、TLS 和压缩仍按原生协议路径处理。

## 发送与控制

[主动探测](examples/send_ping.xl)演示在调用线程上发送 Ping 并在对端解析掩码帧。[暂停和恢复](examples/pause_and_resume.xl)演示从消息回调暂停，处理完成后在调用线程恢复。[发送压缩消息](examples/send_compressed.xl)展示协商后发送和对端解压。[回调中回复压缩消息](examples/reply_compressed.xl)在收到请求后发送传感器编号、二进制样本、单位和结束标记。对端逐条解压并核对，输出 `sensor-7 42 C`。这些回环程序还需要配套的 `xws-client` 和 HTTP 客户端包。

- 在连接所属 Worker 的消息回调中，可用 `ConnectionView.send`、`ping`、`pong` 和 `sendClose`。在其他线程上用 `Connection` 的异步接口。保留连接请用 `retain()`，每个拥有引用都要分别 `close()`。释放引用不会代替关闭握手。
- `withTcp`、`withTls` 和 `withWorker` 仅在同步回调内提供观察视图，传输已脱离时不会进入回调。回调期间另外保留底层传输的引用。基础连接的借用视图不能在回调外继续使用。
- [发送不可变数据](examples/send_immutable.xl)展示 `binaryRefAsync`。非空 `bytes` 可交给 `sendRefAsync`、`textRefAsync` 和 `binaryRefAsync`。Worker 上可使用 `sendRef`、`textRef`、`binaryRef` 或分片的 `writeRef`、`finishRef`。文本按 UTF-8 校验。需要发送空负载时使用普通接口。
- 引用发送保留原始字节，提交后可以给变量重新赋值。失败或背压会撤销附加引用，成功后由传输负责释放。底层可能因掩码、TLS 等协议要求重新编码。引用接口要求配套的 `xl6NetRefFromBytesV1` 运行时导出。

从已经验证的 HTTP 升级槽接管 TCP/TLS，见 [xws-client](../xws-client/README.md)。任意外部流和跨回调保留 Writer 仍未开放。

## 回环练习

这些程序都能单独运行，例如 `./xl run extlibs/xws/examples/split_utf8.xl`。配套的 [回环连接](examples/loopback_exchange.xl)负责启动引擎、监听本机临时端口并回收连接。接收端解析实际传输的帧。

| 程序 | 练习 | 输出 |
| --- | --- | --- |
| [拆分 UTF-8](examples/split_utf8.xl) | 用引用发送两个分片，拼好再解码 | `你好` |
| [移交缓冲区](examples/move_buffers.xl) | 查看接管后的别名，再发送二进制首帧与续帧 | `tag 4` |
| [失败后重试](examples/retry_buffer.xl) | 文本校验失败后，用原缓冲区发送二进制内容 | `retained 2` |
| [观察传输](examples/watch_transport.xl) | 在 Worker 回应控制帧，在调用线程内同步查看 TCP 状态 | `tcp ready` |
| [等待排空](examples/drain_queue.xl) | 分别等待可写、提交和排空，读取异步队列长度与字节数 | `queued 0 0` |
| [压缩记录](examples/compress_records.xl) | 协商压缩，连续解压文本分片和二进制消息，再核对异步发送结果 | `block 3 saved` |

## 发送 NetBytes 的一段内容

[二进制区间范例](examples/send_net_bytes.xl)从五字节消息中取出中间三字节，其中包含一个零字节。

```sh
./xl run extlibs/xws/examples/send_net_bytes.xl
```

预期输出 `original 5 sent 3`。调用 `connection.binaryAsync(payload, 3, 1)` 时，第二个参数限制最多发送的字节数，第三个参数是从零开始的偏移量。长度默认为 `-1`，表示发到结尾。超过剩余长度时只发剩余部分。长度小于 `-1`、负偏移或超过末尾的偏移会失败。末尾偏移可以发送空消息。

- 在请求方使用 `binaryAsync`、`sendAsync`、`binaryCompressedAsync` 或 `sendCompressedAsync`。带 `send` 的方法在数据前传入操作码。连接协商压缩后才能发送压缩消息。
- 在消息回调中使用 `binary`、`send`、`binaryCompressed`、`sendCompressed`。发送分片时，`write` 和 `finish` 也接受相同的区间参数。
- 每次调用只在提交时读取原始数据。受理后可以重新赋值，失败时原数据可继续使用。省去了 `toBytes()` 生成的临时对象。异步排队、掩码、压缩和 TLS 仍可能复制数据。要使用 `sendRef` 等引用接口，请传入非空 `bytes`。

## 判断关闭握手是否完整

[关闭握手范例](examples/close_handshake.xl)让本地服务端先发关闭帧。客户端等待 `XWS_CONN_WAIT_CLOSE`，读取对端原因 `bye`。释放连接后再打印 `remote 1000 local 1000`。

- `connection.closeStatus()` 返回 `CloseStatus`，其中的 `Flags`、`Transport`、`LocalCode` 和 `RemoteCode` 都是复制出的数值。在消息回调中，`ConnectionView` 也可读取这个快照。
- 检查 `Flags` 是否包含 `XWS_CONN_CLOSE_CLEAN` 来确认双向握手完整。`XWS_CONN_CLOSE_SENT` 和 `XWS_CONN_CLOSE_RECEIVED` 分别表示已发送和已收到关闭帧。`XWS_CONN_CLOSE_REMOTE` 说明由对端发起。
- `Transport` 表示底层传输结果。例如主动中止时结果为 `XNET_RESULT_CANCELLED`。对端只关闭 TCP 时传输结果可以为 `XNET_RESULT_OK`，此时仍须检查握手标志。
- 需要对端关闭原因时，在 `connection.withCloseInfo` 的回调中调用 `info.reason()`。返回的字符串可以保存，`CloseView` 本身只在回调中有效。可在同一回调中读取 `info.transport`、关闭标志和两个状态码。
- 对同一连接反复读取关闭信息时，可先将检查函数保存为 `func(ws.CloseView) as bool` 类型的变量，再把变量传给 `withCloseInfo`。参见源码仓库的关闭状态对照程序 `lib/bindings/xws/bench/close_workload.xl`，其中 `visit` 每次传入函数名，`reuse` 在计时前创建一次回调，`snapshot` 直接读取状态值。
