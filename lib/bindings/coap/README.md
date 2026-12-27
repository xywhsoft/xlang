# coap 2.0.1

纯 xlang 实现 [RFC 7252](https://www.rfc-editor.org/rfc/rfc7252.html) 的 UDP 单播消息编解码和单次请求。支持 GET、POST、PUT、DELETE，二进制正文、令牌、重复选项、确认和延迟应答。应用无需安装 Python。

在包目录运行 `xl run examples/temperature.xl`，默认在本机编码请求并重放响应，打印十六进制请求、`2.05 Content` 和 `25.5`。若本机已有提供 `/sensors/temp` 的服务，可运行 `xl run examples/temperature.xl -- 127.0.0.1 5683` 读取响应码和十六进制正文。

## 查询和更新

```xl
import coap

auto target = NetAddress.loopback(4, 5683)
auto put = coap.request(3, "/sensors/tea", b"26.0", contentFormat=0)
auto changed = coap.exchange(target, put, 10000)
if changed.success()
    auto get = coap.request(1, "/sensors/tea?unit=C", accept=0)
    auto reply = coap.exchange(target, get, 10000)
    if reply.success() and reply.uintValue(12) == 0
        println(Buffer(reply.payload).text())
    end
end
```

- `request(method, target, payload=b"", contentFormat=-1, accept=-1, confirmable=true)` 生成随机 16 位编号和 8 字节令牌。方法 1 到 4 依次为 GET、POST、PUT、DELETE。需要传入以斜杠开始的路径，可带查询串。先按分隔符切分再解码百分号转义，保留重复和空路径段。点路径需先在应用中规整。格式编号为 -1 时省略相应选项，0 为文本，42 为二进制。
- `exchange(address, message, timeoutMs=93000, maxRetransmit=4)` 直接使用带端口的 `NetAddress`。`send(host, message, port=5683, timeoutMs=93000, maxRetransmit=4)` 先同步解析一个地址。解析时间在 UDP 期限之外。每次调用独占一个套接字和网络引擎，返回前关闭，资源回收另有 5 秒等待上限。
- 可确认请求首次等待 2 到 3 秒，每次重传后加倍，最多重传 4 次。超时参数限制总交换时间。非确认请求只发送一次。客户端匹配来源、令牌和捎带响应编号，收到空 ACK 后停止重传并等待单独响应。单独的 CON 响应会收到 ACK。
- 4.xx 和 5.xx 也会返回 `Message`。检查 `success()` 和 `code` 决定业务处理方式。超时抛出 `TimeoutError`，对端 RST 或发送失败抛出 `IOError`，不支持的关键响应选项抛出 `ValueError`。超时后对端可能已处理请求，重试非幂等操作前应核实结果。

## 消息和应答

在一次交换中，无法解码的报文会被忽略，继续等待匹配的响应。已匹配的响应若含无法处理的关键选项，会抛出 `ValueError`。调用方可以分别处理响应错误、对端复位和等待超时。

`Message(kind, code, id, token=b"", payload=b"")` 的类型 0 到 3 分别是 CON、NON、ACK、RST。编号范围为 0 到 65535。令牌最多 8 字节。调用 `encode()` 获取原始字节，调用 `decode(bytes)` 读取完整报文。非法版本、截断选项、保留编码和无正文的负载标记会触发 `ValueError`。

`add(number, data)` 和 `addUint(number, value)` 按选项号稳定排序，支持同号多值。`values(number)` 返回原始值数组。`uintValue(number, fallback=-1)` 读取单个无符号整数。可用 `optionCount()`、`optionNumber(i)` 和 `optionData(i)` 逐项读取。常用编号包括路径 11、正文格式 12、查询参数 15 和可接受格式 17。

收到请求后，可用 `reply(incoming, code, payload=b"", contentFormat=-1)` 生成带原令牌的捎带响应或非确认响应。见 [单请求服务端](test/server.xl)。应用负责资源路由、检查关键请求选项、去重和访问控制。

单报文最多 65507 字节和 1024 个选项，实际网络传输还受路径 MTU 限制。当前只支持可信环境中的明文单播，不支持 DTLS、分块传输、Observe 订阅、多播、代理和长期服务端会话。`dtlsPort()` 仅返回端口号。

## 旧接口和复验

保留 `buildHeader`、`get`、`put`、`response`、`getType`、`getCode`、`getMsgId`、`typeName`、`codeName`、`validPath`、`defaultPort` 和 `dtlsPort`。旧版请求函数仍把参数当作字面路径并跳过空段。修正了多段路径的选项增量和长选项的长度编码，拒绝非法头部参数和畸形十六进制文本。

仓库根目录运行 `python -B tools/check_coap_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild`。需要 Python 3.11 或更新版本，以及 IPv4 和 IPv6 回环接口。复验脚本在仓库外校验并加载 [aiocoap 0.4.18](https://pypi.org/project/aiocoap/0.4.18/)，双向验证客户端和服务端报文。独立 IPv6 对端检查重传、空 ACK、延迟应答和错误处理。Windows x64 为本轮验收平台，Linux 待验证。
