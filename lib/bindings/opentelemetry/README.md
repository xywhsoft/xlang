# opentelemetry 2.2.0

用纯 xlang 记录跨度、关联日志和指标快照，通过 OTLP/HTTP JSON 发给 OpenTelemetry Collector。应用不需要安装 Go 或原生扩展。在包内运行 `xl run examples/tracing.xl`，无需启动接收端即可查看本地链路和队列。

## 记录和发送

以下程序需要本机 4318 端口的 Collector 开启 OTLP HTTP 接收器，并配置 traces、logs 和 metrics 三条管道。

```xl
import opentelemetry

auto app = opentelemetry.Telemetry("tea-shop", "checkout")
auto span = app.startSpan("POST /orders", "server")
span.attributes().text("http.request.method", "POST").integer("order.id", 42)
span.event("accepted")
app.log("接到订单", context=span.context())
app.gauge("shop.queue.depth", 2.0, "{order}")
span.status("ok")
span.finish()

auto destination = opentelemetry.Exporter()
try
    for signal in ["traces", "logs", "metrics"]
        auto result = app.flush(destination, signal)
        if not result.ok() then println(result.statusCode, result.rejected, result.message) end
    end
finally
    destination.close()
end
```

## 跨服务传递

调用方把 `span.context().traceParent()` 和非空的 `span.context().traceState()` 分别写入 HTTP 的 `traceparent`、`tracestate` 请求头。下游先解析，再把上下文显式传给新跨度。

```xl
import opentelemetry

auto app = opentelemetry.Telemetry("inventory")
auto remote = opentelemetry.parseTraceParent("00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01", "shop=tea")
auto server = app.startSpan("GET /stock", "server", remote)
auto query = app.startSpan("read stock", "client", server.context())
query.finish()
server.finish()
println(app.payload())
```

只接受版本 00、小写十六进制且非全零的链路和跨度 ID。无效输入抛出 ValueError，调用方可按自身策略新建根跨度。只从可信的上游继承采样决定。新 ID 使用 `crypto.randomBytes`。父级的采样位优先于本地根跨度采样比例。即使不采样，仍然可以通过上下文继续传递链路。

## 接口与语义

- `Telemetry(serviceName, scope="xlang", resource=null, sampleRatio=1.0, maxRecords=2048, maxBytes=4194304)` 保存服务名、作用域和资源快照。每种信号各有一份条数和编码后字节数限制，字节上限最高 64 MiB，包含信封。各对象按单线程顺序调用，显式传递上下文，无线程全局活动跨度。
- `startSpan(name, kind="internal", parent=null, startNs=0)` 还支持 server、client、producer 和 consumer。通过 `attributes()`、`event`、`exception`、`link`、`status` 补充内容。异常事件和错误状态分别记录。状态可用 unset、ok、error，已设 ok 不会被后续错误状态覆盖。必须调用 `finish(endNs=0)` 结束，重复结束不会重复入队。队列满时结束失败，先导出已有记录再重试。结束后的排队记录不受旧属性对象修改影响。
- `Attributes()` 提供可串接的 `text`、`integer`、`number`、`flag`、`binary`。同名键替换，最多 128 个不同键。每个跨度最多 128 个事件、128 个链接。数值属性使用有限浮点值，整数保留 64 位精度，二进制按 Base64 传输。
- `log(body, severity=9, context=null, attributes=null, timestampNs=0)` 接受 0 到 24 的严重级别，传入跨度上下文即可关联日志。日志和指标不受根跨度采样比例影响。
- `gauge(name, value, unit="", attributes=null, timestampNs=0)` 记录当前值。`counter(name, value, startNs, ...)` 接收从指定起点累计的非负整数。`histogram(name, bounds, values, startNs, ...)` 接收累计区间内的非负观测数组，上界严格递增，每个观测只计入一个上界闭合的区间，末尾自动添加超出最大上界的桶。后两项的可选参数与 gauge 相同，由调用方维护累计区间和快照。
- 显式时间戳为 Unix 纳秒，默认使用系统 UTC 毫秒时间换算为纳秒。默认跨度的结束时间和事件相对起点按单调时钟计算，实际精度为毫秒。短操作的起止时间可相同。
- `pending(signal)`、`payload(signal)` 和 `clear(signal)` 分别读取条数、查看 JSON 和丢弃待发数据。省略 signal 时操作 traces。不会后台发送，进程退出前由调用方显式导出。

## 分批导出

当接收器限制单次请求大小时，可以同时指定条数和 OTLP JSON 正文的 UTF-8 字节数。[批次范例](examples/batches.xl)默认只预览，传入端口才会向本机接收器发送五条日志。

```xl
import opentelemetry

auto app = opentelemetry.Telemetry("packing")
for i in range(5)
    app.log("包裹 " + string(i))
end
auto batch = app.previewBatch("logs", maxRecords=2, maxBytes=4096)
assert batch.count == 2 and app.pending("logs") == 5
assert batch.byteLength == string.byteLen(batch.payload)
```

- `previewBatch(signal="traces", maxRecords=0, maxBytes=0)` 返回队首连续记录的快照。读取或修改快照都不会影响队列。`count` 为记录数，`payload` 为 JSON 正文，`byteLength` 包含资源与作用域、分隔符和括号，不包含 HTTP 头部。
- `flushBatch(destination, signal="traces", maxRecords=0, maxBytes=0)` 按同样的规则选取记录，至多发送一次。每个限额为 0 时不额外限制该项。限额不能为负，字节上限为 64 MiB。连信封或第一条完整记录都放不下时抛出 `ValueError`，不发请求。原有 `flush` 仍发送该信号的全部待发记录。
- `ExportResult.attempted` 是本次提交的记录数，空队列时为 0。失败时先检查 `retryable()`。可重试响应和网络异常保留队列。部分接收和永久拒收只移除本次提交的前缀，未发送的记录保持原顺序。不同信号各自导出。
- 每次调用按当前队列和参数重新组批。需要重发完全相同的正文时，保持原限额，重试前不向该信号追加记录。已经部分接收的批次不要重发，详见 [OTLP 部分成功处理](https://opentelemetry.io/docs/specs/otlp/)。

## 传输与错误

`Exporter(host="127.0.0.1", port=4318, timeoutMs=5000, tls=null)` 按信号 POST 到 `/v1/traces`、`/v1/logs` 或 `/v1/metrics`。省略 tls 时沿用明文 HTTP，只适用于可信环境。传入 `TlsClientContext` 后使用 HTTPS，以 host 为证书验证名称。连接失败不会降级到明文。响应体上限 4 MiB。使用后调用 `close()`，可以重复关闭。

从 2.1.1 起，TLS 握手使用本次请求的剩余时间。如果 `timeoutMs` 超过 10 秒，握手不再单独受 10 秒上限限制。默认请求预算仍为 5 秒。

以下函数从 DER 格式的根证书文件建立信任库。host 只填写主机名或 IP，不带协议、路径或端口。请确认 [Collector 的 HTTP 接收器已启用 TLS](https://opentelemetry.io/docs/collector/configuration/) 并使用与该主机匹配的证书。

```xl
import opentelemetry

func destination(string host, int port, string caFile) as opentelemetry.Exporter
    auto trust = TrustStore()
    assert trust.add(Certificate.fromDer(file.readBytes(caFile)))
    auto tls = TlsClientContext(TlsVerifier(trust.snapshot(), TlsVerificationPolicy()))
    return opentelemetry.Exporter(host, port, timeoutMs=30000, tls=tls)
end
```

[HTTPS 范例](examples/secure.xl)接收本机端口、根证书文件和服务名称，将电表读数、关联日志及跨度分别导出。若验证失败，请先核实证书和端点，并用正确的配置重新创建导出器。原 `Telemetry` 对象会保留未确认的队列。

| 导出结果 | 队列和下一步 |
| --- | --- |
| 空队列或 HTTP 200 全部接收 | `ok()` 为 true。空队列不发请求。检查 `message` 是否有服务端警告。 |
| HTTP 200 部分接收 | `rejected` 给出拒收数量。清除本批，避免重复提交已接受的记录。 |
| 429、502、503、504 | `retryable()` 为 true，保留批次。读取 `retryAfter` 响应头，调用方决定退避和重试。 |
| 其他 HTTP 失败 | 返回状态和错误消息，丢弃被拒绝的批次。 |
| 网络异常、超时或无效成功响应 | 抛出异常，保留批次。对端接收状态可能不确定，重试可能重复。 |

当前未提供客户端证书、请求认证、gRPC、二进制 Protobuf、自动重试、指标后台聚合或持久队列。协议参考 [OTLP 规范](https://opentelemetry.io/docs/specs/otlp/) 和 [W3C Trace Context](https://www.w3.org/TR/trace-context/)。

## 兼容和复核

保留旧的 `signalType`、`spanKind`、`spanStatus`、`exporter`、`sampler`、`propagator`、`semconv` 与 `genTraceId(seed)`。名称表只用于查名称，固定种子函数仅适于可复现的测试数据。

在仓库根目录使用 Python 3.12+ 和 cryptography 执行 `python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check opentelemetry --fetch`。脚本在仓库外按摘要校验并解压 [Collector 0.141.0](https://github.com/open-telemetry/opentelemetry-collector-releases/releases/tag/v0.141.0)，使用独立回环端口和文件导出器。分别核对 HTTP 和 HTTPS 下的跨度、日志和指标，以及[不受信任的根证书和显式重发](test/tls.xl)。[分批测试](test/collector_batches.xl)按顺序核对 Collector 实收的 7 条日志、5 条指标和 5 条跨度，并检查补入新记录后的队列上限。受控 HTTPS 测试还检查重试正文、部分成功、永久拒收、拒绝数大于单批条数和损坏的回执。脚本不连接现有服务，不安装候选包。Windows x64 为本轮验收平台，Linux 仍待实测。
