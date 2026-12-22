# ximap 解析响应、收取邮件与管理邮箱

安装配套的 `xmail` 和 `ximap` 后，在 SDK 根目录运行以下命令。前 14 课不连接服务器，后 15 课各自启动本机教学服务器。无需外部邮箱和账号。

| 顺序 | 运行命令 | 练习内容 | 预期输出 |
| --- | --- | --- | --- |
| 1 | `./xl run extlibs/ximap/examples/reply_line.xl` | 从完成响应中定位标签和正文 | `2 6 4` |
| 2 | `./xl run extlibs/ximap/examples/message_count.xl` | 从未标记响应中提取邮件数 | `23` |
| 3 | `./xl run extlibs/ximap/examples/literal_marker.xl` | 区分标记长度和后续数据长度 | `12 6` |
| 4 | `./xl run extlibs/ximap/examples/capabilities.xl` | 逐个读取能力名并查表 | 依次打印 `IMAP4rev1`、`IDLE`、`MOVE` |
| 5 | `./xl run extlibs/ximap/examples/command_line.xl` | 引用含空格的邮箱名并组成一行 | `A1 SELECT "Project Notes"` |
| 6 | `./xl run extlibs/ximap/examples/data_values.xl` | 区分 NIL、空字符串和数字 | 分行输出 `NIL`、`0`、`42` |
| 7 | `./xl run extlibs/ximap/examples/mailbox_status.xl` | 遍历邮箱状态中的名称和值 | `MESSAGES 9`、`UNSEEN 2` |
| 8 | `./xl run extlibs/ximap/examples/search_results.xl` | 读取 UID 范围，不逐个展开 | `1:2000000` |
| 9 | `./xl run extlibs/ximap/examples/fetch_fragments.xl` | 在 literal 之后继续解析属性 | `7 3 42` |
| 10 | `./xl run extlibs/ximap/examples/body_parameters.xl` | 读取文本大小、行数和字符集 | `20 2`、`CHARSET UTF-8` |
| 11 | `./xl run extlibs/ximap/examples/multipart.xl` | 遍历两个子部分 | `5 1`、`12 2` |
| 12 | `./xl run extlibs/ximap/examples/write_command.xl` | 转义引号并写入可复用缓冲区 | `A1 SELECT "Tea \"A\""` |
| 13 | `./xl run extlibs/ximap/examples/unquote_mailbox.xl` | 取出带引号的邮箱名 | `Tea "A"` |
| 14 | `./xl run extlibs/ximap/examples/client_settings.xl` | 校验端口和命令行上限 | `143 8192` |
| 15 | `./xl run extlibs/ximap/examples/read_local_message.xl` | 只读打开收件箱，解析邮件树 | `1 1` |
| 16 | `./xl run extlibs/ximap/examples/append_local_message.xl` | 按字节分段保存草稿，读取 APPENDUID | `42 9` |
| 17 | `./xl run extlibs/ximap/examples/watch_local_mailbox.xl` | 监听一次 IDLE 通知，更新邮件数 | `1 2` |
| 18 | `./xl run extlibs/ximap/examples/list_local_mailboxes.xl` | 列出信箱，再查询未选中信箱的邮件数 | `INBOX 3` |
| 19 | `./xl run extlibs/ximap/examples/manage_local_mailboxes.xl` | 在合成信箱中演示目录改名和订阅 | `Archive removed` |
| 20 | `./xl run extlibs/ximap/examples/search_local_flags.xl` | 按 UID 搜索并解析 FETCH 标志 | `9 \Seen blue` |
| 21 | `./xl run extlibs/ximap/examples/organize_local_messages.xl` | 标记、复制和移动本机样本，按 UID 清理删除标记 | `3 organized` |
| 22 | `./xl run extlibs/ximap/examples/read_local_literal.xl` | 用两字节缓冲区读取二进制字段，处理续行 | `4 0` |
| 23 | `./xl run extlibs/ximap/examples/stream_local_header.xl` | 对照整块读取和回调统计邮件头字节数 | `15 15` |
| 24 | `./xl run extlibs/ximap/examples/append_local_literal.xl` | 检查追加上限，用 LITERAL+ 提交草稿 | `2048 9` |
| 25 | `./xl run extlibs/ximap/examples/refresh_local_session.xl` | 使用本机合成数据登录后刷新能力 | `true A00000004` |
| 26 | `./xl run extlibs/ximap/examples/exchange_local_parts.xl` | 处理继续提示与取消，分开发送命令和字节 | `2 3` |
| 27 | `./xl run extlibs/ximap/examples/search_local_parts.xl` | 从多项搜索条件构造命令 | `* SEARCH 1 3` |
| 28 | `./xl run extlibs/ximap/examples/compress_local_session.xl` | 协商 DEFLATE 并读取压缩响应 | `A00000003 OK compressed` |
| 29 | `./xl run extlibs/ximap/examples/inspect_local_status.xl` | 按值读取响应状态、字节数和完成标记 | `10 10 true` |

## 从连接到退出

1. 用 `clientConfigInit()` 构造配置，设置 `Port` 和 `Net.Security`。通过 `NetEngine`、`NetResolver` 和主机名调用 `Client.open`。默认端口为 143。连接实际邮箱时应配置合适的端口，启用 `xmail.XMAIL_SECURITY_TLS` 或 `xmail.XMAIL_SECURITY_STARTTLS`，传入信任服务端证书的 `TlsClientContext`。参见[直接 TLS](test/session_tls.xl)和[升级连接](test/session_starttls.xl)。
2. 如果服务器未返回 PREAUTH，使用 `authConfigInit()` 和 `client.auth`。默认禁止明文连接提交凭据。认证失败时可检查 `lastResponse()`。连接阶段使用的解析器可以在连接成功后关闭，网络引擎须保持运行。
3. 调用 `examine` 或 `select` 打开邮箱。检查 `MailboxInfo.Present` 中相应的位再解读字段。消息序号会因其他操作改变。需要跨连接保存标识时，同时保存邮箱名、UIDVALIDITY 和 UID。
4. 阻塞操作默认超时 5000 毫秒，可传入超时和 `CancellationToken`。一个会话按顺序执行命令。正常结束时调用 `logout()`，出错时可用 `abort()`。在 `finally` 中调用 `release()` 释放客户端，随后关闭网络引擎。

## 读取事件和正文

只检查状态与长度时，使用 [响应摘要](examples/inspect_local_status.xl)。摘要按值返回，后续读取或释放会话均不会改变它。

- `lastSummary()` 查看最近一条响应的 `Kind`、`Status` 和 `SourceSize`，不收取新数据。
- `receiveSummary()` 与 `receive()` 一样读一个事件。自动分配标签的命令使用 `nextSummary()`，根据 `NextStatus` 判断命令是否结束。两者都支持超时和取消令牌。完成时仍须检查 `Status`，服务器也可能回复 NO 或 BAD。
- 事件的 `Kind` 为 `XIMAP_EVENT_RESPONSE` 时读取 `ResponseKind` 和 `Status`。片段事件中的这两个字段为零。若 `HasLiteral` 为真，须用 `readLiteral` 读完 `LiteralSize` 字节再继续。需要标签、消息内容或字节范围时，直接使用完整读取接口。摘要读取会推进会话，重复调用将读到下一个事件。

- `begin`、`beginParts` 和 `beginFetch` 等自动分配标签。反复调用 `next()` 取得 `(Event, bytes)`。当 `NextStatus == xmail.XMAIL_NEXT_END` 时，这次返回的是匹配标签的最终响应，仍须检查 `Response.Status`。例如 NO 表示服务器拒绝命令。IDLE 收到继续响应后才能发 `endIdle()`，随后继续读到最终响应。
- `send` 或 `sendParts` 使用调用方指定的标签，配合 `receive()` 由调用方判断命令何时完成。参数数组的各项之间自动插入一个空格。需要引号的内容先用 `Imap.quote` 处理。
- 每条事件中的区间都相对于同次返回的字节。当前事件的 `HasLiteral` 为真时，先读完 `literalRemaining`，再取下一事件。给 `readLiteral` 传入已调用 `resize` 的 `Buffer`，只消费本次返回的字节数。长度为 0 也可能有后续片段。详见[分段读取](test/session_wire.xl)。
- 处理整封邮件可直接使用 `bodyBytes`、同步回调 `bodyWrite` 或 `messageTree`。回调参数在本次调用内有效，保留内容需调用 `copy()`。回调返回 false 或超出字节上限会中断会话。邮件树独立持有原文，使用后调用 `close()`。
- 一次上传时 `append` 从字节串取得长度，若指定非零的 `AppendConfig.Size` 则要求长度相等。分段上传时先设置准确的总长度，依次调用 `appendBegin`、`appendWrite`、`appendEnd`。启用压缩前检查服务器能力，参考[压缩收发](test/session_compress.xl)。

## 按输入层次解析

`Imap.responseParse` 接收不带 CRLF 的一行。检查 `Kind` 区分带标签、未标记和继续响应。检查 `Status` 识别 OK、NO、BAD 等状态。比如 `A1 NO denied` 是合法响应，状态是 `XIMAP_STATUS_NO`。

- `literalParse` 检查整行末尾。标记为 `~{12+}` 时，后续数据有 12 字节，支持二进制且无需等待继续响应。
- `codeParse` 检查状态后的文本。传入 `[UIDNEXT 7] ready` 时，`Name`、`Arguments`、`Text` 分别指向 UIDNEXT、7、ready。
- `numberParse` 检查未标记响应的文本，例如 `23 EXISTS`。数字用无符号 64 位整数表示。

后三个函数返回状态和结果。导入 `xmail` 后，用 `XMAIL_NEXT_ITEM` 判断是否找到内容，`XMAIL_NEXT_END` 表示没有匹配项。格式错误和越界会抛出带上游诊断的 `Error`。

## 原始字节与游标

解析函数接受 `bytes`、`Buffer` 或 `string`。`ByteRange` 按本次输入记录字节偏移和长度，输入由调用方保管。比如解析 `+` 时，`Tag.Present` 为假，`Text.Present` 为真且 `Text.Size` 为零。示例使用 ASCII 方便按下标切片，解析含多字节字符的回复时要保留原始字节。

`atomCursorInit` 和 `atomNext` 用于遍历由空格分隔的词。游标只保存位置和结束标志，每次都传入同一份未修改的输入。错误不会改变旧游标。初次读到 END 时也应保存新游标。`capability` 对未知能力返回零。

## 组装命令

`atomValid` 检查单个词，`sequenceSetValid` 检查序号集合，例如 `1,3:9,*`。`quote` 转义双引号和反斜杠，对控制字符报错。`command` 接受标签、命令、可选参数和行长限制。默认上限为 65536 字节，包含末尾的 CRLF。字节串参数可保留非 UTF-8 内容。两个函数的返回值均由语言管理。

## 结构化数据

`dataNext` 每次返回一层中的一个值。保留线路表示的 `Source` 包含原来的引号或括号，`Value` 已去掉外层标记，仍保留反斜杠转义。NIL 有明确的 `Kind`，其 `Value.Present` 为假。缺省的正文扩展字段 `Kind` 为零。

- `listParse` 提取邮箱属性、分隔符、名称和扩展。`Attributes` 是括号内的范围，`flagCursorInit` 接受带括号的完整列表。
- `statusParse` 和 `eSearchParse` 将属性交给各自的游标。未知属性也能按名称和值读取。`searchCursorInit` 直接接收 SEARCH 文本，末尾的 MODSEQ 与普通序号用 `Kind` 区分。
- `fetchParse` 接收去掉星号的数字响应。当 `NeedMore` 为真时，调用者先单独读取指定字节数的正文，再用 `fetchCursorContinue` 进入下一片段。此时 `fetchNext` 返回 END 只表示本片段结束。以 `Done` 判断整组属性是否结束。
- `bodyParse` 接收完整的 BODY 或 BODYSTRUCTURE 括号值。子部分游标遍历直接子节点，参数游标读取名称和值。上游递归上限为 64。

这些接口的游标都由调用者保存。每次传入同一份完整输入，返回的字段偏移从这份输入的第一个字节起算。游标的 `Position` 是相对内部 `Text` 的位置。续读 FETCH 后，改用新片段作为完整输入。绑定检查范围边界，无法识别等长替换，请在遍历结束前保持内容不变。

## 写入调用方缓冲区

[组装 SELECT 命令](examples/write_command.xl)用 `Imap.quoteWrite` 转义参数，再用 `Imap.commandWrite` 写入命令。[读出带引号的邮箱名](examples/unquote_mailbox.xl)演示 `Imap.stringWrite`。它接受 ATOM、QUOTED 和 NIL，返回解码后的字节数。NIL 和空字符串的长度都可为零，用 `DataView.Kind` 区分。视图须配合同一份原始输入使用，写入区不能与输入重叠。

省略输出缓冲区时查询字节数。写入前调用 `resize`，当前长度至少为查询值加 1。短写抛出原始异常并保留已有字节。需要同时取得所需长度时，导入 `xmail`，在输出缓冲区之后传入可复用的 `xmail.WriteReport.open()` 实例。检查 `hasSize` 和 `size` 后重试，使用完毕调用 `close()`。

## 开发验收

在新的隔离安装目录先执行 `tools/stage_xmail_native.py`，再执行 `tools/stage_ximap_native.py`。两条命令共用 `--sdk`、`--host-include`、`--xrt`、`--package-root`，分别指定新的 `--out` 目录。保留原有运行树。

- `tools/check_ximap.py --xl <编译器> --xrt <XRT仓库> --out <新目录>` 运行安装包测试。加 `--source` 可测试源码。
- `tools/check_ximap_host.py` 使用相同参数和新的输出目录，在静态和动态模式分别运行上游测试。
- `tools/check_ximap_bench.py --xl <编译器> --linkage static --pairs 11 --warm 1000 --out <新目录>` 运行同库手写 C 对照。动态模式改用 `--linkage dynamic` 和新的输出目录。

加 `--workload session` 对照客户端配置、认证参数校验和本机 NOOP 请求。两侧使用相同的本机服务端，计时区间不含连接和退出。`noop` 返回独立响应字节，`noop-summary` 只读取状态与长度，C 对照使用借用视图。`last` 与 `last-summary` 在退出连接且教学服务线程结束后，重复读取最后一条响应，分别对照完整结果与摘要。

当前候选映射 101/101 个函数。未用外部邮箱验证服务商差异，性能及正式交付仍待验收。
