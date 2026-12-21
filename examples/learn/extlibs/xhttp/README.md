# HTTP 扩展

[返回扩展库路线](../README.md)

这 21 节课使用 Windows 或 Linux x64 上配套的 XRT 版 `xhttp` 1.0.0。请使用包含 `HttpBody.fromText` 和 `HttpBodyStream` 的版本。最后一课仅连接本机临时端口。

在仓库根目录运行第一课，`xl` 指向配套编译器。

```sh
xl run examples/learn/extlibs/xhttp/01_read_request_target.xl
```

你将依次看到主机名 `shop.example.test`、请求目标 `/items?q=tea` 和片段 `details`。把片段改为 `reviews`，请求目标仍然不变。

## 地址和请求参数

1. [从 URL 得到 HTTP 请求目标](01_read_request_target.xl)
2. [依据页面地址解析相对引用](02_resolve_relative_url.xl)
3. [读取并保留重复查询参数](03_keep_repeated_query_values.xl)
4. [按字段名读出重复的 HTTP 头](../xhttp-protocol/01_read_repeated_headers.xl)
5. [从媒体类型读出 charset 参数](../xhttp-protocol/02_read_media_type_parameter.xl)
6. [把同名头字段替换成一个新值](../xhttp-protocol/03_replace_all_values_of_a_header.xl)

## 正文的读取、流动与解码

`HttpBody.open()` 返回独立游标。用 `nextInto` 读取一块后，先用 `copy()` 保存需要的字节，再用 `release()` 归还容量。队列满时，等读端释放容量后再尝试写入。生产端用 `finish()` 表示输入结束，队列中已有的内容仍然可读。

正文、游标和数据块只能在创建它们的线程上使用。异步课把三者留在同一个工作任务里。消费方通过 `await parts.recvAsync()` 取得独立字节串，最后等待生产任务结束。

1. [从固定文本组成新正文](../xhttp-body/01_compose_fixed_body.xl)
2. [按字节数分块读取固定正文](../xhttp-body/02_read_fixed_body_chunks.xl)
3. [把一个有大小上限的小文件装入内存正文](../xhttp-body/03_buffer_a_small_file_as_body.xl)
4. [从一份正文打开两条独立游标](../xhttp-body/04_open_two_independent_readers.xl)
5. [异步等待正文数据块](../xhttp-body-async/01_await_body_chunks.xl)
6. [正文管道满时先消费再写入](../xhttp-body-stream/01_drain_full_stream.xl)
7. [关闭生产端后读完已入队的正文](../xhttp-body-stream/02_drain_queued_bytes_after_close.xl)
8. [区分生产端失败与正常 EOF](../xhttp-body-stream/03_distinguish_stream_failure_from_eof.xl)
9. [以 gzip 压缩并解压正文](../xhttp-body-codec/01_gzip_body_round_trip.xl)
10. [按 Content-Encoding 选择解码器](../xhttp-body-decode/01_choose_content_decoder.xl)
11. [显式传入 identity，查看透传结果](../xhttp-body-decode/02_keep_body_unchanged_for_identity.xl)

小文件课一次读取完整文件，适用于调用方能预先限定文件大小的场合。[HTTP 表示编码](https://www.rfc-editor.org/rfc/rfc9110.html#section-8.4)

## 表单与本机交换

1. [读出由分隔符包围的一个表单部分](../xhttp-multipart/01_parse_one_part.xl)
2. [编码与读回两个同名字段](../xhttp-form-data/01_round_trip_repeated_fields.xl)
3. [读取文件名、媒体类型和二进制正文](../xhttp-form-data/03_preserve_a_binary_file_part.xl)
4. [通过本机 TCP 发送表单并读取应答](../xhttp-form-data/02_submit_loopback_form.xl)

最后一课继承了[标准库的本机 HTTP 交换](../../stdlib/10-http/04_loopback_exchange.xl)。发送方设置带随机边界的 multipart 请求，接收方收齐正文后用 `request.formData()` 取值。改动 `choice` 的值即可观察接收结果。

## 原版应用范例对照

原版路径从 Windows 发行目录的 `examples/http_apps/` 开始。

| 原版脚本 | 现行学习入口与状态 |
| --- | --- |
| `stdlib_url.xl` | [请求目标](01_read_request_target.xl)和[相对引用](02_resolve_relative_url.xl)使用 `Url`。 |
| `stdlib_query.xl` | [重复查询参数](03_keep_repeated_query_values.xl)使用 `QueryParams` 读写。 |
| `url_batch_builder.xl` | 先做[相对引用](02_resolve_relative_url.xl)和[查询参数](03_keep_repeated_query_values.xl)，两项操作可搭配使用。 |
| `stdlib_http_client.xl` | [本机表单交换](../xhttp-form-data/02_submit_loopback_form.xl)使用标准库 TCP 和表单扩展。XRT 版客户端的完整请求示例见 `xhttp-client/examples/get_over_loopback.xl`。 |
| `stdlib_http_server.xl`、`stdlib_http_server_app.xl` | [本机表单交换](../xhttp-form-data/02_submit_loopback_form.xl)包含固定路径的服务端应答。XRT 版服务端的路由与虚拟主机示例见 `xhttp-server/examples/route_over_loopback.xl` 和 `select_virtual_host.xl`。 |

## 旧发行包的导入记录

以下是旧 Windows 运行目录中记录的导入问题。新课通过 `import xhttp` 使用正文、表单和协议接口。需要建立 WebSocket 连接时，可从 XRT 版 `xws-client/examples/connect_over_loopback.xl` 开始。

| 扩展包 | 诊断涉及的接口 | 已验收的相关课程 |
| --- | --- | --- |
| `xhttp.body_file` | `AsyncFile.detach` 不可用 | [内存正文](../xhttp-body/03_buffer_a_small_file_as_body.xl)、[标准库异步文件读取](../../stdlib/03-files/06_read_file_async.xl) |
| `xhttp.client` | `NetEngine.nativeHandle` 不可用，且 `TlsConfig` 无法解析 | [本机 HTTP 交换](../../stdlib/10-http/04_loopback_exchange.xl) |
| `xws` | `WsUpgrade.protocol` 和 `WsUpgrade.extensions` 签名不匹配，传输的 `nativeHandle` 不可用 | [标准库的 WebSocket 回环课程](../../stdlib/11-websocket/05_loopback_echo.xl) |

两平台都可运行标准库 HTTP 和 WebSocket 课。

旧 Windows 发行目录中的 `volc.core`、`volc.phone`、`volc.sts` 可导入并运行离线接口，课程见 [云 API 签名预览与响应](../volc-core/README.md)。在线调用另有独立验收条件。
