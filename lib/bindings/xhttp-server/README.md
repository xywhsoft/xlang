# xhttp-server

`import "xhttp-server" as server` 将原生 HTTP/1.1 服务器绑定到已启动的 `NetEngine`。包依赖同版本的 `xhttp`。

```powershell
xl run lib/bindings/xhttp-server/examples/serve_over_loopback.xl
```

示例在本机回环地址绑定动态端口，从客户端发送请求，预期输出 `200 hello`。

## 启动与等待

- `HttpServer.start(engine, address, config, request, shutdown)` 启动一个明文端点。由 `HttpServer.defaults()` 取得原生 HTTP 配置和毫秒超时。`localPort()` 查询实际绑定端口，`stats()` 取得原生统计快照。
- `request` 在连接 Worker 执行。回调参数在回调结束时失效。`reply` 提交固定正文，缓冲请求的 `body()` 返回独立字节。请求处理抛出错误时，绑定会中止连接。
- 接收方预先创建 `HttpRequestSlot`，处理器用 `request.retainInto(slot)` 放入一个原生请求引用。接收方用 `slot.take()` 取得 `xhttp.HttpServerRequest`，可以在服务器关闭后查询请求。空槽返回 `null`，已占用的槽保留现有请求。
- 关停时先 `drain()` 排空或 `abort()` 中止，再等待 `waitAsync()`，最后释放服务器和引擎。取消其中一个等待只影响该等待。`close()` 释放当前句柄；`retain()` 增加一份独立原生引用。

TLS、多端点、流式请求事件、`HttpReply` 提交、Upgrade、服务端 Future 响应和原生路由接入继续推进。
