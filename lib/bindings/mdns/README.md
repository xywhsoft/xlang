# mdns 2.0.0

在指定 IPv4 接口上解析已知的 `.local` 主机或 DNS-SD 服务实例。包内只有 xlang 源码。需要平台和网卡支持 IPv4 组播。

## 解析服务

已知实例名、服务类型和本机接口地址时，可运行包内的 `xl run examples/resolve.xl -- "工作台" _http._tcp.local 192.168.1.10`。将参数替换成受信任网络上自己的服务和本机网卡地址。

```xl
import mdns

auto service = mdns.resolveService("工作台","_http._tcp.local","192.168.1.10")
println(service.host)
for ip in service.addresses
    println(ip + ":" + string(service.port))
end
for entry in service.txt
    println(codec.hexEncode(entry))
end
```

- `resolveService(instance, service, interfaceIp, timeoutMs=5000)` 分别查询 SRV、TXT 和目标主机 A 记录，返回 `Service`。实例名作为单个标签写入，可包含空格和点。服务类型使用 `_服务名._tcp.local` 或 `_服务名._udp.local`。仅支持一条有效 SRV 和一条 TXT，TXT 的各项保留为 bytes，允许二进制内容。
- `resolveIPv4(host, interfaceIp, timeoutMs=5000)` 返回应答中匹配主机的 IPv4 字符串数组。省略或保留末尾的根点均可。
- 使用指定的本机 IPv4 地址和 UDP 临时端口，发往 224.0.0.251 的 5353 端口，等待单播应答。每个问题最多发送 3 次，间隔一秒。整次解析共享 1 到 60000 毫秒的超时预算，无有效结果时抛出 `TimeoutError`。无常驻监听或跨调用缓存。
- 采用 [RFC 6762 的单次查询方式](https://www.rfc-editor.org/rfc/rfc6762.html#section-5.1)和 [DNS-SD 实例解析](https://www.rfc-editor.org/rfc/rfc6763.html#section-5)。只接受源端口 5353、事务号及问题匹配的单播答复。mDNS 无身份认证，解析出的端点仍需业务协议验证。

## 报文接口

`query(name, qtype=12, id=0)` 返回完整二进制问题。`answers(request, response)` 校验应答，返回 Answer 数组。只提取匹配当前问题的 IN 类且 TTL 非零的答案。A 的值在 `address`，PTR 和 SRV 在 `target`，SRV 另有 `priority`、`weight`、`port`，TXT 在 `items`。原始 RDATA 位于 `data`，其中压缩指针相对整包。限制 9000 字节、256 条记录和每个名称 64 次向前文跳转。畸形包抛出 `ValueError`，在线查询时会忽略并继续等待。

保留 1.x 的 `buildQuery` 长度返回值、类型和地址常量、`validName` 及不含根标签的字符串接口 `encodeName`、`decodeName`。文本标签按 UTF-8 字节计长，最多 63 字节，含根的完整线格式名称最多 255 字节。点分文本接口不处理转义点。

## 复查

Windows x64、CPython 3.12、已有 xl。在仓库根目录执行

```powershell
python -B tools/check_mdns_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器在外部目录校验并解包 Zeroconf 0.148.0 与 ifaddr 0.2.0。仅在 127.0.0.1 上注册带随机后缀的中文服务，核对主机、端口、中文与二进制 TXT、超时和释放。另测 DNS 压缩、问题不匹配、失效记录和畸形数据。当前未实现 IPv6、持续监听、缓存、服务发布和冲突处理。物理局域网、其他操作系统及其他响应器尚待验证。
