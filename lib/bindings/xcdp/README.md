# xcdp

独立的 xlang 源码包。通过内建 HTTP 和 WebSocket 连接专用的本机 Chromium 测试实例。调试端口由测试启动器提供。库不读取日常浏览器配置，不启动或接管进程。

```xlang
import xcdp

auto client = await xcdp.connect(port)
try
    var version = await client.send("Browser.getVersion")
    println(version["product"])
finally
    client.close()
end
```

## 使用约定

- `connect(port, target="", timeoutMs=5000)` 只连接 IPv4 回环地址。默认从同一端口的 `/json/version` 发现浏览器端点，也可传入启动器取得的 `/devtools/browser/...` 路径。连接超时按阶段计算。
- `connectEndpoint(endpoint, timeoutMs=5000)` 接受本机 HTTP 源地址（例如 `http://127.0.0.1:9222`）或完整的 `ws://localhost:端口/devtools/browser/浏览器ID`。只接受字面值 `127.0.0.1` 或 `localhost` 加显式端口，均连接 IPv4 回环。页面级 WebSocket 地址会被拒绝。
- `await client.send(method, params, sessionId, timeoutMs)` 返回 CDP 的 result。扁平会话可使用 `CdpSession(client, sessionId)`。协议错误含方法名、错误码和消息。传输中断后不会自动重发。
- 同一连接由一个调用者驱动。要并发发出命令，依次 `await client.begin(...)` 取得票据，再按任意顺序 `client.finish(ticket)`。会话和命令 ID 共同匹配响应。票据仅交还原连接。`cancel(ticket)` 放弃等待，已送达的操作仍可能生效。
- 操作前先用 `client.watch(method, sessionId)` 或 `session.watch(method)` 登记。异步函数使用 `await client.waitEventAsync(watch, timeoutMs)` 等待下一条事件，或 `await client.pollAsync(timeoutMs)` 处理一条消息。同步调用可用 `waitEvent` 或 `poll`。`watch.take()` 仅取已分发事件。用 `watch.cancel()` 解除订阅。通配方法 `*` 仅覆盖指定会话。
- `finish`、`waitEvent` 和 `poll(timeoutMs)` 在调用者线程分发消息。禁止多个线程同时驱动一个连接。长时间空闲且有事件时应定期 poll。最多 256 条待完成命令，单条入站消息 32 MiB，待分发上限 512 条或 64 MiB，订阅缓存最多 1024 条。超限报告错误。主动调用 `close()` 回收网络引擎，可重复关闭。

使用 `pendingCount()` 与 `subscriptionCount()` 检查未完成的命令与活动订阅。收到会话分离事件时仅回收该会话的命令和订阅。已确定目标关闭时可用 `releaseSession(id)` 主动回收本地状态。订阅容量按未读取事件计数。

需要在命令尚未完成时响应浏览器事件，可用 `session.on(method, asyncCallback)`，回调接收 `CdpEvent`，允许在同一个会话中 `await session.send(...)`。回调执行期间到达的新事件进入队列，等当前回调返回后再调用。回调异常传给驱动分发的调用者。调用返回的订阅的 `cancel()` 解除绑定。注册回调后用 `await client.pollAsync(ms)`、`await client.waitEventAsync(...)` 或 `await session.send(...)` 驱动连接。不能在回调内等待另一个回调完成。

## 验证

配套的 Windows x64 SDK 已内置此包，直接使用 `import xcdp`。在源码仓库执行 `python tools/check_xcdp.py --sdk` 可在不指定源码搜索路径的临时目录验证当前 SDK。

在仓库根目录运行 `python tools/check_xcdp.py --offline`。本地对端验证乱序回应、跨会话隔离、事件、跨 WebSocket 帧拆分 UTF-8、超时、取消、协议错误、迟到响应和断线。超过 32 MiB 的测试消息只发送长度头，验证接收端立即断开并终止待处理命令。去掉 `--offline` 将另行启动临时无头浏览器，在独立上下文中检查导航、标题和截图。可用 `--browser` 指定路径。默认执行 check、JIT 与独立编译验证。测试启动器使用 Python 标准库，运行包只依赖 xlang。

[版本示例](examples/version.xl) 从环境变量 `XCDP_TEST_PORT` 取得端口，仅查询版本并断开。

在具备仓库 Debian 12 验收镜像和 Clang 交叉工具链的 Windows 开发机上，可执行 `python tools/check_xcdp.py --linux-guest build/dap/linux`。脚本为 `linux_x64` 构建并检查协议与网页测试的 ELF，在无外部网卡的虚拟机中启用本地回环并执行协议测试。此模式不启动 Linux 浏览器。
