# coap 2.2.0

纯 xlang 实现 [RFC 7252](https://www.rfc-editor.org/rfc/rfc7252.html) 的 UDP 单播消息编解码、请求应答、[RFC 7959 Block1](https://www.rfc-editor.org/rfc/rfc7959.html#section-2.5) 分块上传和 [Block2](https://www.rfc-editor.org/rfc/rfc7959.html#section-2.4) 分块下载。支持 GET、POST、PUT、DELETE，二进制正文、令牌、重复选项、确认和延迟应答。应用无需安装 Python。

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

## 分块读取大响应

[下载范例](examples/download.xl)无参数时在本机演示分块应答。有参数时，按主机名、端口、路径、可选的输出路径下载。使用前先启动自己的 CoAP 服务并确认资源路径。

```powershell
xl run examples/download.xl -- 127.0.0.1 5683 /archive result.bin
```

```xl
import coap

auto endpoint = NetAddress.loopback(4, 5683)
auto data = coap.download(endpoint, "/archive?rev=1", accept=42, blockSize=512, maxBytes=1048576)
if data.success()
    println(data.blocks)
    println(data.payload.length)
end
```

- `download(address, target, accept=-1, blockSize=1024, maxBytes=16777216, timeoutMs=93000, maxRetransmit=4)` 发送可确认 GET。每块使用不同编号和令牌，重传时复用该次请求的原始字节。所有块共用一个 UDP 端口和总超时，每次请求各自计算重传次数。
- `blockSize` 可取 16、32、64、128、256、512 或 1024。服务器可在首个响应中减小块大小。按收到的字节数执行上限，按 Block2 的 M 位决定是否继续，[Size2](https://www.rfc-editor.org/rfc/rfc7959.html#section-4) 只提供估计值。完整正文放在内存里，`maxBytes` 可设为 0 到 64 MiB。每次下载最多 65536 块，避免复用消息编号。超限抛出 `ValueError`。
- 返回 `BlockResult`，包含 `code`、`contentFormat`、`etag`、`payload`、`blocks`、`blockSize` 和 `success()`。未指定格式返回 -1，无 ETag 返回空字节串。普通单报文响应的块大小为 0。若后续请求得到不分块的 4.xx 或 5.xx，返回该错误响应，丢弃已收集的内容。旧 `exchange` 和 `send` 保持单报文语义，遇到 Block2 仍报错。
- 错序、缺块、非末块长度不足、块大小突变、响应码或格式变化、ETag 变化或消失都会中止拼接。资源可能变化时，服务器应提供稳定的 ETag。所有块都不提供 ETag 时无法验证版本一致性。
- 服务端可用 `blockReply(incoming, body, contentFormat=-1, etag=b"", maxBlockSize=1024)` 从同一份资源快照生成响应，处理 GET、块大小协商、偏移换算和结束标志。ETag 最长 8 字节。请求起点越界时返回 4.00。见[分块服务端](test/blockserver.xl)。服务端仍由调用方负责维护快照和路由。

## 上传文件

[文件上传范例](examples/put_file.xl)无参数时只在本地编码和解码一份示例。若已有接受 PUT 的本地测试资源，可用 `xl run examples/put_file.xl -- 127.0.0.1 5683 /archive sample.bin` 将文件写入这个资源。该操作可能覆盖已有内容。

```xl
import coap

auto server = NetAddress.loopback(4, 5683)
auto data = file.readBytes("sample.bin")
auto response = coap.upload(server, 3, "/archive", data, 42, blockSize=512)
if not response.success() then throw IOError coap.codeName(response.code) end
```

- `upload(address, method, target, payload, contentFormat=-1, accept=-1, blockSize=1024, timeoutMs=93000, maxRetransmit=4)` 支持 POST（2）和 PUT（3）。传入内存中的 bytes，返回最终的 `Message`。正文不超过一块时发送普通请求，空正文也适用。
- 较大的正文按 16 到 1024 字节之间的 2 次幂切分。整次传输使用同一 UDP 端口、截止时间及 [Request-Tag](https://www.rfc-editor.org/rfc/rfc9175.html#section-3)，每块独立使用消息编号和令牌。对端确认后可要求缩小块，下一块按已确认的总字节数重新编号。单次上传最多 65,536 个报文编号，块编号不超过 20 位。协商后空间不足也会报错。
- 支持服务端收齐再处理的模式。要求中间块回复 2.31 Continue，末块回复最终成功状态，成功确认均需带正确的 Block1 选项。不能组合分块上传和分块响应，也不支持对每个片段分别提交的服务器。4.xx、5.xx 响应直接返回给调用方，包括 4.13。超时或应答错误不能证明服务器没有写入，请核实资源状态后再决定是否重试。
- [互操作测试](test/resource.xl)向 aiocoap 发送 70,013 字节 PUT 及刚好两块的 POST。另用[独立 IPv6 对端](test/upload.xl)核对块编号缩放、延迟应答、重复包、异常选项、拒绝及超时后的下一次请求。

## 接收上传

[分块接收范例](test/receiver.xl)由复验程序启动，接收 aiocoap 发来的 4,097 字节并逐字节核对。每个上传操作使用一个 `UploadReceiver(peer, maxBytes=16777216, maxBlockSize=1024)`，按顺序处理来自同一地址和端口的消息。

1. 检查请求方法、路由、访问权限和关键选项。将请求交给 `accept(sender, incoming)`。如果返回 Message，把它发回对端。2.31 表示已接收当前块并等待下一块。4.00 表示长度错误，4.02 表示选项不支持或格式错误，4.08 表示与预期块不匹配，4.13 表示超限。未接收的块不改变已收正文。
2. 当返回 null 时，`complete()` 为 true，`payload()` 可读取完整正文。应用执行一次实际写入，根据结果调用 `finish(code=68, payload=b"", contentFormat=-1)` 获取最终成功或错误应答，并把它发回对端。读取中可用 `received()` 获取已存字节数。接收器按实际长度检查容量，不按对端的 Size1 估值预分配内存。
3. 最近一块的完全相同重传会重放已生成的应答。其他块的重传和过期会话由应用处理。该对象不管理多客户端路由、过期时间或并发。应用需按对端、资源和 Request-Tag 区分操作，并及时释放已放弃的传输。
4. 可接收普通 POST、PUT 或按序的 Block1。首次应答可缩小后续块，之后按字节偏移检查连续性。除 Block1 和 Size1 外，要求同一次上传请求的选项编码保持一致。单次最多 65,536 块，maxBytes 可设为 0 到 64 MiB。见[接收异常和重传测试](test/assembly.xl)。

## 消息和应答

在一次交换中，无法解码的报文会被忽略，继续等待匹配的响应。已匹配的响应若含无法处理的关键选项，会抛出 `ValueError`。调用方可以分别处理响应错误、对端复位和等待超时。

`Message(kind, code, id, token=b"", payload=b"")` 的类型 0 到 3 分别是 CON、NON、ACK、RST。编号范围为 0 到 65535。令牌最多 8 字节。调用 `encode()` 获取原始字节，调用 `decode(bytes)` 读取完整报文。非法版本、截断选项、保留编码和无正文的负载标记会触发 `ValueError`。

`add(number, data)` 和 `addUint(number, value)` 按选项号稳定排序，支持同号多值。`values(number)` 返回原始值数组。`uintValue(number, fallback=-1)` 读取单个无符号整数。可用 `optionCount()`、`optionNumber(i)` 和 `optionData(i)` 逐项读取。常用编号包括路径 11、正文格式 12、查询参数 15 和可接受格式 17。

收到请求后，可用 `reply(incoming, code, payload=b"", contentFormat=-1)` 生成带原令牌的捎带响应或非确认响应。见 [单请求服务端](test/server.xl)。应用负责资源路由、检查关键请求选项、去重和访问控制。

单报文最多 65507 字节和 1024 个选项，实际网络传输还受路径 MTU 限制。当前只支持可信环境中的明文单播，不支持 DTLS、Observe 订阅、多播、代理和长期服务端会话。`dtlsPort()` 仅返回端口号。

## 旧接口和复验

保留 `buildHeader`、`get`、`put`、`response`、`getType`、`getCode`、`getMsgId`、`typeName`、`codeName`、`validPath`、`defaultPort` 和 `dtlsPort`。旧版请求函数仍把参数当作字面路径并跳过空段。修正了多段路径的选项增量和长选项的长度编码，拒绝非法头部参数和畸形十六进制文本。

仓库根目录运行 `python -B tools/check_coap_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild`。需要 Python 3.11 或更新版本，以及 IPv4 和 IPv6 回环接口。复验脚本在仓库外校验并加载 [aiocoap 0.4.18](https://pypi.org/project/aiocoap/0.4.18/)，双向验证客户端和服务端报文。分块测试与 aiocoap 双向传输 70,013 字节，也由 aiocoap 从 xlang 读取 4,097 字节并逐字节比较。独立 IPv6 对端检查重传、空 ACK、延迟应答、选项错误、资源版本变化和超时恢复。Windows x64 为本轮验收平台，Linux 待验证。
