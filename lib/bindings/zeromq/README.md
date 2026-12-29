# zeromq 2.1.0

通过 libzmq 4.3.5 在 xlang 中收发二进制单帧和多帧消息。运行包内的 `xl run examples/echo.xl` 可直接试用进程内的请求回复，包含空帧和内嵌零字节。

```xl
import zeromq

auto ctx = zeromq.Context()
auto input = ctx.socket("PULL", timeoutMs = 1000)
auto output = ctx.socket("PUSH")
string address = input.bind("tcp://127.0.0.1:*")
output.connect(address)
if not output.sendMultipart([b"topic", b"a\0b"]) then throw RuntimeError "发送超时" end
auto parts = input.receiveMultipart()
if parts != null then println(parts.length) end
output.close()
input.close()
ctx.close()
```

## 生命周期

- `Context(threads=1)` 的 I/O 线程数范围是 1 到 64。`inproc://` 两端必须使用同一个上下文。每个套接字限一个线程操作。
- `ctx.socket(kind, timeoutMs=2000, maxBytes=67108864, maxParts=4096)` 创建 PAIR、PUB、SUB、REQ、REP、DEALER、ROUTER、PUSH、PULL、XPUB 或 XSUB 套接字。协议名忽略大小写。收发超时按毫秒计，0 表示立即尝试。
- `bind(address)` 返回实际监听地址，支持上例中的自动分配端口。`connect(address)` 启动异步连接。`unbind(address)`、`disconnect(address)` 分别解除监听和连接，使用实际地址。
- `Socket.close()` 可重复调用。默认关闭时丢弃未送出的消息，可调用 `setLinger(ms)` 设置有限的等待时间。`ctx.close()` 释放调用方的引用，存活的套接字仍可工作，最后一个套接字关闭时释放底层上下文。需要中止现有套接字的操作时，先调用 `ctx.shutdown()`，再逐个关闭。对象析构也会关闭资源。

## 收发与超时

- `send(bytes)` 和 `sendMultipart(array<bytes>)` 成功返回 true，等待超时返回 false。空数组非法，允许传入一帧或多帧空字节。发送成功表示本地接受了消息。REQ 和 REP 有严格的收发顺序，REQ 等待超时后可继续接收，若要重发应关闭后重建套接字并考虑对端的重复处理。
- `receiveMultipart()` 返回整条消息的字节数组列表，`receive()` 只接受单帧。超时返回 null，空帧返回 `b""`。若把多帧消息交给 `receive()`，会消耗整条消息并抛出 ValueError。返回数据与套接字的生命周期无关。
- 使用 `readable(timeoutMs=0)`、`writable(timeoutMs=0)` 检查就绪状态。SUB 可用 `subscribe(prefix)`、`unsubscribe(prefix)` 管理二进制前缀，空前缀匹配所有消息。建立订阅前的发布可能丢失，见 `test/sockets.xl` 通过 XPUB 确认订阅的例子。
- DEALER 可在连接前通过 `setRoutingId(bytes)` 指定 1 至 255 字节且首字节非零的标识。ROUTER 开启强制路由，向不存在的对端发送会报错。接收时首帧为对端标识，回复时保留该帧。
- `maxBytes` 约束整条消息的字节总数，`maxParts` 约束帧数。发送前检查，接收超限会读到消息边界再抛出 ValueError。这两个参数限制包装层持有的数据，无法限制底层传输缓冲区。非法状态、端点或原生错误会抛出 RuntimeError。多帧操作中途失败时，套接字会失效，需关闭并重建。

## 同时等待多个套接字

[双队列范例](examples/queues.xl)让两个队列共用一次等待。只有普通队列收到任务时，程序可直接处理它。下面的写法同时监听输入和输出。

```xl
auto ready = zeromq.Socket.poll([input, output], [zeromq.POLLIN, zeromq.POLLOUT], 1000)
if (ready[0] & zeromq.POLLIN) != 0 then
    auto data = input.receive()
end
if (ready[1] & zeromq.POLLOUT) != 0 then
    output.send(b"ok")
end
```

- `Socket.poll(sockets, interests, timeoutMs=0)` 调用一次 `zmq_poll`，所有套接字共用一个毫秒超时，0 表示立即返回。返回列表与输入一一对应，超时全为 0。检查不会读取消息或发送数据。
- `POLLIN` 为 1，`POLLOUT` 为 2，按位或可同时等待可读和可写。只返回请求的方向。就绪状态随时可能改变，收发仍需处理超时。
- 传入 1 到 64 个不同的套接字，每个对应一个掩码。列表长度不符、无效掩码、超限、重复或超时超出 0 到 2147483647 会抛出 `ValueError`。已关闭的套接字或底层调用失败会抛出 `RuntimeError`。等待期间不要从其他线程操作或关闭这些套接字。

## 兼容与构建

`frameLen`、`frameBody` 和 `hasMore` 对无效十六进制输入抛出 `ValueError`，包括缺少半个字节的输入。空正文需提供完整帧头。

保留 1.0 的 12 个辅助入口。文本帧函数 `frame`、`multipart`、`frameBody`、`frameLen`、`hasMore` 支持 ZMTP 数据帧的短长度和八字节长长度，中文按 UTF-8 字节计数。后面三项仅检查并解析首帧。传输时直接传入 bytes 即可。名称、端点和模式函数保留原映射，名称表不表示所有传输都已启用。

在仓库根目录使用 CPython 3.12 x64、CMake、GCC/G++ 和 make 运行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check zeromq --fetch`。脚本校验[上游源码](https://github.com/zeromq/libzmq/tree/v4.3.5)和独立 PyZMQ 对端的摘要，在外部目录编译、归档、解包后复查 JIT 与 AOT。重复构建复用同一份上游静态库。验证结束自动清理临时目录，仅保留一份成品 ZIP 和记录。候选包保留 LICENSE 和 AUTHORS，不自动安装。

本轮面向 Windows x64 的 inproc 和 TCP 回环通信。MinGW 构建关闭 IPC，未启用 CURVE、WebSocket 和草案协议。示例仅适合可信环境。Linux、跨机负载和完整的代理模式尚待验证。
