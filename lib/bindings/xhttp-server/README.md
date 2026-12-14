# xhttp-server

`import "xhttp-server" as server` 将原生 HTTP/1.1 服务器绑定到已启动的 `NetEngine`。包依赖同版本的 `xhttp`。

```powershell
xl run lib/bindings/xhttp-server/examples/serve_over_loopback.xl
xl run lib/bindings/xhttp-server/examples/route_over_loopback.xl
xl run lib/bindings/xhttp-server/examples/serve_https_over_loopback.xl
xl run lib/bindings/xhttp-server/examples/route_https_over_loopback.xl
xl run lib/bindings/xhttp-server/examples/stream_upload_over_loopback.xl
```

五个示例均在回环地址绑定动态端口，依次输出 `200 hello`、`200 blue`、`200 secure`、`200 blue` 和 `200 streamed`。HTTPS 示例使用配套公开教学证书，只用于本机练习。

## 启动与等待

- `HttpServer.start(engine, address, config, request, shutdown)` 启动一个明文端点。由 `HttpServer.defaults()` 取得原生 HTTP 配置和毫秒超时。`localPort()` 查询实际绑定端口，`stats()` 取得原生统计快照。
- `HttpServer.startTls(engine, address, config, context, request, shutdown)` 启动 HTTPS 端点。第二个重载在 `context` 后接收 `TlsStreamOptions`，可设置握手和关闭超时。显式 ALPN 使用 `http/1.1`；空列表保留无 ALPN 的配置。
- `request` 在连接 Worker 执行。回调参数在回调结束时失效。`header(name)` 读取请求头，未找到时返回 `null`。缓冲请求的 `body()` 返回独立字节。`reply(status, contentType, body, headers)` 接收以空行结束的 HTTP 字段块，例如 `"Cache-Control: no-store\r\n\r\n"`。请求处理抛出错误时，绑定会尝试发送 500，连接已提交响应或无法发送时会中止连接。
- 在请求回调内，`connection.tls()` 给出借用的 TLS 流视图。可读取协商后的版本、密码套件和 ALPN。服务器保留原生握手配置；证书选择器与会话票据查询的调用状态随服务器关停释放。
- 接收方预先创建 `HttpRequestSlot`，处理器用 `request.retainInto(slot)` 放入一个原生请求引用。接收方用 `slot.take()` 取得 `xhttp.HttpServerRequest`，可以在服务器关闭后查询请求。空槽返回 `null`，已占用的槽保留现有请求。
- 关停时先 `drain()` 排空或 `abort()` 中止，再等待 `waitAsync()`，最后释放服务器和引擎。取消其中一个等待只影响该等待。`close()` 释放当前句柄；`retain()` 增加一份独立原生引用。

## 按路径分发请求

[路径参数示例](examples/route_over_loopback.xl) 用 `HttpServerRouter.defaults()` 取得路由数、节点数和字节数上限，再用 `HttpServerRouter.open(config)` 创建路由表。

1. 调用 `router.route("GET", "/colors/{name}", handler)` 注册完整请求处理函数。原生路由表复制方法和路径模板。重复注册或达到限额时抛出错误，已注册的路由保持可用。
2. 调用 `router.freeze()` 后才能用 `router.start(engine, address, config)` 启动明文服务器。冻结后不能再注册路由。服务运行期间持有路由表引用，启动成功后可以关闭应用端的路由表。
3. 在处理函数中用 `params.value("name")` 读取原始路径段。名称区分大小写，缺失返回 `null`。例如 `/colors/a%2Fb?x=1` 对应字节 `b"a%2Fb"`。参数视图只在回调内有效。

原生分发器处理未匹配的路径、方法不匹配和自动 OPTIONS 响应。路由处理函数抛出异常时，若尚未提交响应，服务端返回 500。已提交的响应不能替换，此时连接将中止。

## 为路由表启用 HTTPS

[HTTPS 路由示例](examples/route_https_over_loopback.xl) 保留了同一条颜色路由。冻结路由表后调用 `router.startTls(engine, address, config, context)`，客户端使用 `TlsStream` 验证证书，再发送 HTTP/1.1 请求。需要指定握手或关闭超时时，在 `context` 后传入 `TlsStreamOptions`，时间单位为毫秒。

服务器在启动时保存证书、握手参数和协议列表。证书选择器与会话票据查询回调由每个运行中的服务单独持有，直到服务最终关停。失败启动会释放本次取得的引用，原路由表仍可重试。路由表本身不持有 TLS 配置。

## 分阶段接收上传

[分块上传示例](examples/stream_upload_over_loopback.xl) 用 `router.routeEvents("POST", "/upload/{name}", finish, headers=choose, body=receive)` 注册处理函数。完整请求处理函数 `finish` 必填，其他回调可选。

1. `headers` 在读完请求头时选择策略。默认的 `XHTTP_SERVER_BODY_BUFFER` 会保留正文。`XHTTP_SERVER_BODY_STREAM` 把片段逐次交给 `body`。`XHTTP_SERVER_BODY_DISCARD` 只统计字节数。`XHTTP_SERVER_BODY_REJECT` 拒绝上传，应用可先发送拒绝响应。此时可在 `headers` 内用 `connection.setRequestBodyLimit(n)` 限制本次正文，单位为字节，零表示只接受空正文。
2. `body` 通过 `chunk.size` 读取片段长度。需要保留字节时调用 `chunk.copy()`。返回 `false` 终止请求。暂停时当前片段已被接受，`connection.pauseRequestBody()` 暂停后续片段，`connection.requestBodyPaused` 可查询状态。可在回调内调用 `connection.resumeRequestBody()` 安排恢复，重复恢复安全。暂停期间正文空闲超时仍生效。
3. 完整请求到达时，`finish` 可以读 `request.bodyBytes` 并发送响应。流式和丢弃模式不会额外保存整份正文。回调里的 `connection.server()`、`connection.request()`、路径参数和正文片段都只在本次回调内有效。保存引用不能延长有效期。
4. 可用 `release` 回调回收路由共享的应用状态。注册成功后，路由表最后一次释放时调用一次。注册失败由调用方处理，不触发 `release`。同一路由可以同时处理多个请求，应用应将每次上传的状态分开。

当前连接只在回调内借用。多端点监听、无路由的流式事件、跨线程持有连接、`HttpReply` 提交、Upgrade、服务端 Future 响应和中间件仍待接入。
