# xmail 邮件处理与网络配置

本包已映射 XRT 邮件库的 89 个公开函数。可以读写字段、合并参数、遍历消息、解析 MIME 树、分段写入、增量转义点号、组装整封邮件，以及初始化和校验网络参数。发送和接收邮件时，按协议另行导入 `xsmtp`、`xpop3` 或 `ximap`。三个包都依赖同一版本的 `xmail`。

## 从邮件字段到附件

在配套 SDK 根目录按顺序运行。示例只处理内存中的数据，无需邮箱、网络或文件。返回的文本和字节由 xlang 管理。

```sh
./xl run extlibs/xmail/examples/compose_header.xl
./xl run extlibs/xmail/examples/encode_attachment.xl
./xl run extlibs/xmail/examples/convert_body.xl
./xl run extlibs/xmail/examples/format_envelope.xl
./xl run extlibs/xmail/examples/read_address_group.xl
./xl run extlibs/xmail/examples/read_message.xl
./xl run extlibs/xmail/examples/read_parameter.xl
./xl run extlibs/xmail/examples/read_multipart.xl
./xl run extlibs/xmail/examples/read_tree.xl
./xl run extlibs/xmail/examples/read_attachment.xl
./xl run extlibs/xmail/examples/limit_tree.xl
./xl run extlibs/xmail/examples/build_message.xl
./xl run extlibs/xmail/examples/build_multipart.xl
./xl run extlibs/xmail/examples/write_dot_stream.xl
./xl run extlibs/xmail/examples/compose_message.xl
./xl run extlibs/xmail/examples/compose_attachment.xl
./xl run extlibs/xmail/examples/reuse_attachment_buffer.xl
./xl run extlibs/xmail/examples/write_filename.xl
./xl run extlibs/xmail/examples/retry_short_write.xl
./xl run extlibs/xmail/examples/check_mail_settings.xl
./xl run extlibs/xmail/examples/check_mail_tls.xl
./xl run extlibs/xmail/examples/select_fields.xl
./xl run extlibs/xmail/examples/read_identity.xl
./xl run extlibs/xmail/examples/normalize_lines.xl
./xl run extlibs/xmail/examples/prepare_data.xl
./xl run extlibs/xmail/examples/roundtrip_text.xl
./xl run extlibs/xmail/examples/inspect_message.xl
./xl run extlibs/xmail/examples/inspect_multipart.xl
./xl run extlibs/xmail/examples/locate_part.xl
./xl run extlibs/xmail/examples/list_part_ranges.xl
```

1. [展开字段](examples/compose_header.xl)先验证名称和值，再把折行还原成一行。输出 `Weekly report`。生成的新字段包含末尾的 CRLF。
2. [编码附件](examples/encode_attachment.xl)用 MIME Base64 保存四个任意字节。输出 `attachment bytes 4 encoded bytes 10`。末尾的两个换行字节计入编码长度。
3. [转换正文](examples/convert_body.xl)分两步处理 `caf=E9`。先按 Quoted-Printable 解码得到字节，再按原字符集 ISO-8859-1 转成 UTF-8。输出 `café`。
4. [格式化发件人和日期](examples/format_envelope.xl)先验证地址，再组合显示名和地址。输出两行 `Alice <alice@example.org>` 和 `Tue, 02 Jan 2024 03:04:05 +0800`。
5. [遍历地址组](examples/read_address_group.xl)区分组的开始、邮箱和结束，只统计邮箱。输出 `mailboxes 2`。
6. [解码整封邮件的正文](examples/read_message.xl)先读取传输编码，再解码包含零字节的正文。输出 `decoded bytes 4`。
7. [合并分段文件名](examples/read_parameter.xl)查找两段参数并按给出的字符集解码。输出 `café.txt`。
8. [逐段读取多段邮件](examples/read_multipart.xl)让游标在原消息关闭后继续工作。输出 `parts 2`。
9. [读取 MIME 树](examples/read_tree.xl)比较带传输编码的原文和解码后的字节。输出 `decoded bytes 10`。
10. [提取附件](examples/read_attachment.xl)先检查节点的元数据，再取出需要的附件。输出 `attachment bytes 3`。
11. [限制解析深度](examples/limit_tree.xl)先校验深度配置，再用同一封转发邮件观察一层与两层上限的区别。输出 `total parts 2`。
12. [组装邮件](examples/build_message.xl)依次写主题、空行和正文，用回调收集字节。输出 `message bytes 23`。
13. [写入并读回附件](examples/build_multipart.xl)为正文和附件分别写字段，再用 MIME 树验证内容。输出 `parts 2`。
14. [处理跨块换行](examples/write_dot_stream.xl)把 CR 和 LF 拆到两次调用中，观察下一行开头的点号如何转义。输出 `wire bytes 19`。
15. [填写并组装整封邮件](examples/compose_message.xl)让 XRT 生成日期、消息编号和字段编码，再读回主题。输出 `Hello`。
16. [流式组装附件](examples/compose_attachment.xl)提供原始字节，交给 XRT 编码并写入分段，最后读回文件名。输出 `sample.bin`。
17. [复用附件缓冲区](examples/reuse_attachment_buffer.xl)对同一份二进制输入编码和解码。输出 `encoded 10 decoded 4`。
18. [合并文件名](examples/write_filename.xl)将两个 RFC 2231 分段直接写入缓冲区。输出 `café.txt sections 2`。
19. [短写后重试](examples/retry_short_write.xl)从异常处理代码读取所需长度，扩容后得到 `QQ==`。
20. [检查邮件网络参数](examples/check_mail_settings.xl)设置拨号超时与分片大小，验证超过发送上限的配置会被拒绝。
21. [检查 TLS 与 STARTTLS](examples/check_mail_tls.xl)使用教学用的公共根证书建立校验上下文。只检查参数，不进行 TLS 握手或发信。
22. [按名字筛选字段](examples/select_fields.xl)跳过主题，在 Content-Type 中找到大写的 CHARSET 参数。依次输出 `text/plain` 和 `utf-8`。
23. [读取主题与消息标识](examples/read_identity.xl)识别编码词，解码整行主题，再拆分 Message-ID。依次输出 `邮件 #42` 和 `ticket.42 example.org`。
24. [规范化正文行尾](examples/normalize_lines.xl)查询缓冲区大小，将三种行尾统一写成 CRLF，去掉文本结尾的零。输出 `body bytes 9`。
25. [准备 SMTP DATA](examples/prepare_data.xl)拼装带字符集的邮件头，写入正文，再转义行首的点并追加结束行。输出 `message 57 wire 61`。
26. [组装并读回纯文本邮件](examples/roundtrip_text.xl)从解析树读取主题和正文，依次输出 `true` 和 `1`。

27. [按字节定位邮件字段](examples/inspect_message.xl)核对字段总数、第二个标签的位置和正文大小。输出 `headers 2 tag bytes 6 body bytes 4`。
28. [汇总分段邮件](examples/inspect_multipart.xl)统计两段正文，包含零字节与非文本字节。输出 `parts 2 body bytes 7`。
29. [定位二进制附件](examples/locate_part.xl)读取第二段的末字节，输出 `attachment bytes 4 last byte 255`。

## 在本机练习发信与收信

以下五个程序分别创建回环服务器，使用合成邮件和临时端口。每个程序都能单独运行，无需邮箱账号，也不会向外部投递邮件。安装对应协议包后，在 SDK 根目录运行。

| 练习 | 命令 | 预期输出 |
| --- | --- | --- |
| [通过 SMTP 提交邮件](../xsmtp/examples/send_local_message.xl) | `./xl run extlibs/xsmtp/examples/send_local_message.xl` | `250 queued` |
| [用 POP3 查询邮件数量和字节数](../xpop3/examples/read_local_message.xl) | `./xl run extlibs/xpop3/examples/read_local_message.xl` | `1 23` |
| [以只读方式打开 IMAP 邮箱并解析邮件](../ximap/examples/read_local_message.xl) | `./xl run extlibs/ximap/examples/read_local_message.xl` | `1 1` |
| [用 IMAP 分段保存草稿](../ximap/examples/append_local_message.xl) | `./xl run extlibs/ximap/examples/append_local_message.xl` | `42 9` |
| [用 IMAP IDLE 接收一次变更通知](../ximap/examples/watch_local_mailbox.xl) | `./xl run extlibs/ximap/examples/watch_local_mailbox.xl` | `1 2` |

## 先校验连接参数

`netConfigInit()` 返回可复制的 `NetConfig`。它只保存数值，不持有引擎、解析器、主机名或 TLS 上下文。初始安全模式为 `XMAIL_SECURITY_PLAIN`，行长上限为 65,536 字节，读写分片分别为 4,096 和 16,384 字节。`Dial.Timeout` 和 `TlsTimeout` 的单位为毫秒。初始化时两者相等，之后可分别修改。

```xlang
auto options = mail.netConfigInit()
options.Security = mail.XMAIL_SECURITY_STARTTLS
options.Dial.Timeout = 5000
options.TlsTimeout = 5000
bool valid = mail.netConfigValid(engine, resolver, "mail.example", c_ushort(587), options, context)
```

`engine` 应已启动，`resolver` 必须可用。主机名不能为空，最大长度为 253 字节，不允许内嵌零字节。端口不能为零。明文配置可省略最后的参数，隐式 TLS 和 STARTTLS 需要带验证器的 `TlsClientContext`。写入分片不得超过 `Dial.Stream.WriteLimit`，启用 TLS 时还受 `TlsStream.AsyncBytesLimit` 限制。

校验只在调用期间借用资源。传入无效参数或已关闭的资源会返回 `false`，可以修正后再次调用。校验通过只代表配置可用，服务器可达性和证书信任需在连接时检查。示例证书仅用于本地教学。

## 写入现有缓冲区

`Write` 方法的最后两个可选参数是输出缓冲区和 `WriteReport`。省略缓冲区或传 `null` 只查询字节数。实际写入使用 `Buffer.length`，先调用 `resize` 设置可写长度。返回的字节数不含结尾零，写入后由调用者将长度调整到有效内容的大小。

| 输出形式 | 方法 | 所需可写空间 |
| --- | --- | --- |
| 文本 | `crlfWrite`、`charsetToUtf8Write`、`qpWrite`、`base64Write`、`headerUnfoldWrite`、`headerWrite`、`wordEncodeWrite`、`wordDecodeWrite`、`addressWrite`、`addressListWrite`、`dateWrite`、`messageIdWrite`、`boundaryWrite`、`paramWrite`、`multipartMarkWrite` | 查询值加 1 |
| 参数 | `ParamCursor.decodeWrite`、`Param.findWrite` | 查询值加 1 |
| 二进制 | `qpDecodeWrite`、`base64DecodeWrite`、`dotWrite`、`dotDecodeWrite`、`MessageView.bodyWrite` | 查询值 |

`ParamCursor.decodeWrite` 需要先用 `next()` 取得当前项，返回长度、字符集和语言。`Param.findWrite` 依次返回状态、长度、字符集、语言、段数、是否使用扩展编码、是否分段。查无此项时返回 `XMAIL_NEXT_END`，长度为零，其余元数据为空或零值。字符集与语言以独立字节串返回。

需要在短写后重试时可使用 `WriteReport.open()`，同一实例可顺序复用，最后调用 `close()`。它只记录最近一次进入原生写入函数后的结果，不保留缓冲区、输入或错误对象。原生返回成功时 `ok` 为真，`status` 是原生布尔值对应的 1 或 0，参数查找则保留三态值。短写保留原缓冲区并抛出原始诊断，在 `catch` 中先看 `hasSize`，再读 `size` 获取所需字节数。格式错误可能没有长度。参数检查在进入原生函数前就失败时，报告仍是上次调用的值。不要让多个线程同时写入同一块缓冲区或报告。

## 接口约定

| 调用 | 结果和限制 |
| --- | --- |
| `boundaryValid`、`charsetSupported`、`headerNameValid`、`headerValueValid` | 直接检查字符串视图，返回布尔值。 |
| `crlf(text)`、`headerUnfold(value)`、`header(name, value, lineSize)` | 规范换行、展开折行、写出完整字段。行宽单位是字节，字段行宽传零时使用 78。 |
| `charsetToUtf8(charset, source)` | 按指定字符集转换字节，返回 UTF-8 字符串。 |
| `base64(data, lineSize)`、`base64Decode(text)` | 行宽传零时使用 76，显式行宽须为 4 到 76 之间的 4 的倍数。解码结果为字节。 |
| `qp(data, lineSize, flags)`、`qpDecode(text, flags)` | 行宽传零时使用 76。`XMAIL_QP_BINARY` 保留二进制数据，`XMAIL_QP_TEXT` 在编码时统一换行，`XMAIL_QP_RELAXED_SOFT_BREAK` 允许解码时使用仅含 LF 的软换行。 |
| `wordEncode`、`wordParse`、`wordDecode` | 写入、识别、解码邮件头中的编码词。`wordParse` 只检查开头，普通文本返回 `XMAIL_NEXT_END`。 |
| `addressValid`、`addressParts`、`address`、`addressList` | 前两个入口共用原生校验函数。生成地址列表时，传入姓名和地址数组。数量传 `-1` 推导等长数组的长度，也可指定两个数组都能提供的前几项。 |
| `date`、`dateParse`、`messageId`、`messageIdParse`、`boundary` | 日期沿用 XRT 的 `xtime` 值，时区偏移按秒计算。`+0800` 对应 `28800`。 |
| `param`、`mediaTypeParse`、`dispositionParse`、`transferParse` | 写入参数，解析媒体类型、处置方式和传输编码。未知编码返回 `XMAIL_TRANSFER_UNKNOWN`。 |
| `dot`、`dotDecode`、`dotLine`、`lineRead` | 按字节处理行首点号和行尾。`lineRead` 未收到完整行时返回 `XMAIL_NEXT_END`，消费量为零。 |

## 读取 MIME 参数

`Param.find(parameters, name)` 接收分号开头的参数字节和不带星号的基础名称。名称匹配忽略 ASCII 大小写，分段按编号合并。缺失返回 `null`，空参数的 `data()` 返回 `b""`，重复段、缺段及错误的百分号编码会抛出异常。`sections` 是分段数，`extended` 和 `continued` 分别表示使用扩展编码和连续段。

解码后的字节沿用原字符集。读取 `charset()` 和 `language()` 时按需复制，未提供的标签是 `null`，提供了空语言标签时是 `b""`。找到结果后用 `try/finally` 关闭它，已取得的字节在关闭后仍可使用。参见[查找和寿命](test/param_contract.xl)及[错误和分配故障](test/param_failures.xl)。

## 只读位置与长度

[统计 MIME 分段](examples/inspect_multipart.xl)使用 `messageMultipartInfo(wire, boundary, maxParts, maxHeaderBytes, maxHeaders)`。传入不含前导 `--` 的分隔符。后三个上限可省略，零表示采用上游默认值。已解析邮件可直接调用 `message.multipartInfo(boundary, maxParts)`。两者都完整遍历当前层，仅在结束分隔线有效后返回。超出上限、字段格式错误或报文截断会抛出异常。

[逐段读取位置](examples/list_part_ranges.xl)时用 `cursor.nextInfo()`。每次调用前进一段，和 `next()` 共用同一个游标。`Status` 为 `XMAIL_NEXT_ITEM` 时，按 `BodyOffset` 和 `BodyBytes` 从原始字节串读取正文。由 `message.multipartCursor` 创建的游标从整封邮件开头计数，直接用 `MultipartCursor.open` 时从传入的字节串开头计数。返回值只记录数字，关闭游标后仍然可用。请保留对应的原始输入。

遇到结尾时返回 `XMAIL_NEXT_END`，各位置和长度均为零。达到分段上限或格式错误时会抛出异常，之前读取到的段不保证后续内容有效。需要先确认整层有效时，可以先调用 `messageMultipartInfo`。

[定位指定分段](examples/locate_part.xl)可调用 `messagePartInfo(wire, boundary, index, maxParts, maxHeaderBytes, maxHeaders)`，或在已解析的邮件上调用 `message.partInfo(boundary, index, maxParts)`。段号从 0 开始，各上限可省略。`maxHeaderBytes` 与 `maxHeaders` 限制外层邮件头。越过最后一段时 `Status` 为 `XMAIL_NEXT_END`，其余字段为零。空段仍返回 `XMAIL_NEXT_ITEM`。

[复用缓冲区读取分段](examples/copy_part_body.xl)使用 `messagePartBodyInto(output, wire, boundary, index, maxParts, maxHeaderBytes, maxHeaders)`。已经解析的邮件可调用 `message.partBodyInto(output, boundary, index, maxParts)`。分段从 0 编号，末尾的上限参数可省略。函数先检查完整的当前层，再从缓冲区开头写入该段的原始正文，不解码 Base64 等传输编码。返回的 `PartInfo` 中，`BodyOffset` 仍指向原邮件，读取缓冲区时只用开头的 `BodyBytes` 个字节。输出区长度不会改变。

空段返回 `XMAIL_NEXT_ITEM` 且 `BodyBytes` 为 0，缺段返回 `XMAIL_NEXT_END`，两者都不写入。输出区太短、邮件损坏或超出限制时会抛出异常，缓冲区保持原样。若只需定位某段，直接在原始邮件上使用 `messagePartInfo` 的偏移和长度即可。

`SourceOffset` 和 `SourceBytes` 标明当前段在整封邮件中的起点和长度。段头从同一位置开始，长度为 `HeaderBytes`。`BodyOffset` 和 `BodyBytes` 标明未解码正文的位置和长度。偏移量从整封邮件开头按字节计算。返回值不保留原始数据，读取时须使用同一份未改动的报文。每次调用都扫描当前层直至结束分隔线。若要依次处理全部分段，使用 `multipartCursor` 一次遍历。

`Parts` 是当前层分段数，`BodyBytes` 是各段未解码正文的字节数之和，不含字段、分隔线、前言和尾声。`PreambleBytes` 与 `EpilogueBytes` 分别记录前言和尾声的字节数。结果只含数字，关闭邮件后仍可使用。需要实际读取各段内容时用 `multipartCursor`。

在收件队列里按大小筛选邮件时，调用 `messageInfo(wire)`。`HeaderCount` 是字段数，`HeaderBytes` 是原始字段块长度，`BodyOffset` 和 `BodyBytes` 是未解码的正文起点和长度。正文起点已经跳过分隔空行。

`messageHeaderInfo(wire, name, occurrence)` 返回指定字段的 `NameOffset`、`NameBytes`、`ValueOffset` 和 `ValueBytes`。字段名忽略大小写，序号从 0 开始。`Status` 为 `XMAIL_NEXT_ITEM` 时字段存在，即使值长度为 0。缺少该字段时状态为 `XMAIL_NEXT_END`，四个数值均为 0。折行仍按原始字节计数。两种查询都会校验整个字段块，可在末尾传入 `maxHeaderBytes`、`maxHeaders` 限制输入。格式错误或超限时抛出异常。

这些位置都从本次报文的第 0 个字节算起。结果只包含数值，不持有报文。重复查询同一封邮件时，可先创建 `MessageView`，再用 `headerInfo(name, occurrence)` 避免重复解析。需要复制字段内容时使用 `header`。

[复用缓冲区读取邮件头](examples/reuse_header_buffer.xl)用 `message.headerValueInto(output, name, occurrence)`，只查一次时可用 `messageHeaderValueInto(output, wire, name, occurrence)`。两者返回 `HeaderInfo`，只覆盖缓冲区前 `ValueBytes` 个字节，保留原始折行。缺少字段返回 `XMAIL_NEXT_END`，空值返回 `XMAIL_NEXT_ITEM`，两者都不写入。容量不足、输入格式错误或超限时抛出异常且保留原内容。

## 消息和游标的寿命

`MessageView.parse(source, maxHeaderBytes, maxHeaders)` 校验字段并持有输入字节，后两个限制可省略。`header("X-Tag", 1)` 按名称查找第二个同名字段，名称忽略 ASCII 大小写。命中返回 `XMAIL_NEXT_ITEM`、原名称和原始值。空值是长度为零的字节串。缺失返回 `XMAIL_NEXT_END` 和两个 `null`。用 `transfer()` 读取整封邮件的编码时，重复或未知的编码会抛出异常。`body(transfer)` 返回解码后的字节。

`HeaderCursor`、`AddressCursor`、`ParamCursor` 和 `MultipartCursor` 都能从字节串直接 `open`。消息还可派生 `headerCursor()` 和 `multipartCursor(boundary, maxParts)`。每个对象独立持有输入，分段游标还持有分隔符。用 `try/finally` 分别调用 `close()`。同一对象的别名会一起失效。分段游标的 `closed` 表示已读到结束分隔线。

`HeaderCursor.nameIs("content-type")` 和 `ParamCursor.nameIs("charset")` 按长度比较当前名称，忽略 ASCII 大小写，不复制字节串。第一次读取前及到达末尾时返回 false。分段参数 `filename*0*` 匹配 `filename`，原始拼写可用 `rawName()` 读取。

只计数时调用 `next()` 即可。返回 `XMAIL_NEXT_ITEM` 时可读取当前项，返回 `XMAIL_NEXT_END` 时遍历结束，出错会抛出异常。读取原生切片时按需复制，已取出的数据可以在推进或关闭后继续使用。读取当前项失败时可直接重试读取，重复调用 `next()` 会请求下一项。

XRT 新分配的结果通过显式指针和长度交给编译器处理所有权。解码错误可能来自 `xrt.codec`，邮件字段和字符集错误来自 `xrt.mail`。参见[编码](test/content_contract.xl)、[编码失败](test/content_failures.xl)、[字段与行](test/fields_contract.xl)、[消息和游标](test/message_contract.xl)及[限制、关闭和分配失败恢复](test/message_failures.xl)。

## 解析包含附件或转发内容的邮件

`Tree.parse(wire)` 会让 XRT 复制一份原始消息并构建完整的 MIME 树。用 `tree.root()` 取得根节点，用 `part.childCount` 和从零开始的 `part.child(index)` 逐层访问。根节点也计入 `tree.partCount`。子节点保活树的存储，但显式调用 `tree.close()` 会使所有节点失效。把 `close()` 放在 `finally` 中。只需要查看少数字段时，可以用前面的 `MessageView`。

| 想读取的内容 | 如何读取 |
| --- | --- |
| 原文、字段和传输编码 | `source()`、`headers()`、`rawBody()` 复制相应的原始字节，`transfer` 给出传输编码。 |
| 正文和附件 | 检查 `decoded`，再用 `data()` 取得字节。若显式允许未知传输编码，`decoded` 为假时返回原始数据。 |
| 文件名和嵌套消息 | `attachment`、`inline`、`embedded` 标记各自的用途。`fileName()` 返回可空字节，先检查 `fileNameUtf8` 再当作 UTF-8 处理。 |
| 解析上限 | 用 `treeLimitsInit()` 获取默认值，修改后调用 `treeLimitsValid(limits)` 校验，再传入 `Tree.parse(wire, limits)`。零值限制使用默认预算。 |

`MaxDepth` 从根节点的第一层开始。`MaxParts`、`MaxSourceBytes` 和 `MaxDecodedBytes` 约束整棵树，`MaxHeaderBytes` 和 `MaxHeaders` 对每个节点单独生效。`decodedBytes` 只统计上游计入解码预算的字节。默认严格解析，按需设置 `Flags` 中的 `XMAIL_TREE_ALLOW_UNKNOWN_TRANSFER`、`XMAIL_TREE_ALLOW_UNKNOWN_CHARSET` 或 `XMAIL_TREE_RELAXED_QP`。

参见[嵌套消息和附件](test/tree_contract.xl)及[格式错误、资源限制和分配失败](test/tree_failures.xl)。

## 分段输出和回调

`Builder.init(sink)` 持有回调，直到释放组装器。`header` 写普通字段，`wordHeader` 编码非 ASCII 内容，`headerBlock` 接受以 CRLF 结束且不含空行的完整字段块。`addressHeader` 和 `addressList` 的数量参数传 `-1` 时要求两个数组等长。非负值是上限，实际取姓名数、地址数和上限三者中的最小值。要求精确数量时，请先检查两个数组的长度。

`headersEnd()` 写空行并切换到正文。`body(data)` 接受任意字节，不自动编码附件。用 `partBegin` 开始新分段，用 `multipart` 写结束分隔线。`written` 统计已被回调接受的字节，`tail()` 复制最后至多两个字节。`finish()` 完成组装，仍需要在 `finally` 中调用 `close()` 释放对象。

`DotWriter` 的 `write` 和 `finish` 分别接收当次回调。输入块末尾的 CR 会保留到下次写入，缺少 LF 时可补齐后重试。`finish(sink)` 会写出终止行，直接关闭不会补写。

`WriteProc` 在调用期间借用 `WriteChunk`。只统计长度时读 `chunk.size`，需要保留数据时调用 `chunk.copy()`。回调返回 `false` 或抛错后，组装器进入 `XMAIL_BUILDER_FAILED`，点号写入器标记为 `finished`。回调不能递归写同一个对象。回调内关闭会立即使别名失效，底层存储等活动调用返回后再释放。

参见[完整往返](test/stream_contract.xl)、[拒写、重试及回调内关闭](test/stream_failures.xl)和[分配故障与恢复](test/stream_allocations.xl)。

## 整封邮件组装

`Message()` 按 XRT 默认值创建可修改的邮件描述。`fromName` 和 `fromAddress` 表示发件人，`replyToName` 和 `replyToAddress` 表示回复地址。用 `subject`、`text` 和 `html` 填写主题、纯文本和 HTML 正文。编码方式、地址标志和行宽分别由 `wordEncoding`、`addressFlags` 和 `headerLineSize` 控制。

| 数据 | 同一位置的字段 | 数量上限 |
| --- | --- | --- |
| 收件人 | `toNames`、`toAddresses` | `toCount` |
| 抄送 | `ccNames`、`ccAddresses` | `ccCount` |
| 密送 | `bccNames`、`bccAddresses` | `bccCount` |
| 附件 | `attachmentFileNames`、`attachmentMediaTypes`、`attachmentContentIds`、`attachmentData`、`attachmentInline` | `attachmentCount` |
| 自定义字段 | `headerNames`、`headerValues` | `headerCount` |

数量默认为 `-1`，同组数组必须等长。非负值只取不超过上限的公共前缀。缺少显示名或内容编号时，在对应位置提供空字符串。密送地址不写入邮件。空的 `date`、`messageId` 和各级分隔符由 XRT 在组装时按需生成。`messageIdDomain` 留空时从发件人地址推导。比较两次组装的原始字节时，显式指定日期、消息编号以及用到的 `mixedBoundary`、`alternativeBoundary` 和 `relatedBoundary`。

`valid()` 只校验，不生成字段或调用输出回调。内容无效时返回 `false`，若 XRT 提供了诊断，可读取 `validationError`。分隔符不合法时这个字段可能为空。下一次校验会清除先前诊断。数组不等长、数量小于 `-1` 或分配失败等错误会抛出异常。

`compose()` 返回完整字节。`composeWrite(sink)` 在成功时返回写出字节数。回调拒绝或抛错后，先前交给接收方的前缀可能已经生效，重试前先处理这些数据。调用期间不要原地修改输入数组。消息描述由 xlang 管理，无需关闭。参见[嵌套消息及密送测试](test/compose_contract.xl)、[错误和部分输出](test/compose_failures.xl)和[分配故障](test/compose_allocations.xl)。

## 开发验收

将 `$xl` 指向隔离目录中的编译器，`$xrt` 指向上游 Git 仓库，`$sdk` 指向配套的头文件目录，`$out` 使用新的验收目录。原生包要求编译器旁的 `extlibs/xmail` 尚不存在。不要覆盖旧组合包。

```powershell
python tools/generate_xmail_compose.py
python tools/check_xmail_content.py --xl $xl --source --out "$out/source"
python tools/stage_xmail_native.py --xrt $xrt --sdk $sdk --host-include "$(Split-Path $xl)/include" --package-root "$(Split-Path $xl)/extlibs" --out "$out/build"
python tools/check_xmail_content.py --xl $xl --out "$out/native"
python tools/check_xmail_bench.py --xl $xl --linkage static --warm 1000 --out "$out/bench-static"
python tools/check_xmail_bench.py --xl $xl --linkage dynamic --warm 1000 --out "$out/bench-dynamic"
python tools/check_xmail_bench.py --xl $xl --workload network --linkage static --pairs 9 --warm 1000 --out "$out/network-static"
python tools/check_xmail_bench.py --xl $xl --workload network --linkage dynamic --pairs 9 --warm 1000 --out "$out/network-dynamic"
python tools/check_xmail_bench.py --xl $xl --workload message --linkage static --pairs 21 --warm 256 --out "$out/message-static"
python tools/check_xmail_bench.py --xl $xl --workload names --linkage static --pairs 21 --warm 1000 --out "$out/names-static"
python tools/check_xmail_bench.py --xl $xl --workload message --linkage dynamic --pairs 21 --warm 256 --out "$out/message-dynamic"
python tools/check_xmail_bench.py --xl $xl --workload tree --linkage static --pairs 21 --warm 128 --out "$out/tree-static"
python tools/check_xmail_bench.py --xl $xl --workload tree --linkage dynamic --pairs 21 --warm 128 --out "$out/tree-dynamic"
python tools/check_xmail_bench.py --xl $xl --workload stream --linkage static --pairs 21 --warm 128 --out "$out/stream-static"
python tools/check_xmail_bench.py --xl $xl --workload stream --linkage dynamic --pairs 21 --warm 128 --out "$out/stream-dynamic"
python tools/check_xmail_bench.py --xl $xl --workload param --linkage static --pairs 21 --warm 128 --out "$out/param-static"
python tools/check_xmail_bench.py --xl $xl --workload param --linkage dynamic --pairs 21 --warm 128 --out "$out/param-dynamic"
python tools/check_xmail_bench.py --xl $xl --workload compose --linkage static --pairs 21 --warm 128 --out "$out/compose-static"
python tools/check_xmail_bench.py --xl $xl --workload compose --linkage dynamic --pairs 21 --warm 128 --out "$out/compose-dynamic"
```
