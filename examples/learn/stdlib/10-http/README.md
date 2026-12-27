# HTTP 消息

前几组只操作文字或内存中的字节，无需启动服务器。先认识一条请求的三个部分，再按需要学习字段语法和正文读取。课内的 `example.test` 仅作为示例主机名。

## 方法、目标和状态

以 `GET /health HTTP/1.1` 为例，第一段是方法，第二段是目标，最后是协议版本。先观察响应的状态说明，再试着改变请求方法，判断回应中是否允许有正文。

- [从状态码查找常见说明](05_status_phrase.xl)
- [辨认方法并检查大小写](06_http_method.xl)
- [检查请求目标中能否直接放空格](09_request_target.xl)
- [从 HTTP 请求头读取方法和目标](01_parse_request.xl)
- [区分安全方法和幂等方法](07_safe_and_idempotent.xl)
- [判断响应能否携带正文](08_response_content.xl)

## 字段名和字段值

先区分名字和内容，再把几个字段放入 `HttpHeaders`。同一个名字可以出现多次。取值时要想清楚，自己要读的是某一项、唯一一项，还是保留全部。

- [区分字段名与字段值允许的文字](10_header_token.xl)
- [只修剪字段值两端的可选空白](11_field_whitespace.xl)
- [新增字段并读取存在或缺少的值](13_add_fields.xl)
- [读取同名字段的不同位置](14_duplicate_fields.xl)
- [对照追加、替换和移除字段](15_change_fields.xl)
- [要求指定字段至多出现一次](17_unique_field.xl)
- [复制与筛选字段后清空原表](18_header_copy.xl)

## 字节与文字

先复习[缓冲区](../05-bytes/README.md)。检查长度时按字节计数。先读单个值，再把多个字段写入缓冲区并还原。

- [将长度字段读为整数并与正文字节数比较](12_content_length.xl)
- [区分字段原始字节和解码后的文字](16_raw_field_bytes.xl)
- [比较预留容量和已经添加的字段数](19_header_capacity.xl)
- [将字段写为字节再解析回来](20_serialize_headers.xl)

## 从字段读取偏好

先看逗号分隔的选项，再了解质量值和内容编码。把 gzip 的偏好调到 1，再把 deflate 降到 0.5，检查选择是否改变。

- [在逗号分隔的连接选项中查找名称](21_connection_tokens.xl)
- [识别等待继续上传的请求](22_expect_continue.xl)
- [把偏好值转换为整数千分数](23_quality_values.xl)
- [从客户端支持的内容编码中选择一项](24_select_encoding.xl)
- [分别读取传输编码偏好和尾部字段支持](25_transfer_preferences.xl)

## 写入和读回消息头

先写一条查询订单的请求，再读回它的起始行和字段。第 28 课故意把字段分成两次送达。想一想，第一次返回空值时为什么要保留已经收到的字节？

- [为订单查询生成完整请求头](26_request_head.xl)
- [从请求起始行区分方法、目标和版本](27_read_start_line.xl)
- [分两次收到同一个请求头](28_partial_head.xl)
- [按位置和名字读取请求字段](29_read_request_fields.xl)
- [核对目标、字段和完整请求头的原始字节](30_request_bytes.xl)
- [将请求头和正文依次写入同一缓冲区](31_append_request_head.xl)
- [生成订单创建成功的响应头](32_response_head.xl)
- [比较写入缓冲区和直接返回响应头](33_append_response_head.xl)

## 定长正文和消息边界

先读消息头确定正文的长度，再把一条完整消息交给 `Http1Message`。第 38 课将两条请求放在一起，试着画出第一个请求头、正文和第二个请求头的分界。

- [从长度字段推导定长读取计划](34_fixed_body_plan.xl)
- [对照 GET 和 HEAD 的响应正文规则](35_head_method_plan.xl)
- [一次解析带定长正文的订单请求](36_read_complete_order.xl)
- [把包含零字节的正文复制到缓冲区](37_copy_message_body.xl)
- [取出第一条请求并留下下一条请求](38_keep_next_request.xl)

## 逐步读取正文

下面的定长读取器可以分批接受输入。学会定长读取后再练习分块编码。

- [按 Content-Length 读取 HTTP 消息正文](02_read_fixed_body.xl)
- [按块读取 HTTP 响应正文](03_read_chunked_body.xl)

## 在本机交换消息

最后一课在回环地址建立连接。先读[本机 TCP](../09-network/02_loopback_tcp.xl)，再对照请求和响应两端如何使用前面的知识。

- [在本机 TCP 连接上完成一次 HTTP 请求和响应](04_loopback_exchange.xl)

[返回标准库](../README.md#http)
