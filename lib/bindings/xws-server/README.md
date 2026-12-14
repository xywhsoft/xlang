# xws-server

`import "xws-server" as websocket` 使用原生 `xhttp-server` 处理 HTTP Upgrade。`Server.withHandshake` 在请求回调内检查握手，可读取已选子协议、接受值和压缩协商。握手视图随回调返回失效。

在 HTTP 请求回调内使用 `Server.upgrade` 提交当前连接和事件处理函数。同步提交失败时，完成回调不会触发。成功时，完成回调借用已接管的连接，即使客户端把首帧与请求一起发送，消息事件也由接管后的连接处理。连接视图、消息视图和原生诊断只在各自的回调内有效，后续消息与控制帧事件由连接所属 Worker 串行处理。`Server.withHandshake` 的错误回调可用 `Server.reject` 发送原生协议错误对应的响应。

1. [检查服务端配置](examples/configure_server.xl) 从默认配置开始，检查允许的子协议和原生配置。运行 `xl run lib/bindings/xws-server/examples/configure_server.xl`，预期输出 `1 true`。
2. [完成回环握手](examples/upgrade_over_loopback.xl) 使用系统分配的回环端口，校验 101 和子协议，然后由服务端发送一条 Text 消息。运行 `xl run lib/bindings/xws-server/examples/upgrade_over_loopback.xl`，预期输出 `101 ready`。
3. [自定义握手响应头](examples/add_upgrade_headers.xl) 先验证握手，再通过 `Server.withHeaders` 添加请求标识，最后用 `Server.upgradeAccept` 提交。运行 `xl run lib/bindings/xws-server/examples/add_upgrade_headers.xl`，预期输出 `101 demo-42`。XRT 在提交时复制附加字段，拒绝 `Connection`、`Upgrade`、`Sec-WebSocket-*` 及正文分帧字段。
4. [限制压缩窗口](examples/select_deflate_window.xl) 检查客户端提出的压缩参数，并把服务端窗口从 13 位改为 12 位。运行 `xl run lib/bindings/xws-server/examples/select_deflate_window.xl`，预期输出 `13 12`。
5. [等待升级并取走连接](examples/await_upgrade.xl) 在请求 Worker 调用 `Server.upgradeAsync`，把 Future 交给主线程等待。主线程取走连接，在关闭结果和 Future 后发送消息。运行 `xl run lib/bindings/xws-server/examples/await_upgrade.xl`，预期输出 `101 ready`。

`Server.upgradeAsync` 使用原生 Upgrade Future，支持与 `Server.upgrade` 相同的握手配置和同步压缩策略。请求回调应在提交后尽快返回，让 Worker 完成 101 响应。需要接收消息和控制帧事件时使用 `Server.upgrade`。

`UpgradeFuture.waitFor` 以毫秒为单位，默认无限等待。超时可以继续等待。`cancel()` 请求取消并中止正在升级的 HTTP 连接，最终状态由 XRT 发布。`raiseCause()` 抛出失败原因。`result()` 仅在成功时返回持有独立引用的 `UpgradeResult`，其他状态返回 `null`。

多次调用 `result()` 或 `UpgradeResult.retain()` 共享一次连接移交。`hasConnection` 只查询连接是否仍在结果里，`takeConnection()` 成功一次，此后返回 `null`。分别关闭 Future 和每个结果引用。最后一个引用释放时，XRT 中止并释放尚未取走的连接。取走后由调用方发起关闭握手或调用 `abort()`，再用 `close()` 释放引用。

`HandshakeView.withReply` 在 HTTP Worker 上提供回调期内有效的 101 Reply 视图。应用线程处理自有的 `xhttp.HttpServerRequest` 时，可用 `Server.withHandshake` 检查请求，再通过 `RequestHandshakeView.reply` 取得独立的 `xhttp.HttpReply`。即使原始请求已经关闭，Reply 仍可单独读取和编辑。使用后调用 Reply 的 `close`。

`Server.withHandshake` 和 `Server.upgrade` 都可接收同步的 `selectDeflate` 策略。XRT 先给出默认响应，策略可以在回调中修改响应，并以 `true` 提交给 XRT 校验。返回 `false` 表示主动放弃本次压缩协商，抛出异常会终止握手。报价和响应视图随回调退出失效。

[TLS 和压缩验收程序](test/wss_contract.xl) 使用配套回环证书验证主机名和 HTTP/1.1 ALPN，通过同一策略限制窗口并解压校验服务端发送的 WebSocket 帧。
