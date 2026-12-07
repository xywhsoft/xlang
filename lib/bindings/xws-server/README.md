# xws-server

`import "xws-server" as websocket` 使用原生 `xhttp-server` 处理 HTTP Upgrade。`Server.withHandshake` 在请求回调内检查握手，可读取已选子协议、接受值和压缩协商。握手视图随回调返回失效。

在 HTTP 请求回调内使用 `Server.upgrade` 提交当前连接和事件处理函数。同步提交失败时，完成回调不会触发。成功时，完成回调借用已接管的连接，即使客户端把首帧与请求一起发送，消息事件也由接管后的连接处理。连接视图、消息视图和原生诊断只在各自的回调内有效，后续消息与控制帧事件由连接所属 Worker 串行处理。`Server.withHandshake` 的错误回调可用 `Server.reject` 发送原生协议错误对应的响应。

1. [检查服务端配置](examples/configure_server.xl) 从默认配置开始，检查允许的子协议和原生配置。运行 `xl run lib/bindings/xws-server/examples/configure_server.xl`，预期输出 `1 true`。
2. [完成回环握手](examples/upgrade_over_loopback.xl) 使用系统分配的回环端口，校验 101 和子协议，然后由服务端发送一条 Text 消息。运行 `xl run lib/bindings/xws-server/examples/upgrade_over_loopback.xl`，预期输出 `101 ready`。
3. [自定义握手响应头](examples/add_upgrade_headers.xl) 先验证握手，再通过 `Server.withHeaders` 添加请求标识，最后用 `Server.upgradeAccept` 提交。运行 `xl run lib/bindings/xws-server/examples/add_upgrade_headers.xl`，预期输出 `101 demo-42`。XRT 在提交时复制附加字段，拒绝 `Connection`、`Upgrade`、`Sec-WebSocket-*` 及正文分帧字段。
4. [限制压缩窗口](examples/select_deflate_window.xl) 检查客户端提出的压缩参数，并把服务端窗口从 13 位改为 12 位。运行 `xl run lib/bindings/xws-server/examples/select_deflate_window.xl`，预期输出 `13 12`。

`HandshakeView.withReply` 在 HTTP Worker 上提供回调期内有效的 101 Reply 视图。应用线程处理自有的 `xhttp.HttpServerRequest` 时，可用 `Server.withHandshake` 检查请求，再通过 `RequestHandshakeView.reply` 取得独立的 `xhttp.HttpReply`。即使原始请求已经关闭，Reply 仍可单独读取和编辑。使用后调用 Reply 的 `close`。

`Server.withHandshake` 和 `Server.upgrade` 都可接收同步的 `selectDeflate` 策略。XRT 先给出默认响应，策略可以在回调中修改响应，并以 `true` 提交给 XRT 校验。返回 `false` 表示主动放弃本次压缩协商，抛出异常会终止握手。报价和响应视图随回调退出失效。

[TLS 和压缩验收程序](test/wss_contract.xl) 使用配套回环证书验证主机名和 HTTP/1.1 ALPN，通过同一策略限制窗口并解压校验服务端发送的 WebSocket 帧。
