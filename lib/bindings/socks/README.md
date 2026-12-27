# socks 2.0.0

用 xlang 标准库的 `NetProxy` 和 `TcpStream.dialProxy` 建立 [SOCKS5 CONNECT](https://www.rfc-editor.org/rfc/rfc1928.html#section-4) 连接。只连接已获授权的代理和业务端点。SOCKS5 连接本身不提供应用数据加密。

## 使用

```xl
import socks

auto proxy = NetProxy(NetProxyType.socks5,"127.0.0.1",1080)
auto link = socks.Connection(proxy,"localhost",7000)
try
    link.send(b"ping")
    assert link.readExact(4) == b"ping"
finally
    link.close()
end
```

上例假设本机已配置可访问自有 TCP 回显服务的代理。包内 [echo.xl](examples/echo.xl) 使用验证器提供的带问候和长度前缀的回环服务，运行参数依次是代理端口、服务端口。

- `Connection(proxy, host, port, timeoutMs=15000)` 独占一个网络引擎和解析器。必须传入 SOCKS5 类型的 NetProxy。拒绝连接、方法不匹配或握手提前结束时可捕获 `NetworkError`，超时可捕获 `TimeoutError`。握手失败后不会直连目标。
- `send(bytes)` 分段发送并等待发送队列排空。`readExact(count)` 收满指定字节后返回，单次上限 16 MiB，遇到提前结束的字节流抛错。每次收发共享该次操作的超时预算，I/O 失败后关闭连接。按顺序调用，可重复 `close()`。
- 已有网络引擎时使用 `dial(engine, resolver, proxy, host, port, timeoutMs=15000)` 获得原生 TcpStream。由调用方负责流、解析器和引擎的生命周期。
- 旧版十六进制帧函数 `greeting`、`parseChoice`、`connectIpv4`、`connectDomain`、`parseReply` 仍可使用，另有 `connectIpv6`。方法列表支持 1 至 30 项整数数组或 bytes。应答解析需要一个完整帧，支持最长 255 字节域名和 IPv6，错误帧抛出 `ValueError`。实际连接的协商交给标准库。

## 复查

在 Windows x64 仓库根目录用 Python 3.12+ 和已有 xl 执行

```powershell
python -B tools/check_socks_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild
```

脚本只监听回环端口。测试对端只转发到本次创建的固定回显服务，分别检查 IPv4、域名、拆分应答、与应答合并到达的应用数据、64 KiB 二进制回显和三种协商失败。未连接外部代理，IPv6 目前只测了帧。独立代理实现、不同认证配置、其他平台仍待验证。本包未实现 BIND 和 UDP ASSOCIATE。
