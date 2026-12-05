# xhttp-client

使用 `import "xhttp-client" as client`。包复用 XRT 的 HTTP/1 客户端、xlang 的 `NetEngine`、`xhttp.HttpRequest` 和 `xhttp.HttpResponse`。选入的上游模块包括 TCP 流、客户端调度、重定向、连接池、Future 和便利请求函数。

## 本机练习

```powershell
xl run lib/bindings/xhttp-client/examples/get_over_loopback.xl
xl run lib/bindings/xhttp-client/examples/cancel_pending_request.xl
```

第一个示例从系统分配的回环端口读取状态和正文，输出 `200 hello`。第二个在服务端尚未发送响应时取消请求，输出 `request cancelled`。两个示例都在结束时关闭网络资源。

## 请求和关闭

- `doAsync` 和 `doSync` 接收已有请求。上游在提交过程中冻结请求，成功后可独立关闭原请求。`getAsync`、`postAsync`、`sendBytesAsync` 及其同步版本直接使用对应的原生入口。
- `HttpFuture.waitFor` 的超时单位是毫秒。返回 `XWAIT_TIMEOUT` 后仍可等待或取消。成功后 `result()` 增加一份原生结果引用，关闭 Future 后结果仍有效。`raiseCause()` 抛出 Future 保存的失败链。
- `HttpResult.takeResponse()` 移交独立的响应所有权。多个结果引用共享同一个移交位置，重复取得返回 `null`。正常响应可在结果和客户端关闭后读取。
- `drain` 停止接收新调用，并让活动调用完成。`abort` 停止接收并取消活动调用。`waitAsync` 等待客户端完成排空，取消这个等待只影响等待者。完整顺序是排空或中止、等待、关闭客户端句柄，最后关闭引擎。

## 当前绑定范围

`HttpClientConfig` 和 `HttpCallOptions` 从原生默认值初始化，投影已公开的流式写出、交换限制、超时、连接池、请求目标、响应容量和重定向字段。原生代码继续校验限制，构造成功后持有运行中 Engine 的生命周期引用。语言层遵循现有受管句柄的调用线程约束。

底层流接管、直接 Call 事件、共享 Resolver、Upgrade 后的传输移交、HTTPS、代理、TLS 恢复、重试、Cookie、解压、缓存和 SSE 仍需语言绑定及验收。旧 `xhttp.client` 及依赖它的包待完整迁移后同步退役。
