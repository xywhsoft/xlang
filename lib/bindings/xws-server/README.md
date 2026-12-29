# xws-server

`import "xws-server" as websocket` 使用原生 `xhttp-server` 处理 HTTP Upgrade。`Server.withHandshake` 在请求回调内检查握手，可读取已选子协议、接受值和压缩协商。握手视图随回调返回失效。

示例命令从配套 SDK 根目录运行。

在 HTTP 请求回调内使用 `Server.upgrade` 提交当前连接和事件处理函数。同步提交失败时，完成回调不会触发。成功时，完成回调借用已接管的连接，即使客户端把首帧与请求一起发送，消息事件也由接管后的连接处理。连接视图、消息视图和原生诊断只在各自的回调内有效，后续消息与控制帧事件由连接所属 Worker 串行处理。`Server.withHandshake` 的错误回调可用 `Server.reject` 发送原生协议错误对应的响应。

1. [检查服务端配置](examples/configure_server.xl) 从默认配置开始，检查允许的子协议和原生配置。运行 `./xl run extlibs/xws-server/examples/configure_server.xl`，预期输出 `1 true`。
2. [完成回环握手](examples/upgrade_over_loopback.xl) 使用系统分配的回环端口，校验 101 和子协议，然后由服务端发送一条 Text 消息。运行 `./xl run extlibs/xws-server/examples/upgrade_over_loopback.xl`，预期输出 `101 ready`。
3. [自定义握手响应头](examples/add_upgrade_headers.xl) 先验证握手，再通过 `Server.withHeaders` 添加请求标识，最后用 `Server.upgradeAccept` 提交。运行 `./xl run extlibs/xws-server/examples/add_upgrade_headers.xl`，预期输出 `101 demo-42`。XRT 在提交时复制附加字段，拒绝 `Connection`、`Upgrade`、`Sec-WebSocket-*` 及正文分帧字段。
4. [限制压缩窗口](examples/select_deflate_window.xl) 检查客户端提出的压缩参数，并把服务端窗口从 13 位改为 12 位。运行 `./xl run extlibs/xws-server/examples/select_deflate_window.xl`，预期输出 `13 12`。
5. [等待升级并取走连接](examples/await_upgrade.xl) 在请求 Worker 调用 `Server.upgradeAsync`，把 Future 交给主线程等待。主线程取走连接，在关闭结果和 Future 后发送消息。运行 `./xl run extlibs/xws-server/examples/await_upgrade.xl`，预期输出 `101 ready`。
6. [按房间注册路由](examples/route_by_room.xl) 通过 `HttpServerRouter` 为多个房间注册一条 WebSocket 路由。运行 `./xl run extlibs/xws-server/examples/route_by_room.xl`，预期输出 `403 101 ready`。授权回调用 `params.matches("room", "public")` 直接检查房间名，无需复制路由参数。第一个请求被拒绝，第二个完成握手并收到问候消息。
7. [拒绝旧版本握手](examples/version_required.xl) 在握手错误回调中用 `Server.reject` 回复，客户端从 HTTP 426 中读出当前支持的协议与版本。运行 `./xl run extlibs/xws-server/examples/version_required.xl`，预期输出 `426 websocket 13`。
8. [判断选中的子协议](examples/check_subprotocol.xl) 用内存中的请求演示协商结果。运行 `./xl run extlibs/xws-server/examples/check_subprotocol.xl`，依次输出 `chat.v1 false` 和 `chat.v2 true`。
9. [在 TLS 连接上升级到 WebSocket](examples/upgrade_over_tls.xl) 先协商 HTTP/1.1，再选择应用子协议并检查首帧。运行 `./xl run extlibs/xws-server/examples/upgrade_over_tls.xl`，预期输出 `101 alerts.v1 online`。配套的 [TLS 课程身份](../xhttp-server/examples/tls_lesson_identity.xl) 仅供本机回环练习。

## 固定路由

`Server.routeDefaults()` 提供原生路由默认值。`config.Server` 控制连接和压缩策略，`config.Origin` 控制请求来源。调用 `Server.route(router, pattern, config, protocols, ...)` 注册路径后，XRT 保存配置和子协议快照。注册完成后冻结路由表并调用 `router.start`。

| Origin 策略 | 上游行为 |
| --- | --- |
| `XWS_SERVER_ORIGIN_SAME_HOST_OR_ABSENT` | 默认允许省略 Origin。提供时必须同源。 |
| `XWS_SERVER_ORIGIN_SAME_HOST` | 必须提供 Origin，协议、主机和有效端口均须匹配。 |
| `XWS_SERVER_ORIGIN_ANY` | 跳过来源检查，仅用于外层已校验来源的端点。 |

握手检查和来源检查通过后，`authorize` 才能读取请求、路径参数和已协商的握手。返回 `false` 时 XRT 拒绝升级并响应 403。策略抛错也会拒绝升级，宿主还会在后续检查点报告回调异常。来源检查不能替代用户授权。

`open` 在成功升级后借用连接，`onError` 接收握手或路由错误。连接上的消息、控制帧、背压、`error` 和 `close` 与 `Server.upgrade` 使用相同的回调类型。视图仅在相应回调中有效。多个连接共用一组处理函数，多 Worker 服务需要同步访问共享状态。

`close` 针对单条连接。服务器关停后，已经升级的连接仍可收发数据。路由表和所有活动连接释放最后的路由引用后，`release` 只调用一次，可能在最后关闭连接的 Worker 上执行。注册失败会回滚持有的回调引用，不调用 `release`。

## 异步升级与握手视图

`Server.upgradeAsync` 使用原生 Upgrade Future，支持与 `Server.upgrade` 相同的握手配置和同步压缩策略。请求回调应在提交后尽快返回，让 Worker 完成 101 响应。需要接收消息和控制帧事件时使用 `Server.upgrade`。

`UpgradeFuture.waitFor` 以毫秒为单位，默认无限等待。超时可以继续等待。`cancel()` 请求取消并中止正在升级的 HTTP 连接，最终状态由 XRT 发布。`raiseCause()` 抛出失败原因。`result()` 仅在成功时返回持有独立引用的 `UpgradeResult`，其他状态返回 `null`。

只读取状态时，`auto info = result.info()` 可取得独立的值。先检查 `info.HasConnection`，再读取 `info.Role` 和 `info.State`。其他结果引用取走连接后，已取得的快照保持原值。新快照的 `HasConnection` 为 `false`，此时的 `State` 为 `XWS_CONN_CLOSED`，不代表已移交的连接本身关闭了。

多次调用 `result()` 或 `UpgradeResult.retain()` 共享一次连接移交。`hasConnection` 只查询连接是否仍在结果里。`withConnection(inspect)` 同步提供只读的 `UpgradeConnectionView?`，可读取 `role`、`state` 和 `protocol()`。连接已被取走时回调收到 `null`。回调结束后视图失效，抛出异常不会转移连接。`takeConnection()` 成功一次，此后返回 `null`。分别关闭 Future 和每个结果引用。最后一个引用释放时，XRT 中止并释放尚未取走的连接。取走后由调用方发起关闭握手或调用 `abort()`，再用 `close()` 释放引用。

`HandshakeView.withReply` 在 HTTP Worker 上提供回调期内有效的 101 Reply 视图。应用线程处理自有的 `xhttp.HttpServerRequest` 时，可用 `Server.withHandshake` 检查请求，再通过 `RequestHandshakeView.reply` 取得独立的 `xhttp.HttpReply`。即使原始请求已经关闭，Reply 仍可单独读取和编辑。使用后调用 Reply 的 `close`。

`Server.withHandshake` 和 `Server.upgrade` 都可接收同步的 `selectDeflate` 策略。XRT 先给出默认响应，策略可以在回调中修改响应，并以 `true` 提交给 XRT 校验。返回 `false` 表示主动放弃本次压缩协商，抛出异常会终止握手。报价和响应视图随回调退出失效。

[TLS 和压缩验收程序](test/wss_contract.xl) 使用配套回环证书验证主机名和 HTTP/1.1 ALPN，通过同一策略限制窗口并解压校验服务端发送的 WebSocket 帧。

## 判断协商结果

握手视图和升级结果的连接视图都提供 `matchesProtocol(expected)`。它按字节比较选中的一个子协议，区分大小写。客户端提供的候选列表中包含某个名称，并不保证最终选中它。没有协商子协议或传入空串时返回 `false`。

只需判断是否为已知协议时，可在回调内直接调用 `handshake.matchesProtocol("chat")`。需要记录实际名称时，用 `protocol()` 取得独立字符串。两种调用都要求视图仍在有效期内。查看[路由授权](examples/route_by_room.xl)和[移交前检查连接](examples/await_upgrade.xl)。
