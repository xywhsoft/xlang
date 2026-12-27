# upnp 2.0.0

访问已知地址上的 UPnP 设备，读取设备和服务描述，按声明的参数顺序调用 SOAP 动作。依赖 xlang 标准库和 `xml.etree` 1.0.0。仅在已授权的受信任网络使用，当前传输为明文 HTTP。

## 用例

在包目录用 `xl run examples/name.xl -- 127.0.0.1 8000 /desc/device.xml` 读取名称。参数为设备 IP、HTTP 端口和描述文档路径，需替换为自己的设备端点。

```xl
import upnp

auto client = upnp.Client("127.0.0.1",8000)
try
    auto device = client.describe("/desc/device.xml")
    auto power = device.service("urn:upnp-org:serviceId:SwitchPower.1")
    array<string> inputs = []
    auto result = client.invoke(power,"GetStatus",inputs)
    if result.errorCode == 0
        println(result.value("ResultStatus"))
    else
        println(result.errorDescription)
    end
finally
    client.close()
end
```

- `Client(ip, port, timeoutMs=15000)` 固定连接目标，每次 HTTP 请求单独计时。只解析同源 HTTP 路径，拒绝跨来源地址和重定向。调用结束后显式 `close()`。
- `describe(path)` 返回设备的名称、类型、UDN 和包含嵌入式设备服务的 `services`。用 `service(id, deviceId="")` 选择服务，有同名服务时指定所属设备 UDN。支持相对路径、同源绝对地址、URLBase 和父目录。
- `actions(service, refresh=false)` 返回服务描述文档（SCPD）中声明的动作名及有序输入、输出名。客户端只缓存最近一份 SCPD，返回给调用方的是副本。设备更新后用 `actions(service,true)` 刷新。
- `invoke(service, name, inputs)` 按 SCPD 检查动作和参数个数，输入使用有序字符串数组。每次实际发送动作，收不到应答时不自动重试。通信失败时设备可能已执行，先核对设备状态。HTTP 500 携带合法 SOAP Fault 时返回 `errorCode` 和 `errorDescription`，成功时按输出名用 `value(name)` 读取。
- `parseDevice(xmlText, authority, path)`、`parseActions(xmlText)` 用于离线解析。XML 输入最多 1 MiB、32 层，不接受 DTD 和实体声明。只处理文本参数，未按状态变量表转换数据类型或校验取值范围。
- 保留 1.x 的 SSDP 地址、端口、类型、报文构造和首部读取接口。`parseHeader` 按字段名匹配，忽略大小写，重复字段返回空字符串。构造函数只返回文本，不主动发送组播。

## 复查与边界

在仓库根目录用 Windows x64、Python 3.12+、现有 xl 与配套的 xml.etree 执行

```powershell
python -B tools/check_upnp_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild
```

测试器用 Python HTTPServer 和 ElementTree 实现回环虚拟灯具。核对分块 SCPD、命名空间、缓存刷新、开关状态读回、含中文与 XML 特殊字符的参数、错误 402、响应名不符、失去应答和重定向。脚本记录依赖源码哈希。未向真实设备发送动作。事件订阅、IPv6 实机、其他操作系统和不同厂商的兼容性待验证或开发。协议见 [UPnP Device Architecture 1.1](https://upnp.org/specs/arch/UPnP-arch-DeviceArchitecture-v1.1.pdf)。
