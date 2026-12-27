# ntp 2.0.0

用纯 xlang 发起一次 SNTP 单播查询，读取服务器时间并估算本机与服务器的时钟偏差。支持 IPv4、IPv6 和 NTP v3/v4 基本报文。不会设置系统时钟或启动定时任务。

## 运行示例

在包内运行 `xl run examples/query.xl`，默认用固定应答重放一次查询，依次输出偏差 125000000 和往返延迟 250000000，单位为纳秒。若本机 UDP 8123 上已有可用时间服务器，可运行 `xl run examples/query.xl -- 127.0.0.1 8123` 查询实际值。

```xl
import ntp

try
    auto result = ntp.query("127.0.0.1", 8123, 3000)
    println(result.stratum)
    println(result.offsetNs)
    println(result.delayNs)
    println(result.correctedNs)
catch TimeoutError
    println("时间服务器未在期限内应答")
catch e
    println(string(e))
end
```

## 调用和时间单位

- `query(host, port=123, timeoutMs=3000, version=4)` 同步解析一个地址后发起查询。解析耗时不计入 UDP 超时。如需在应用内控制解析策略，可用 `queryAddress(address, timeoutMs=3000, version=4)` 直接传入带端口的 `NetAddress`。
- 查询的超时范围为 1 到 86400000 毫秒。套接字打开、发送和接收共享一个期限，错误来源、长度不符、截断或原始时间戳不匹配的报文不会重置期限。每次查询独立打开并关闭连接和网络引擎，退出清理还可能等待最多 5 秒。
- `timedRequest(sentNs, version=4)` 生成带发送时间的 48 字节请求。`Sample(packet, sentNs, receivedNs)` 可用来校验自行收发的应答，传入原始 `bytes`、发送及接收时的 Unix 纳秒。发送时间范围为 -2208988800000000000 到 7000000000000000000，禁止编码后为全零的保留时间戳。两次本地读数须按序且间隔最多一天。

| Sample 字段 | 含义 |
| --- | --- |
| `sentNs`、`serverReceivedNs`、`serverSentNs`、`receivedNs` | 客户端发出 T1、服务端收到 T2、服务端发出 T3、客户端收到 T4，均为 Unix 纳秒 |
| `offsetNs` | ((T2 − T1) + (T3 − T4)) / 2，向零取整。正值表示本机落后 |
| `delayNs` | (T4 − T1) − (T3 − T2)。毫秒计时可能造成微小负值，在 1 毫秒内按零处理，超出则拒绝 |
| `correctedNs` | T4 加偏差，估算收到应答时的 Unix 时间 |
| `version`、`leapIndicator`、`stratum` | 应答版本、闰秒标记和服务器层级 |
| `rootDelayNs`、`rootDispersionNs` | 从应答的两个 16.16 定点字段换算出的根往返延迟和根离散度 |

本机 UTC 时钟提供毫秒读数，随机填充发送时刻的亚毫秒部分以区分同一时钟刻度的请求。接收时刻按单调时钟经过的毫秒数推算。结果以纳秒表示，实际准确度受系统时钟分辨率、调度和路径不对称影响。服务器的两个时间戳分别选取距本机最近的纪元，支持跨 2036 年回绕。本机日期与服务器应相差不到约 68 年。

## 失败处理与限制

超时抛出 `TimeoutError`。服务器拒绝请求时抛出包含 Kiss-o'-Death 代码的 `IOError`。遇到 RATE 应降低查询频率。无效参数、错误模式或版本、未同步的服务器、缺失或逆序的时间戳会触发 `ValueError`。本包不会自动重试。只接收未认证的固定长度基本报文，不支持扩展字段、NTS、多源筛选或持续校时。来源和时间戳匹配不能证明服务器身份。

旧版 `buildRequest()` 仍返回发送时间全零的十六进制请求，`parseResponse(hex)` 仍按第零纪元解码固定长度报文并返回原有六个字段，`unixOffset()` 返回 2208988800。实际查询请使用带校验和纪元处理的新接口。

## 复核

仓库根目录运行 `python -B tools/check_ntp_extlib.py --work D:/xlang-dev-materials/core-extlibs --verify-rebuild`。需要可用的 IPv4 与 IPv6 回环接口。脚本在仓库外重建源码包，用独立 Python UDP 对端验证报文、拒绝响应、超时和恢复，并用 512 组独立时间向量核对结果。无需访问公网时间服务。验收平台为 Windows x64，Linux 待实测。

协议参考 [RFC 5905](https://www.rfc-editor.org/rfc/rfc5905.html) 和 [RFC 4330](https://www.rfc-editor.org/rfc/rfc4330.html)。
