# enet 2.0.0

在 Windows x64 上用 [ENet 1.3.18](https://github.com/lsalzman/enet/tree/v1.3.18) 建立 IPv4 UDP 连接，按通道发送可靠、有序或不排序的二进制消息。包内原生库静态链接 ENet 并附带上游 LICENSE。无需另装 ENet。每个主机只在一个线程中使用。

## 运行

在仓库根目录执行 `python -B tools/check_enet_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild`。首次构建需要 GCC、Python 和网络。脚本校验上游源码摘要，在仓库外生成并解包候选包。将 `XLANG_PACKAGE_PATH` 指向输出中 `unpacked/extlibs` 的绝对路径，在包目录运行 `xl run examples/echo.xl`，可看到 `ENet echo OK`。该示例同时驱动本机客户端和服务端，使用系统分配的端口。

## 事件循环

以下客户端连接已启动的本机回显服务。服务端同样创建 `Host`，指定监听端口，通过收到的 `event.peer` 发送响应。

```xl
import enet

auto client = enet.Host()
try
    auto peer = client.connect("127.0.0.1", 7777, 2, 42)
    uint64 deadline = time.monotonic() + uint64(10000)
    while time.monotonic() < deadline
        auto event = client.service(50)
        if event == null then continue end
        if event.kind == 1 then peer.send(1, b"tea\0shop") end
        if event.kind == 3
            println(Buffer(event.payload).hex())
            peer.disconnect()
        end
        if event.kind == 2 then break end
    end
finally
    client.close()
end
```

- `Host(bindIp="127.0.0.1", port=0, maxPeers=32, channels=2, maxPacketBytes=4194304, maxQueuedBytes=16777216, compression=false, checksum=false)` 立即绑定本机 IPv4 地址。默认只使用回环接口。跨机时须选择合适的本机地址。端口 0 由系统分配，用 `port()` 查询。最多 4095 个对端、255 条通道。
- `connect(host, port, channels=1, data=0)` 返回正在连接的 `Peer`。域名同步解析为 IPv4。握手后对端能从连接事件读取 32 位无符号 data。发送前等候连接事件，使用 `channels()` 查询双方协商的通道数。
- `service(timeoutMs=0)` 处理收包、发包、确认、重传和超时。无事件时返回 null。两端都要持续调用，即使当前没有待发送的业务消息。等待参数只控制单次调用。需要整体截止时间时，使用单调时钟。调用 `flush()` 可尽快发出排队的消息。
- `Event.kind` 为 1、2、3 时依次表示连接、断开、接收。通过 `eventName(kind)` 获取名称。事件包含 `peer`、`data`、`channel`、`flags` 和 `payload`。接收正文是独立的 bytes，允许空包和嵌入零字节。后续轮询或关闭主机不会覆盖已收到的正文。

## 发送、断开和资源管理

`peer.send(channel, data, flags=1)` 复制并排队一条消息，通道从 0 开始。`host.broadcast(channel, data, flags=1)` 向所有已连接对端排队，返回接收方数量。广播会先检查每个对端的通道，避免通道不匹配时发生部分投递。成功排队后仍需继续轮询。

| flags | 语义 |
| --- | --- |
| 1 或 `flagReliable()` | 可靠有序，超出 MTU 时自动分片并重组 |
| 0 | 按序、不重传的常规更新。大包会按上游规则改为可靠分片 |
| 2 或 `flagUnsequenced()` | 不排序、不重传。拒绝需要分片的大包 |
| 8 或 `flagUnreliableFragment()` | 允许不可靠分片，任意分片丢失都可能导致整条消息丢失 |

- `peer.id()` 只在所属主机内标识一次连接。断开后同一槽位的新连接会得到新编号。原对象保留远端 `ip()` 和 `port()`，`connected()` 返回 false，再发送会报错。
- `ping()` 请求探测，`roundTripTimeMs()` 读取 ENet 的往返时间估计。用 `setTimeout(limit, minimumMs, maximumMs)` 配置 ENet 重传超时判定，limit 是上游超时倍率阈值。
- `disconnect(data=0, drain=true)` 默认等排队消息处理完再请求断开，继续轮询直到断开事件。传入 false 可丢弃待发消息并发起断开。`disconnectNow(data=0)` 立即断开且本地不再等候事件。`reset()` 在本地丢弃连接，不通知对端。`Host.close()` 可重复调用，会释放套接字和队列。
- `snapshot()` 返回连接数、收发数据报数量与字节数、仍由 ENet 持有的发送包数与正文总字节。广播共享同一份正文。上游累计收发统计为 32 位计数，可能回绕。单包最大配置为 32 MiB，队列还限制最多 65536 个待释放包。
- 参数越界、非法通道和超大包抛出 `ValueError`。绑定、解析或网络操作失败抛出 `IOError`。关闭后访问、失效连接或队列已满抛出 `RuntimeError`。队列满时先轮询释放空间，再决定是否重试。

启用范围编码压缩或 CRC32 时，通信双方应使用相同配置。含零长度数据段的报文跳过压缩以兼容上游范围编码器。CRC32 不提供身份认证或保密性。当前限可信网络、IPv4、显式轮询。Linux、跨机长时间负载和更复杂的丢包情形待验证。

## 兼容和验收

保留 1.0 的 15 个函数。原有模块级 `header`、`connect`、`disconnect`、`ping`、`sendReliable`、`sendUnreliable` 与 `getCommand` 用于十六进制样例，原有 `connect` 始终生成同一段示例数据。真实连接请使用 `Host.connect`。旧版命令表、事件名、标志、默认端口 7777、协议版本和通道检查保持可用。`flagNoAllocate()` 仅供查询，实际发送始终复制数据，拒绝该标志。

验收脚本还编译独立的 [C 对端](../../../tools/fixtures/enet_peer.c)，通过只绑定回环地址的中继丢弃首条指定数据报，核对重传、128 KiB 二进制消息分片往返、128 条有序消息和断开数据。包内测试另覆盖单槽位重连、队列上限、广播、压缩、空包与无响应对端。
