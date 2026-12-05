# xhttp-client

使用 `import "xhttp-client" as client`。包复用 XRT 的 HTTP/1 客户端、xlang 的 `NetEngine`、`xhttp.HttpRequest` 和 `xhttp.HttpResponse`。高层客户端支持 TCP、HTTPS、代理、重定向、重试、连接池、Future、Cookie、响应解压和缓存。

## 本机练习

```powershell
xl run lib/bindings/xhttp-client/examples/get_over_loopback.xl
xl run lib/bindings/xhttp-client/examples/cancel_pending_request.xl
xl run lib/bindings/xhttp-client/examples/reuse_cached_response.xl
xl run lib/bindings/xhttp-client/examples/retry_get_over_loopback.xl
```

第一个示例从回环服务读取状态和正文，输出 `200 hello`。第二个在服务端尚未发送响应时取消请求，输出 `request cancelled`。第三个给客户端配置缓存，关闭回环服务后再读取同一 URL，输出 `200 cached`。第四个让客户端在收到一次 503 后重试 GET，输出 `200 ready 1`。

## 请求和关闭

- `doAsync` 和 `doSync` 接收已有请求。上游在提交过程中冻结请求，成功后可独立关闭原请求。`getAsync`、`postAsync`、`sendBytesAsync` 及其同步版本直接使用对应的原生入口。
- `HttpFuture.waitFor` 的超时单位是毫秒。返回 `XWAIT_TIMEOUT` 后仍可等待或取消。成功后 `result()` 增加一份原生结果引用，关闭 Future 后结果仍有效。`raiseCause()` 抛出 Future 保存的失败链。
- `HttpResult.takeResponse()` 移交独立的响应所有权。多个结果引用共享同一个移交位置，重复取得返回 `null`。正常响应可在结果和客户端关闭后读取。
- `drain` 停止接收新调用，并让活动调用完成。`abort` 停止接收并取消活动调用。`waitAsync` 等待客户端完成排空，取消这个等待只影响等待者。完整顺序是排空或中止、等待、关闭客户端句柄，最后关闭引擎。

## 当前绑定范围

`HttpClientConfig` 和 `HttpCallOptions` 从原生默认值初始化。客户端在构造成功后持有运行中 Engine 的生命周期引用。语言层遵循现有受管句柄的调用线程约束。

- HTTPS 默认验证系统信任链和 URL 主机名。用 `openTls(engine, context)` 提供自己的 `TlsClientContext`，或用 `openConfigured` 同时设置 TLS、代理和 HTTP 策略。HTTP/1 使用 `http/1.1` ALPN 及自己的会话票据缓存，通过 `resumeStats()` 观察统计，通过 `clearResume()` 清空票据。
- 在 `openConfigured` 传入 `NetProxy` 可设默认代理。用 `HttpCallOptions.ProxyMode` 和 `doAsync` 或 `doSync` 的代理重载选择单次路由。`proxyInfo()` 返回代理地址、类型和认证方式。
- 用 `xhttp-policy.CookieJar` 和 `xhttp-policy.Cache` 管理客户端的状态。`cookieJar()` 和 `cache()` 返回带独立引用的句柄。配置版 `doAsync`、`doSync` 接收 Cookie 和缓存分区键。`HttpCallOptions.Decompress` 可保留压缩原文，`HttpResult.info().Cache` 报告本次缓存结果。
- `HttpClientConfig.Retry.MaxRetries` 为零时默认关闭重试。`HttpCallOptions.Retry.Mode` 可继承、启用或关闭单次调用的重试，显式启用时会为零额度使用上游默认值。退避以毫秒计，`Retry-After` 按 HTTP 字段语义解析并换算为毫秒。等待计入请求总超时。`HttpResult.info().Retries` 报告实际启动的额外尝试次数。
- 原生策略要求请求方法幂等且正文可重放。调用方确认业务允许重复副作用后，可以用 `XHTTP_RETRY_UNSAFE` 单次授权非幂等方法，正文仍须可重放。额度耗尽后，最后的 HTTP 响应仍按正常结果交付。

底层流接管、直接 Call 事件、共享 Resolver、Upgrade 后的传输移交和 SSE 仍需语言绑定及验收。旧 `xhttp.client` 及依赖它的包待完整迁移后同步退役。
