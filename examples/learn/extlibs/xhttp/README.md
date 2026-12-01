# HTTP 扩展

[返回扩展库路线](../README.md)

这些课需要 Windows 发行目录中的 xlang 0.6.2 和对应的 1.0.0 扩展包。从仓库根目录运行时，用 `./release/win_x64/xl.exe` 代替课内的 `xl`。前面的练习只处理本地数据，最后一课使用回环地址和系统分配的端口，程序退出前关闭连接。

## 地址和请求参数

1. [从 URL 得到 HTTP 请求目标](01_read_request_target.xl)
2. [依据页面地址解析相对引用](02_resolve_relative_url.xl)
3. [读取并保留重复查询参数](03_keep_repeated_query_values.xl)
4. [按字段名读出重复的 HTTP 头](../xhttp-protocol/01_read_repeated_headers.xl)
5. [从媒体类型读出 charset 参数](../xhttp-protocol/02_read_media_type_parameter.xl)

## 正文的读取、流动与解码

1. [从固定文本组成新正文](../xhttp-body/01_compose_fixed_body.xl)
2. [按字节数分块读取固定正文](../xhttp-body/02_read_fixed_body_chunks.xl)
3. [异步等待正文数据块](../xhttp-body-async/01_await_body_chunks.xl)
4. [正文管道满时先消费再写入](../xhttp-body-stream/01_drain_full_stream.xl)
5. [以 gzip 压缩并解压正文](../xhttp-body-codec/01_gzip_body_round_trip.xl)
6. [按 Content-Encoding 选择解码器](../xhttp-body-decode/01_choose_content_decoder.xl)

## 表单与本机交换

1. [读出由分隔符包围的一个表单部分](../xhttp-multipart/01_parse_one_part.xl)
2. [编码与读回两个同名字段](../xhttp-form-data/01_round_trip_repeated_fields.xl)
3. [通过本机 TCP 发送表单并读取应答](../xhttp-form-data/02_submit_loopback_form.xl)

最后一课继承了[标准库的本机 HTTP 交换](../../stdlib/10-http/04_loopback_exchange.xl)。发送方从编码结果取得 Content-Type 和实际字节数，接收方用 HTTP 读取器收齐正文，再用表单扩展取值。改动 `choice` 的值即可观察接收方看到的内容。

## 原版应用范例对照

原版路径从 Windows 发行目录的 `examples/http_apps/` 开始。

| 原版脚本 | 现行学习入口与状态 |
| --- | --- |
| `stdlib_url.xl` | [请求目标](01_read_request_target.xl)和[相对引用](02_resolve_relative_url.xl)使用 `Url`。 |
| `stdlib_query.xl` | [重复查询参数](03_keep_repeated_query_values.xl)使用 `QueryParams` 读写。 |
| `url_batch_builder.xl` | 先做[相对引用](02_resolve_relative_url.xl)和[查询参数](03_keep_repeated_query_values.xl)，两项操作可搭配使用。 |
| `stdlib_http_client.xl` | [本机表单交换](../xhttp-form-data/02_submit_loopback_form.xl)使用标准库 TCP 和表单扩展。当前 `xhttp.client` 导入会遇到 `NetEngine.nativeHandle` 和 `TlsConfig` 的接口差异。 |
| `stdlib_http_server.xl`、`stdlib_http_server_app.xl` | [本机表单交换](../xhttp-form-data/02_submit_loopback_form.xl)包含固定路径的服务端应答。原版的路由与多应用挂载仍需对应服务端接口。 |

当前 Windows 发行目录中的 `xhttp.body_file` 导入会报 `AsyncFile.detach` 不可用。普通异步文件读取可先练[标准库的文件课](../../stdlib/03-files/06_read_file_async.xl)。当前 Linux 发行目录未安装这组扩展包，两平台都可运行标准库 HTTP 课。
