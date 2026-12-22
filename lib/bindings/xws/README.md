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

[主动探测](examples/send_ping.xl)演示在调用线程上发送 Ping 并在对端解析掩码帧。[暂停和恢复](examples/pause_and_resume.xl)演示从消息回调暂停，处理完成后在调用线程恢复。[发送压缩消息](examples/send_compressed.xl)展示协商后发送和对端解压。这些回环程序还需要配套的 `xws-client` 和 HTTP 客户端包。

- 在连接所属 Worker 的消息回调中，可用 `ConnectionView.send`、`ping`、`pong` 和 `sendClose`。在其他线程上用 `Connection` 的异步接口。保留连接请用 `retain()`，每个拥有引用都要分别 `close()`。释放引用不会代替关闭握手。
- `withTcp`、`withTls` 和 `withWorker` 仅在同步回调内提供观察视图，传输已脱离时不会进入回调。回调期间另外保留底层传输的引用。基础连接的借用视图不能在回调外继续使用。
- [发送不可变数据](examples/send_immutable.xl)展示 `binaryRefAsync`。非空 `bytes` 可交给 `sendRefAsync`、`textRefAsync` 和 `binaryRefAsync`。Worker 上可使用 `sendRef`、`textRef`、`binaryRef` 或分片的 `writeRef`、`finishRef`。文本按 UTF-8 校验。需要发送空负载时使用普通接口。
- 引用发送保留原始字节，提交后可以给变量重新赋值。失败或背压会撤销附加引用，成功后由传输负责释放。底层可能因掩码、TLS 等协议要求重新编码。引用接口要求配套的 `xl6NetRefFromBytesV1` 运行时导出。

从已经验证的 HTTP 升级槽接管 TCP/TLS，见 [xws-client](../xws-client/README.md)。任意外部流、跨回调保留 Writer 和直接接收 `NetBytes` 的重载仍未开放。
