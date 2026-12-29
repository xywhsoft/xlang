# xhttp-client

使用 `import "xhttp-client" as client`。包复用 XRT 的 HTTP/1 客户端、xlang 的 `NetEngine`、`xhttp.HttpRequest` 和 `xhttp.HttpResponse`。高层客户端支持 TCP、HTTPS、代理、重定向、重试、连接池、Future、Cookie、响应解压和缓存。

示例命令从配套 SDK 根目录运行。

## 本机练习

```sh
./xl run extlibs/xhttp-client/examples/get_over_loopback.xl
./xl run extlibs/xhttp-client/examples/scoped_request.xl
./xl run extlibs/xhttp-client/examples/cancel_pending_request.xl
./xl run extlibs/xhttp-client/examples/reuse_cached_response.xl
./xl run extlibs/xhttp-client/examples/retry_get_over_loopback.xl
./xl run extlibs/xhttp-client/examples/choose_retry_per_request.xl
./xl run extlibs/xhttp-client/examples/receive_sse_over_loopback.xl
./xl run extlibs/xhttp-client/examples/stream_response_body.xl
./xl run extlibs/xhttp-client/examples/pause_download.xl
./xl run extlibs/xhttp-client/examples/post_generated_body.xl
./xl run extlibs/xhttp-client/examples/upgrade_tcp_over_loopback.xl
./xl run extlibs/xhttp-client/examples/upgrade_tls_over_loopback.xl
./xl run extlibs/xhttp-client/examples/post_over_loopback.xl
./xl run extlibs/xhttp-client/examples/inspect_http_engine.xl
./xl run extlibs/xhttp-client/examples/inspect_before_take.xl
./xl run extlibs/xhttp-client/examples/share_resolver.xl
./xl run extlibs/xhttp-client/examples/request_over_tunnel.xl
./xl run extlibs/xhttp-client/examples/reuse_connection.xl
./xl run extlibs/xhttp-client/examples/resume_https.xl
./xl run extlibs/xhttp-client/examples/follow_redirect.xl
./xl run extlibs/xhttp-client/examples/send_binary_methods.xl
./xl run extlibs/xhttp-client/examples/keep_request_snapshot.xl
./xl run extlibs/xhttp-client/examples/retain_client_policy.xl
```

| 练习 | 观察结果 |
| --- | --- |
| [回环 GET](examples/get_over_loopback.xl) | 读取状态和正文，输出 `200 hello` |
| [取消请求](examples/cancel_pending_request.xl) | 在服务端回复前取消，输出 `request cancelled` |
| [复用缓存](examples/reuse_cached_response.xl) | 关闭回环服务后再次读取，输出 `200 cached` |
| [重试 GET](examples/retry_get_over_loopback.xl) | 收到 503 后重试，输出 `200 ready 1` |
| [按请求选择是否重试](examples/choose_retry_per_request.xl) | 同一客户端先禁用本次重试，再恢复继承。输出 `503 busy 0` 和 `200 ready 1` |
| [接收服务器发送事件](examples/receive_sse_over_loopback.xl) | 通过请求头指定传感器，订阅后关闭原请求。本机对端核对字段，输出 `reading 21.5 7` 后停止订阅 |
| [流式接收正文](examples/stream_response_body.xl) | 按回调顺序合并正文，输出 `streamed 9 hello sse` |
| [按需生成正文](examples/post_generated_body.xl) | 提交后再生成正文，输出 `uploaded 7` |
| [移交 TCP 流](examples/upgrade_tcp_over_loopback.xl) | HTTP 101 后先读取 R，再发送 AW。输出的是应用缓冲区拼齐的字节数 `buffered 3` |
| [移交 TLS 流](examples/upgrade_tls_over_loopback.xl) | HTTP 101 后关闭结果和 Future，通过同一条 TLS 连接接收读数并回传确认。输出 `TLS reading 21 acknowledged` |
| [提交二进制正文](examples/post_over_loopback.xl) | 使用固定长度的 POST，输出 `accepted 202` |

## 在新连接上恢复 HTTPS 会话

[会话票据](examples/resume_https.xl)使用配套的 [TLS 教学身份](../xhttp-server/examples/tls_lesson_identity.xl)，只在本机回环地址运行。客户端使用课程信任库验证 `localhost`。教学身份及固定验证时间只用于练习。

三次请求都使用新连接。首次请求后缓存一张票据。第二次请求命中缓存，服务端收到一次票据查询。调用 `clearResume()` 删除缓存后再发请求，服务端的查询次数保持不变。程序输出 `ticket hits 1 cleared 1`。对比[复用连接](examples/reuse_connection.xl)，可以用 `result.info().ReusedConnection` 区分是否沿用了原连接。

## SSE 暂停和断线重连

两个范例都监听临时回环端口。用配套 SDK 的命令行从 SDK 根目录运行。

```sh
./xl run extlibs/xhttp-client/examples/pause_sse.xl
./xl run extlibs/xhttp-client/examples/reconnect_sse.xl
```

[暂停与恢复](examples/pause_sse.xl)让服务端一次发来两条消息。第一条到达时在回调里调用 `control.pause()`，再通知主线程。主线程确认第二条尚未送达后调用 `session.resume()`。收到第二条后停止订阅，输出 `resumed 2`。跨线程只传递通知，回调参数留在回调内使用。消息计数在回调成功返回后更新。主线程收到通知时，计数可能还没有增加。

[断线重连](examples/reconnect_sse.xl)让服务端发出编号 42 的事件并断开。客户端将服务端建议的 5 毫秒重试间隔调整到配置下限 20 毫秒。第二次请求到达时，服务端核对 `Last-Event-ID: 42`，返回 HTTP 204 结束订阅。输出 `reconnects 1 status 204`。

## 连接池、重定向与客户端配置

下列程序各自独立运行。前三个在本机动态端口验证真实的请求和响应。[测试对端](examples/fixtures/http_peer.xl)负责解析请求并按字节核对正文。最后一个只检查配置。

| 程序 | 操作 | 预期输出 |
| --- | --- | --- |
| [复用连接](examples/reuse_connection.xl) | 同一个 TCP 连接先读后写，用返回值和池统计核对复用次数 | `requests 2 opened 1 reused 1` |
| [跟随重定向](examples/follow_redirect.xl) | 单次 GET 跟随 302 的相对地址，检查跳数和最终正文 | `redirects 1 here` |
| [提交二进制数据](examples/send_binary_methods.xl) | 同步 POST、PATCH 在独立任务中接受请求，异步 PUT 由当前任务接收。正文含零字节 | `POST PATCH PUT 3` |
| [保留请求副本](examples/keep_request_snapshot.xl) | 用回调发出 GET 和二进制 PUT。关闭调用句柄后再检查副本中的方法、请求目标及正文 | `GET /readings`、`PUT /readings 3` |
| [保留客户端策略](examples/retain_client_policy.xl) | 读取代理地址，关闭客户端后继续使用独立持有的 Cookie 容器和缓存 | `cookies 1 cached 0` |

## 请求和关闭

- `doAsync` 和 `doSync` 接收已有请求。上游在提交过程中冻结请求，成功后可独立关闭原请求。`getAsync`、`postAsync`、`sendBytesAsync` 及其同步版本直接使用对应的原生入口。
- `HttpFuture.waitFor` 的超时单位是毫秒。返回 `XWAIT_TIMEOUT` 后仍可等待或取消。成功后 `result()` 增加一份原生结果引用，关闭 Future 后结果仍有效。`raiseCause()` 抛出 Future 保存的失败链。
- `HttpResult.takeResponse()` 移交独立的响应所有权。多个结果引用共享同一个移交位置，重复取得返回 `null`。正常响应可在结果和客户端关闭后读取。
- `drain` 停止接收新调用，并让活动调用完成。`abort` 停止接收并取消活动调用。`waitAsync` 等待客户端完成排空，取消这个等待只影响等待者。完整顺序是排空或中止、等待、关闭客户端句柄，最后关闭引擎。

## 当前绑定范围

`HttpClientConfig` 和 `HttpCallOptions` 从原生默认值初始化。客户端在构造成功后持有运行中 Engine 的生命周期引用。语言层遵循现有受管句柄的调用线程约束。

- HTTPS 默认验证系统信任链和 URL 主机名。用 `openTls(engine, context)` 提供自己的 `TlsClientContext`，或用 `openConfigured` 同时设置 TLS、代理和 HTTP 策略。HTTP/1 使用 `http/1.1` ALPN 及自己的会话票据缓存，通过 `resumeStats()` 观察统计，通过 `clearResume()` 清空票据。
- 在 `openConfigured` 传入 `NetProxy` 可设默认代理。用 `HttpCallOptions.ProxyMode` 和 `doAsync` 或 `doSync` 的代理重载选择单次路由。`proxyInfo()` 返回代理地址、类型和认证方式。
- 用 `xhttp-policy.CookieJar` 和 `xhttp-policy.Cache` 管理客户端的状态。`cookieJar()` 和 `cache()` 返回带独立引用的句柄。公共后缀回调跟随 Jar 的最后一个引用释放，客户端关闭后仍可通过保留的 Jar 继续检查域名。配置版 `doAsync`、`doSync` 接收 Cookie 和缓存分区键。`HttpCallOptions.Decompress` 可保留压缩原文，`HttpResult.info().Cache` 报告本次缓存结果。
- `HttpClientConfig.Retry.MaxRetries` 为零时默认关闭重试。`HttpCallOptions.Retry.Mode` 可继承、启用或关闭单次调用的重试，显式启用时会为零额度使用上游默认值。退避以毫秒计，`Retry-After` 按 HTTP 字段语义解析并换算为毫秒。等待计入请求总超时。`HttpResult.info().Retries` 报告实际启动的额外尝试次数。
- 复用同一份调用选项时，`options.Retry = client.HttpClient.retryOptionsDefault()` 会清除上一次请求的重试覆盖设置，恢复继承客户端策略。客户端配置和其他调用选项保持不变。
- 原生策略要求请求方法幂等且正文可重放。调用方确认业务允许重复副作用后，可以用 `XHTTP_RETRY_UNSAFE` 单次授权非幂等方法，正文仍须可重放。额度耗尽后，最后的 HTTP 响应仍按正常结果交付。

## 服务器发送事件

- `SseSession.connect` 从 URL 发起 GET，`connectRequest` 在返回前克隆已有的无正文 GET 请求。两者支持传入 `NetProxy` 和 `CancellationToken`。当选择显式代理时，将 `config.Http.ProxyMode` 设为 `XHTTP_PROXY_EXPLICIT`。
- `defaults()` 初始化 SSE 专用的 HTTP 和解析器配置。服务端的 `retry:` 字段由解析器保存，实际重连延迟限制在 `RetryMin` 到 `RetryMax`。`info().Retry` 是原始解析值，`retrying` 回调的延迟是实际毫秒数。重连时原生会话发送最近的 `Last-Event-ID`。HTTP 204 结束会话。
- `open`、`message`、`comment` 和 `retry` 返回 `false` 可终止订阅。异常作为原生 SSE 错误的原因保留。`message` 必填，解析器的 `EmitComments` 和 `EmitRetry` 分别控制注释和重试更新的回调。终态由唯一的 `close` 回调报告。
- 在项目回调内用 `control.pause()` 暂停，再由持有会话句柄的一侧调用 `session.resume()`。响应、消息、注释、控制及错误视图只在所属回调内有效。`message.data()` 等取值方法按需复制内容，取得的 `bytes` 可以在回调结束后使用。
- `stop()` 主动停止会话。`close()` 释放当前 xlang 引用，`retain()` 增加一份独立引用。等待终态后可调用 `raiseCause()` 取得错误链，随后关闭句柄并排空 HTTP 客户端。

## 直接 Call 与流式响应

- `HttpClient.submit(request, options, done, ...)` 在提交时冻结请求，并返回独立的 `HttpCall`。提交成功后即可关闭原请求。回调使用其 `HttpCallControl` 参数，首个回调可能早于提交返回。
- 已知 URL 时可用 `get(url, options, done)`、`post(url, data, contentType, options, done)` 和 `sendBytes(method, url, data, contentType, options, done)` 直接返回 `HttpCall`。后两者在提交时由 XRT 复制固定正文，空 `contentType` 会省略请求的 Content-Type。三者接受与 `submit` 相同的回调、代理、取消令牌和请求选项。
- 可选的 `informational`、`headers` 和 `body` 分别接收临时响应、最终响应头和正文块。提供 `body` 时，正文由回调按块消费。`part.size` 直接查询跨度，`part.copy()` 取得独立字节。三个回调返回 `false` 可终止调用，抛出的错误进入原生错误链。
- 在 Worker 的流回调内用 `control.pause()` 暂停输入，再通过 `call.resume()` 恢复。取消可以通过 `call.cancel()` 或提交时的取消令牌发起。关闭 Call 句柄只释放引用。
- 需要保留完整响应时，在接收响应的线程先创建 `HttpCallResponseSlot`，在完成回调中调用 `result.transferResponse(slot)` 移交原生响应。接收线程用 `slot.take()` 取得受管 `HttpResponse`，空槽返回 `null`。槽已占用或结果没有响应时，移交返回 `false`。未移交的资源在回调结束后回收。
- 可将 `xhttp.openBodyStream()` 返回的 Body 设置为请求正文。提交后再通过生产端写入，HTTP/1 使用分块传输。`waitWritable()` 等待生产端可再次尝试，`finish()` 发布 EOF。取消 Call 时，等待输入的原生读取也会结束。

## HTTP Upgrade 后的协议数据

- 检查 `HttpResult.upgraded` 后，可用 `takeTcp()` 或 `takeTls()` 接管已升级的原生流。`hasTcp` 和 `hasTls` 查询所有权是否仍在结果中。每个流只可接管一次，接管后可关闭结果及原 HTTP 客户端，继续使用原连接。
- 直接 Call 的完成回调使用 `result.transferTcp(slot)` 或 `result.transferTls(slot)`。接收线程预先创建 `HttpUpgradeSlot`，收到回调通知后用相应的 `takeTcp()` 或 `takeTls()` 取得独立句柄。同类型槽有待接管的流时，下一次移交返回 `false`。关闭未取空的槽会中止其中的连接。
- `buffered` 报告 HTTP 解析结束时留在原连接中的字节数。`recvAsync(limit)` 能继续读取这些字节，`result()` 保留原生接收数据的引用，`copy()` 显式生成独立的 xlang 字节。TCP 用 `send()`，TLS 用 `sendAsync()`。用 `shutdown()` 发起正常关停，或用 `abort()` 立即中止。`close()` 释放当前句柄。
- TLS 范例中，`withTls` 只在回调期间借用连接。`takeTls()` 首次返回独立持有的流，再次取用返回 `null`。示例复用同级 xhttp-server 范例目录中的本机教学证书，仅限回环练习。

## 查看运行状态

[检查引擎](examples/inspect_http_engine.xl)用 `http.withEngine(visit)` 读取工作线程数、启动状态和统计快照。直接调用的 `call.withWorker(visit)` 和回调中的 `control.withWorker(visit)` 可查看工作线程编号、统计和当前线程是否匹配。它们不会把调用切换到工作线程。所有视图只在传入的同步回调内有效。

[查看响应后再移交](examples/inspect_before_take.xl)演示 `result.withResponse(visit)`。在回调中可读取状态、协议版本、原因和字段。如果在回调期间通过别名取走响应，原视图的 `present` 立即变为假，状态码和字段数返回零，原因和字段值返回 `null`。严禁从不同线程同时移交和借用同一原生结果。

`withTcp(visit)` 和 `withTls(visit)` 查看连接状态和可读字节数。在回调期间，适配层持有传输的短期引用。不存在请求的对象时，访问函数直接返回 `false`。对象存在时返回回调的判断结果。需要跨越回调边界时，应使用对应的 `take` 方法取得所有权。

多次读取同一对象时，可以将访问函数作为已准备好的参数传给循环。下面的写法只在进入 `poll` 前转换一次函数值。[同进程性能对照](bench/borrow_workload.xl)同时测试了每次传入函数名和复用函数值两种写法。

```xl
typedef EngineCheck = func(client.HttpEngineView) as bool

func poll(client.HttpClient http, EngineCheck inspect)
    for i in range(10)
        assert http.withEngine(inspect)
    end
end
```

## 一次请求用完就关闭客户端

[暂停下载](examples/pause_download.xl) 在第一个正文回调中暂停读取，由调用线程继续下载。回调次数受传输分片影响。只核对完整的六字节正文，输出 `resumed 6 abcdef`。

`HttpCall.requestClone()` 返回独立的请求对象。只在后续需要重新检查请求时才复制。完成回调中的控制对象和结果视图仅在回调内使用。调用结束后，副本与取出的正文各自需要关闭。

[回调结束后读取响应](examples/scoped_request.xl) 使用本机回环端口。程序先在回调里提交请求，离开回调后才发送响应。收到 `after scope 204` 表明请求跨过了回调边界。

```xl
import "xhttp-client" as client

func checkReady(client.HttpScopedClient http) as bool
    return http.state == client.XHTTP_CLIENT_RUNNING
end

func checkClients(NetEngine engine, TlsClientContext trust)
    client.HttpClient.scoped(engine, checkReady)
    client.HttpClient.scoped(engine, trust, checkReady)
end
```

传入已启动的引擎。普通版使用 `open` 的默认配置，第二种调用复用 `openTls` 的 TLS 上下文检查。临时客户端没有手动关闭接口。借用只在本次回调内有效。即使保存了引用，离开回调后再访问也会报错，在同一线程开始下一次回调也不会恢复有效。回调返回 `true` 后停止接收新请求，已提交的工作继续排空。返回 `false` 或抛出异常会中止未完成的工作，调用方会收到错误。由调用方持有的 Future、结果和响应仍要分别关闭。

需要跨多次调用复用连接池、修改客户端配置或显式等待关闭时，请使用 `open`、`openTls` 或 `openConfigured`。使用外部解析器时，`withResolver` 在返回前还要等待解析器借用结束。

对照测试位于 [client_workload.xl](bench/client_workload.xl)。`scoped` 和 `scoped-tls` 直接传入具名函数，对应的 `open` 和 `open-tls` 返回客户端对象。各组使用相同的手写 C 基线。捕获变量的回调仍使用闭包，示例中保存 Future 的回调就属于这种情况。

## 使用共享解析器

[两个客户端共用同一解析器](examples/share_resolver.xl)通过 `HttpClient.withResolver(engine, resolver, config, visit)` 访问临时客户端。也可以在 `visit` 前传入 `TlsClientContext`。回调返回 `true` 表示成功。临时客户端提供请求、GET、POST 和自定义方法的同步及 Future 接口。它只在当前回调中有效。请在回调内等待需要的请求完成。

回调正常结束或抛错时，适配层会中止尚未完成的请求，并等客户端停止后再归还解析器。当前引擎的网络工作线程不能执行这个阻塞操作。在回调内请求关闭解析器后，当前借用仍有效，须等回调结束后再调用 `resolver.wait()`。

## 用已有连接继续发送 HTTP/1 请求

[在回环隧道内再次请求](examples/request_over_tunnel.xl)演示如何让连接继续使用 HTTP/1。示例中的服务器知道切换后的协议，普通 WebSocket 等连接不能按这个方式使用。

1. 在完成回调内用 `transferTcp(slot)` 或 `transferTls(slot)` 移交连接。接收方持有 `HttpUpgradeSlot`。
2. 调用 `slot.startTcp` 或 `slot.startTls`，传入请求、`HttpClient.streamDefaults()`、`xhttp.Http1Exchange.defaults()` 和完成回调。指定的传输只有一个接收方能取得。底层创建失败时，原传输仍在槽中。创建成功后可关闭请求。若之后语言句柄创建失败，适配层会取消已启动的调用。
3. 启动过程需要在传输所属工作线程上执行。从普通线程调用时会等待构造结束。同一引擎的其他工作线程不能阻塞等待此操作。完成和进度回调可能早于发起线程收到返回值。
4. 可选的进度回调报告实际读写字节数和请求发送完毕事件。回调内使用 `control.pause()`，在接收线程上用 `call.resume()` 恢复。取消后仍应等待完成回调，`raiseCause()` 可取得失败原因。
5. 完成回调可用 `transferResponse` 移交响应。连接可复用或升级时，可将传输移交回原槽。未移交的响应与传输在回调后回收。接收线程用 `retain()` 保留调用，`close()` 释放对应的引用。

[回环测试](test/stream_call_contract.xl)还演示 TLS、回滚、暂停与恢复、连接复用和取消。底层入口要求槽中已有对应传输。任意外部流的接管、旧 `xhttp.client` 及其依赖迁移仍待处理。

### 重试按需生成的正文

调用 `request.setBody(body)` 后即可提交由 `xhttp.HttpBody.generate` 生成的正文。[回环测试](test/generated_retry.xl)使用相同的 PUT 地址、二进制数据和一次重试额度。面对 503，可重放的来源由新读取器从零开始重新生成，单次来源直接交还第一次响应。来源回调可能在工作线程上执行，不要捕获线程专属句柄。使用 `HttpBodyRead.offset` 计算当前位置，可参考[独立读取范例](../xhttp/examples/replay_body_slices.xl)。
