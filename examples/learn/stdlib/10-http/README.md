# HTTP 消息

前几组只操作文字或内存中的字节，无需启动服务器。先认识一条请求的三个部分，再按需要学习字段语法和正文读取。课内的 `example.test` 仅作为示例主机名。

## 第一遍读懂一条消息

1. **找到请求目标**　先[读出 GET 和 /health](01_parse_request.xl)，再[拆开起始行](27_read_start_line.xl)。换一个目标路径，检查方法和版本是否改变。
2. **等到消息头完整**　[分两次传入请求头](28_partial_head.xl)。第一次结果是 `null`。指出第二次追加的内容里，哪几个字节标出了消息头的末尾。
3. **按长度读正文**　先[从 Content-Length 得到 3](34_fixed_body_plan.xl)，再[读取三个字节的 tea](02_read_fixed_body.xl)。把 `tea` 换成 `milk`，还需要改哪一个数字？
4. **发现截断**　[只收到 t 就结束输入](49_early_eof.xl)。先算还缺几个字节，再运行核对。对比第 2 步，想一想何时还能继续等。

以上都能在内存中完成。学过 [TCP 本机收发](../09-network/02_loopback_tcp.xl) 后，可以再做一次[完整请求和响应](04_loopback_exchange.xl)，核对路径、状态码和正文。

## 方法、目标和状态

以 `GET /health HTTP/1.1` 为例，第一段是方法，第二段是目标，最后是协议版本。先观察响应的状态说明，再试着改变请求方法，判断回应中是否允许有正文。

- [从状态码查找常见说明](05_status_phrase.xl)
- [辨认方法并检查大小写](06_http_method.xl)
- [检查请求目标中能否直接放空格](09_request_target.xl)
- [从 HTTP 请求头读取方法和目标](01_parse_request.xl)
- [区分安全方法和幂等方法](07_safe_and_idempotent.xl)
- [判断响应能否携带正文](08_response_content.xl)

## 地址和请求目标

先在纸上圈出 `shop.example.test:8080` 的主机和端口，再试着圈出 `[2001:db8::1]:8443` 的相同部分。两者都能由 `HttpAuthority` 读取。第 55 到 58 课先清理输入两端的空白。接下来再看如何从请求目标中分离路径和查询参数。

使用当前 Windows 版 0.8.0 独立编译时，若把前置输入处理删到只剩地址解析，可能出现 `xrtUtf8Count` 链接错误。保留示例中的去空白或目标校验步骤即可按课内说明运行。

- [区分主机名和两种数字地址](55_host_spelling.xl)
- [分别取出主机名、端口文字和端口数值](56_host_and_port.xl)
- [区分省略的端口和超出范围的端口](57_default_port.xl)
- [识别带方括号的 IPv6 地址](58_bracketed_address.xl)
- [将订单查询拆成路径和查询字符串](59_path_and_query.xl)
- [从请求目标或 Host 字段取得主机](60_resolve_target_host.xl)
- [辨认 CONNECT 和 OPTIONS 的特殊目标](61_special_targets.xl)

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

## 字段里的列表和参数

只想先收发请求，可以直接去[读写消息头](#写入和读回消息头)。需要拆开字段值时，再根据分隔符和引号选择解析方式。

### 逗号列表

尝试用 `HttpTokens` 处理简单选项。遇到每项带权重的列表用 `HttpWeightedTokens`，有引号包裹的逗号时参考 `HttpList`。

- [忽略逗号之间的空项并按位置读取](62_parse_tokens.xl)
- [把多行相同字段合并为一个选项列表](63_combine_token_fields.xl)
- [对照显式权重和默认权重](64_weighted_choices.xl)
- [保留双引号内的逗号](65_quoted_list.xl)

### 名称和值

先练 `charset=utf-8`，再读含空格和转义符的值。最后把分号分隔的参数和逗号分隔的缓存指令放在一起比较。

- [从分号分隔的参数中查找名称](66_parameter_by_name.xl)
- [根据用途检查标记和主机参数](67_parameter_value_kind.xl)
- [给含引号的文字加上转义再还原](68_quote_parameter.xl)
- [对照保留转义符和已经解码的参数值](69_raw_parameter.xl)
- [生成单个参数再拼成参数列表](70_build_parameters.xl)
- [读取逗号分隔的缓存指令](71_cache_directives.xl)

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

## 不同的结束方式

已知长度、零长度块和连接关闭都可能告诉我们正文在哪里结束。用下面的例子对比三种表示法。先看完整的字节串，熟悉后再尝试分几次读取。

- [用输入结束标记确定响应的边界](45_response_until_eof.xl)

### 分块编码

分清一个块内的正文字节数与整个块占用的字节数。练习时把 `tea` 改成 `teapot`，推算两个长度分别增加多少。

- [把块长写成十六进制的一行](39_chunk_size_line.xl)
- [把一小段正文包装成数据块](40_one_chunk.xl)
- [比较手工分步写块和一次写块](41_build_one_chunk.xl)
- [用零长度块结束分块正文](42_last_chunk.xl)
- [补上结束块再读取分块响应](43_wait_for_last_chunk.xl)
- [按块读取 HTTP 响应正文](03_read_chunked_body.xl)
- [从结束块取出尾部字段](44_read_trailers.xl)

## 逐步读取正文

输入可能分成几次到达。先观察定长读取器的进度，再看读取器如何处理提前结束和分块编码。注意区分本次消耗的字节数、累计消耗的字节数和累计交给应用的字节数。

- [按 Content-Length 读取 HTTP 消息正文](02_read_fixed_body.xl)
- [观察两次读取后还缺多少字节](46_fixed_body_progress.xl)
- [区分本次消耗和累计读取的字节数](47_reader_consumed.xl)
- [复用读取器时分别清理状态和输出](48_reader_reset.xl)
- [在定长正文收齐前遇到输入结束](49_early_eof.xl)
- [分开读取数据块和尾部字段](50_chunked_reader.xl)

## 模拟网络缓冲区

`NetBuffer` 允许分次追加数据。对照下面三课，指出哪里需要自己从缓冲区移走数据。最后一课介绍为整次操作设定时间限制的办法。

- [在网络缓冲区中等齐请求头](51_peek_request_head.xl)
- [从网络缓冲区取正文并保留下一条响应](52_net_buffer_body.xl)
- [跳过已知长度的正文并定位下一条消息](53_skip_known_body.xl)
- [为多步操作计算同一个截止时刻](54_deadline.xl)

## 选读不同字段的实际用途

读完一条完整消息后，可以根据手头的问题挑一组练习。前两组都只看字段，最后一组把字段和正文放到一起。

### 等待上传与协议升级

先从第 22 课的简单判断走到完整的期望列表。然后区分保持连接和升级协议，最后试着只写出自己选择的一项。

- [从字段集合检查客户端的上传期望](88_expectations_from_fields.xl)
- [识别附带参数的扩展期望](72_expect_extension.xl)
- [比较同一连接上的继续使用和关闭](73_connection_status.xl)
- [判断连接选项是否包含升级请求](89_read_connection_options.xl)
- [分离协议名称和可选的版本号](74_upgrade_list.xl)
- [写入全部升级选项或只写入一项](75_write_upgrade.xl)

### 传输方式和尾部字段

把第 44 课的 `X-Count` 换成两个字段，先生成声明，再追加实际值。区分接收方通过 `TE` 表达的偏好和发送方用 `Transfer-Encoding` 声明的传输方式。

- [判断哪些字段可以放在正文之后](76_validate_trailer.xl)
- [提前声明正文结束后会写出的字段名](77_declare_trailers.xl)
- [区分 TE 的行数、选项数和传输编码数](78_te_counts.xl)
- [查询某种传输编码的偏好](90_te_support.xl)
- [把传输选项的参数和权重分开](79_te_options.xl)
- [读取实际使用的传输编码顺序](80_transfer_chain.xl)

### 内容编码和解码

从客户端可接受的编码开始，再看响应实际使用的编码。最后复习[字节和压缩](../05-bytes/README.md)，尝试调整输出限制，找出能完整还原 `tea` 的最小值。

- [比较未声明编码偏好和声明空值](81_encoding_empty.xl)
- [在权重相同的编码中指定优先项](82_encoding_tie.xl)
- [按声明顺序查看两层内容编码](83_encoding_order.xl)
- [在转写编码列表前识别未知项](84_encoding_unknown.xl)
- [读取没有内容编码的正文](85_decode_plain.xl)
- [根据 Content-Encoding 还原压缩正文](86_decode_gzip.xl)
- [限制解压后的输出并重置解码器](87_decode_limit.xl)

## 在本机交换消息

最后一课在回环地址建立连接。先读[本机 TCP](../09-network/02_loopback_tcp.xl)，再对照请求和响应两端如何使用前面的知识。

- [在本机 TCP 连接上完成一次 HTTP 请求和响应](04_loopback_exchange.xl)

[返回标准库](../README.md#http)
