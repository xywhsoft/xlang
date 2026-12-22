# xtp

这组练习用 XTP 3.0 在内存中编解码单帧或一批帧、增量读取字节流和记录，处理双向会话，并把消息送到已有的传输层。配套包包括 xws 和 xrudp，网络练习只用本机回环。包版本 3.0.0 对应本次协议接入，包 ABI 1 由 xlang 使用。上游没有单独声明这两项版本号，协议版本取自 `XTP_WIRE_VERSION`。

从安装目录执行 `.\xl.exe run extlibs/xtp/examples/limits.xl`。Linux 下使用 `./xl`。其余练习只需要替换文件名。

1. `limits.xl` 输出 `1048576 64 256`。依次是默认帧字节上限、默认参数上限、协议参数上限。把某项限制改为零会按零处理。
2. `packet.xl` 先测量再写入，读回数字命令，输出 `35 42 true`。把正文改成四个字节，观察帧长增加一。解码时多一个字节会得到 `XTP_E_LENGTH`，少一个得到 `XTP_E_TRUNCATED`。
3. `array.xl` 输出 `true 3`。索引从零开始，零字节也算数据。把索引改成零，观察第一个值的长度。
4. `table.xl` 依次输出 `true 0` 和 `true`。先判断帧能否解码，再区分找到空值和缺少键。把第二个键改成第一个键，检查重复键的错误。
5. [iterate.xl](examples/iterate.xl) 输出 `topic 4` 和 `note 0`。把最后一个值改为三个字节，观察第二行长度如何变化。此例只在取键名时复制所选字节。
6. `delivery.xl` 输出 `256 5 -1`。观察投递配置和接收方的繁忙决定。这个练习只生成配置与决定。
7. [stream.xl](examples/stream.xl) 把 34 字节的帧分两段送入。先打印 `12 0`，第二段到达后打印正文 `hi` 和 `22 1`。改变 `split` 为 1 到 33 之间的数，观察哪次调用能读到正文。
8. [pause.xl](examples/pause.xl) 暂停接收一个完整帧。第一次打印 `0 0`，恢复后重送，打印命令号 `42` 和 `32 1`。把初始的 `ready` 改为真时，应同时去掉暂停断言与重送步骤。
9. [records.xl](examples/records.xl) 在一个字节后结束记录。输出 `true` 和 `1 1 1`，分别核对丢弃原因、已用字节数、本次丢弃数和累计丢弃数。
10. [deadline.xl](examples/deadline.xl) 模拟超时，依次打印 `110`、`true` 和 `true`。把等待上限从 10 改为 20，观察第一个数如何改变。
11. [codec_batch.xl](examples/codec_batch.xl) 一次编码两帧。先打印总长度 `71`，读取器按顺序打印 `hi` 和 `hello`。把第二个正文改成 `b"hello!"`，观察总长度和第二行正文。
12. [lanes.xl](examples/lanes.xl) 在一个会话中先解绑再重绑同一组通道，依次打印 `1 true` 和 `2 true`。留意绑定编号和通道编号的区别。
13. [offer.xl](examples/offer.xl) 先发送一帧中的三个字节，依次打印 `34`、`31` 和 `true`。改成发送四个字节，第二个数就变为 30。
14. [batch.xl](examples/batch.xl) 一次提交两条通知，打印 `2 2 68`。分别是操作数、合并输出的帧数和字节数。打开会话前将 `config.BatchBytes` 改为零，观察后两个数的变化。
15. [answer.xl](examples/answer.xl) 收到编号为 7 的请求，在消息回调内回复。先打印 `ping`，解码应答后打印 `7 pong`。
16. [notify_params.xl](examples/notify_params.xl) 用位置参数发送通知。依次打印 `Tokyo`、`true 0` 和 `true`。把第二项从空字节串改成 `b"sunny"`，观察空值和缺失项的区别。
17. [reply_params.xl](examples/reply_params.xl) 用两个内存会话查询天气。服务端按键读取城市并打印 `Tokyo`，客户端从应答正文和单位参数读出 `18 C`。把请求中的城市改为 `b"Paris"`，比较两行输出。温度使用示例值。
18. [mixed_batch.xl](examples/mixed_batch.xl) 同一批里分别按位置和按键传参。先打印 `2 2 96`，再按顺序打印 `sunny` 和 `Tokyo`。把位置参数改成 `b"rain"`，观察总字节数。
19. [writer.xl](examples/writer.xl) 限制每块最多八字节。先打印四次 `8` 和一次 `2`，最后打印 `34 1`。将每块上限改为 17，观察写入次数。
20. [operation_deadline.xl](examples/operation_deadline.xl) 让请求在发出前超时。打印 `20` 和 `true true`。这次期限约束一次请求，与第十个例子的接收期限不同。

21. [ws_fragments.xl](examples/ws_fragments.xl) 用一条二进制消息的两个分片模拟 WebSocket 输入。依次打印 `7`、命令号 `42`、`25 1` 和 `false`。把首次读取长度从 7 改为 10，观察剩余字节数。
22. [tls_preferences.xl](examples/tls_preferences.xl) 用原生偏好创建标准库的 `TlsPolicy`，打印 `true 2` 和 `1`。这里只构造策略，不建立连接。
23. [rudp_stream.xl](examples/rudp_stream.xl) 复用 [XRUDP 的双端握手](../xrudp/examples/fixtures/session_pair.xl)，打印排队的帧数和字节数 `1 34`，对端解码后打印命令号 `7`。在调用 `poll` 前检查队列，观察什么时候才真正生成报文。

24. [tcp_stream.xl](examples/tcp_stream.xl) 在本机发送一帧，输出接收字节数、完成帧数和写入调用次数 `34 1 5`。把 `ChunkBytes` 从 8 改为 16，再看前两项是否变化。
25. [tls_stream.xl](examples/tls_stream.xl) 在本机完成 TLS 握手并发送一帧通知，输出 `34 1 5`。把 `ChunkBytes` 从 8 改为 16，观察写入次数如何变化。示例内置公开的教学证书和固定验证时间，只用于本机练习。
26. [resume_lane.xl](examples/resume_lane.xl) 一次送入两条通知，收下第一条后暂停。调用 `Session.resume` 恢复原绑定上的通道，只重送未消费的后缀，收到流末尾时调用 `Session.finish`。依次输出 `34 1`、`34 2`、`end`。
27. [interop/ws_write.xl](examples/interop/ws_write.xl) 是选修课。另需安装 `xws-client`、`xhttp-client`、`xhttp-policy` 和 `xhttp`。使用本机回环建立 WebSocket 连接，协商 `xtp.v3`，发送一条二进制记录。输出 `11 34`。把正文从 `hi` 改成 `hello`，观察第二个数的变化。

`Codec.encode`、`encodeArray` 和 `encodeTable` 每次编码一帧。命令为数字时读取 `Header.CommandID`，命令为名称时读取 `command` 字节。普通方法采用空表。数组和键值表方法默认处理全部参数，键与值列必须等长。可选的非负 `limit` 限制处理的前缀，以最短列为界。数组映射会临时分配描述符。列长度不符或分配失败会抛出语言错误。上游编解码错误通过返回码报告，写入失败保留缓冲区。

`encodeSizeBatch` 测量一批帧的总字节数，`encodeBatch` 把它们连续写入同一个缓冲区。头部、命令名和正文三列一一对应，数字命令的命令名用空字节串占位。两次调用之间保持输入不变。超出 `MaxBatch`、容量不足或任一帧非法时，原生写入会在改动缓冲区前失败。可把成功写入的字节流交给 `Reader` 逐帧处理。

`Frame` 只保存值和相对原输入的字节范围。查询时传入当前完整帧，`paramAt` 和 `paramFind` 会重新解码。请先判断第一个结果等于 `XTP_OK`，再判断第二个结果是否为 `XTP_PARAM_FOUND`。只对同一份未变化的输入使用这些范围。`Codec.slice` 会检查范围并复制为独立的字节串。

## 一次解码，多次读取

`Codec.visit(config, input, callback)` 接收一帧 `bytes` 或 `Buffer`。解码成功才同步调用 `callback`，解码错误直接返回 XTP 结果码。在回调内可用 `frame.info()` 读取帧头和范围，用 `commandIsName` 比较命令名。这里的 `frame.paramAt` 和 `frame.paramFind` 直接查询同一次解码的结果，分别按索引和表键读取。索引查找为常数时间，表键查找按顺序比较。

`frame.params` 每次调用都从头建立独立游标。`next()` 返回状态和 `ParamEntry`。只在 `XTP_PARAM_FOUND` 时读取条目，遇到 `XTP_PARAM_MISSING` 结束。数组条目的 `HasKey` 为假。键和值是相对于原始整帧的字节范围。可用 `Codec.slice(input, part)` 取出独立字节，无需先把整个缓冲区转成 `bytes`。

迭代器的有效期止于内层回调，帧视图的有效期止于外层回调。退出时即使抛错也会结束借用。访问期间同一个 `Buffer` 不能写入或改变大小。回调结束后要继续使用范围，必须保证输入的内容没有变化。

## 增量读取

用 `Reader.configInit()` 设置限制，然后调用 `Reader.open(config, onFrame, onDrop)`。`onFrame` 必填，`onDrop` 可以省略。读取器复制配置并保留回调。配置不合法或创建失败会抛错。请在创建线程上使用读取器并在 `finally` 中关闭。回调内可通过 `ReaderView.info()` 查询状态。不要在回调内关闭读取器或递归驱动它。回调中的读取器视图和帧视图只在本次调用期间有效。

`input(data, recordEnd, nowUs)` 和 `inputRange(data, offset, count, recordEnd, nowUs)` 均返回状态和本轮进度。`data` 可用 `bytes` 或 `Buffer`，按范围输入无需复制后缀。流模式保持 `recordEnd=false`。记录模式只在本次数据到达记录末尾时传真。时间单位是微秒，使用同一单调时钟。分片组成的帧可能借用读取器自身的存储，回调内请用 `frame.slice(span)` 保存所需内容。

| 状态 | 下一步 |
| --- | --- |
| `XTP_OK` | 已到帧边界，可以继续送入数据。 |
| `XTP_MORE` | 帧不完整，等待下一段。 |
| `XTP_AGAIN` | 本轮预算用完，按 `Used` 推进后继续。有未消费的后缀时沿用相同的记录结束标志。 |
| `XTP_PAUSED` | 先 `resume()`。若有未消费的后缀，重新送入该后缀。若数据已全部消费，调用 `drive(nowUs)` 处理内部帧。 |
| `XTP_DROPPED` | 查看丢弃原因和计数。读取器仍可继续接收。 |
| `XTP_CLOSED` | 回调选择了 `XTP_FLOW_STOP`，当前帧已消费。 |
| `XTP_END` | 已结束输入。空输入不会主动触发此状态，用 `finish(nowUs)` 报告流结束。 |

回调返回 `XTP_FLOW_ACCEPT` 表示接收，返回 `XTP_FLOW_PAUSE` 时应尚未产生业务效果，因为同一帧可能再次到达。没有新数据时，`drive(nowUs)` 会处理超时和已缓存的完整帧，同时返回下一次截止时间。零表示没有定时截止时间。

负值表示错误。遇到无效参数时请检查输入范围、模式和时间。持续失败时查看 `info()` 返回的 `Failure`。如果内存不足或回调抛错导致拿不到返回元组，可以在下一次输入前读取 `lastProgress()`。它保存上一次进入原生读取器并通过参数检查的输入进度。无效参数和 `drive` 不会覆盖它。它不代表业务回调已经成功。只在确认新流或可信边界后调用 `reset()`。成功重置会清空计数和上次输入进度，仍需保持时间单调。

## 会话与发送

`Session.configInit()` 返回上游默认配置。用 `Session.open(config, onMessage, onComplete, onFault)` 创建会话。只有消息回调是必填的。会话不启动线程，也不管理连接。请由同一创建线程串行调用它。例子中的 `bind(false, true, nowUs, lanes)` 明确允许本地内存练习使用明文。绑定会复制通道配置。宿主负责确认实际连接的身份，不能把本地示例中的明文例外带到网络服务。

输入用 `input` 或 `inputRange`，传入当前绑定编号和通道编号。分片、记录边界和暂停的处理与读取器一致。消息回调返回 `Delivery.accept()`、`busy()`、`reject(status)` 或 `pause()`。只有收到请求才能使用 `info().Request` 回复。成功回复后应返回接收决定，同一请求令牌只能成功回复一次。要在回调外保存数据，请取出 `info()` 值或用 `body()`、`packet()` 等显式复制字节。不要保存回调视图。

`submit` 提交一条消息。命令由 `Message` 的类型字段和名称字节共同确定。提交成功时会话已复制所需内容。批量提交的消息、名称、正文和选项四列默认需要等长。可选的非负 `count` 最多取最短列的可用前缀。全部提交成功后再读取 `Operations.Entries` 的前 `Count` 项。操作令牌、请求令牌和发送凭据都应原样保存，不能互换。

`submitArray` 和 `replyArray` 在时间参数后接一列值。`submitTable` 和 `replyTable` 接键和值两列。四个方法在 `Session` 与回调的 `SessionView` 上都可用。末尾的 `limit` 和编解码的规则相同。两列默认需要等长，非负上限只处理共同前缀。参数描述符只在调用期间有效。成功后可修改原数组。无参数时使用 `submit` 或 `reply`。

在消息和完成回调中，可直接对当前视图调用 `paramAt`、`paramFind` 和 `params`，无需先取出整帧再解码。先判断返回码。只有 `XTP_PARAM_FOUND` 表示找到了值，长度可以为零。缺失项返回 `XTP_PARAM_MISSING`，对位置参数按键查找返回 `XTP_PARAM_WRONG_MODE`。范围只对应当前帧。用同一视图的 `slice` 复制选中的字节。迭代游标在内层回调结束时失效，消息和完成视图在各自的外层回调结束时失效。

### 同一批中的不同参数

`Codec.encodeSizeBatchParams`、`Codec.encodeBatchParams` 和 `submitBatchParams` 共用以下参数规则。每行多一个 `ParamRange`，用 `Kind` 选择来源。`Offset` 从零开始，以条目数计。`Count` 是本行使用的条目数。

| 参数类型 | 数据来源 | 示例 |
| --- | --- | --- |
| `XTP_PARAMS_ARRAY` | 位置参数列 `values` | 偏移 1，数量 2，取第 2、3 个值 |
| `XTP_PARAMS_TABLE` | 键列 `keys` 与对应的值列 `fields` | 偏移 0，数量 1，取第一对键和值 |

先传消息或帧的各列、范围列和行数 `count`，再传 `values` 和 `valueCount`，最后传 `keys`、`fields` 与可选的 `fieldCount`。三个计数分别限制对应列的前缀，`-1` 表示全取。未用到的列可以传空数组。范围超过选中的前缀会返回 `XTP_E_ARGUMENT`。不要用两个单条提交来模拟原子批量操作。批量提交遇到错误时没有消息入队，可修正输入后重试。

### 发送进度

`output` 返回状态、发送信息和一份独立的字节副本。没有可用数据时返回 `XTP_AGAIN` 和空引用。按下层实际接收的字节数调用 `advance`。记录通道只允许整条接受或不接受。若使用 `drain`，写入回调要先用 `accepted.report(n)` 报告已接收的前缀，再返回实际写入状态。回调期间不得重入会话。`view.size()` 只读取长度，`view.data()` 会复制本次提供的数据。若抛出异常，可查询 `lastWrite()`。已确认的进度不会因为异常撤销。

会话区分关闭协议和释放资源。调用 `close(nowUs)`，若返回 `XTP_AGAIN` 则继续关闭或调用 `drive`。等到 `XTP_CLOSED` 再调用 `release()`。关闭仍可能产生完成回调。消息、完成和故障回调中可以请求关闭，返回后由外层继续处理。回调中抛错时仍应核对当前状态与进度。

可选的可靠投递使用 `bindDelivery`，要求宿主已验证身份和投递证明。不要把测试中的模拟数据用于实际连接。会话默认关闭此功能。启用时还需设置有效期、重试间隔、容量和操作期限。

目前支持默认 XRT 分配器。没有开放原生用户指针。

## 传输适配

### 按一条 WebSocket 消息读取记录

每个会话和可靠记录通道分别准备一个 `WsInput`，填入绑定编号和通道号，保持 `Active` 为假。可靠记录通道的 `RecordLimit` 必须至少达到会话的 `MaxResponseBytes`。在消息开始时调用 `wsBegin`，传入实际收到的操作码，只接收二进制消息。这个游标是值类型，只记录绑定、通道和活动状态。每次调用都在当前会话上进行。不要在不同会话之间交换游标，重绑后也要更换游标。

保留 `wsBegin` 和 `wsEnd` 返回的新游标。中间的分片用 `wsData` 或 `wsDataRange` 送入。按返回的 `Used` 推进。遇到 `XTP_PAUSED` 时先恢复对应通道，遇到 `XTP_AGAIN` 时另安排一轮，保留未消费的后缀。等数据处理完毕才调用 `wsEnd`。若在暂停时提前结束，上游会记住这个边界，恢复后再提供剩余数据会导致致命的状态错误。若结束时仍有未处理的内部数据，则在恢复或驱动后用仍处于活动状态的游标继续结束。只有确认本条消息结束后才处理下一条。

### 在 WebSocket 连接回调中写入

在创建会话的线程调用 `output`，把同一次返回的发送信息和独立字节副本交给连接所属工作线程。进入连接回调后，调用 `Session.wsWrite(connection, info, data)` 写入一整条可靠记录。需要已经协商 `xtp.v3` 的连接。不要拆开字节，也不要跨线程传递会话或在回调外保存连接视图。

将返回码和接受字节数传回会话的创建线程，再对原凭据调用 `advance`。在得到结果前保持会话状态不变。若暂时无法写入，保留未发送的记录，在下一次可写时重试。永久失败时应由宿主处理连接和绑定。练习中对端读取并解码帧，方便核对发送结果。底层接受数据并不保证对端已处理该消息。

### 读取 TLS 偏好

`Session.tlsPolicyInit()` 将上游静态列表转换为独立的枚举值。每组只使用计数范围内的条目。传入 `true` 时只读取 `Ciphers[0]`。标准库的 `TlsPolicy.fromPreferences` 还会创建自己的策略对象。配置偏好不会替宿主设置 ALPN、身份与验证参数。

### 通过 TLS 发送

先完成 TLS 1.3 握手，协商 `xtp/3` 和 XTP 支持的 ChaCha20-Poly1305 或 AES-128-GCM 套件。在可靠字节流通道上调用 `session.drainTls(lane, stream, nowUs)`，也可在时间参数前传入 `WriteBudget`。自定义写入回调使用 `return view.writeTls(stream, accepted)`。视图和计数对象只在本次回调中有效。TLS 流留给调用方关闭。

检查返回码和进度。`XTP_AGAIN` 时保留已接受的前缀并继续排空。记录通道或非可靠通道返回 `XTP_E_ARGUMENT`。协商了其他协议时返回 `XTP_E_STATE`，尚未接受任何字节的帧可以换到合适的流再发送。已关闭的语言句柄会触发错误。不要将一帧已经部分写出的剩余字节直接发送到新连接。

用 `python tools/check_xtp_bench.py --xl <xl路径> --out <新目录> --workload tls --linkage static --pairs 9 --warm 128` 测试已安装的原生包。再用 `dynamic` 和另一个输出目录复验。`tls` 和 `tlsCallback` 的 C 对照直接在网络线程计时。`tlsDispatch` 和 `tlsCallbackDispatch` 的 C 对照从调用线程走同一同步适配器。`tlsReject` 和 `tlsCallbackReject` 检查记录通道拒绝路径。

### 通过 TCP 发送

使用已连接的 `TcpStream` 和可靠字节流通道。调用 `drainTcp(lane, stream, nowUs)`，也可在时间参数前传入 `WriteBudget`。本次调用结束后释放对流的借用，连接仍归调用方管理。检查进度中的字节数和完成帧数。返回 `XTP_AGAIN` 时已接收的前缀仍有效，下一次继续排空即可，请勿重新提交整条消息。

自定义 `drain` 写入回调可以直接返回 `view.writeTcp(stream, accepted)`。传入本次回调的接收计数对象，保持原生写入结果。记录通道会被拒绝。已关闭的流会触发错误，发送前请确认流仍可用。

### 将发送队列交给 XRUDP

使用已完成认证和会话移交的 `xrudp.Session`。调用 `drainRudp(lane, transport, streamID, channelID, nowUs)` 直接把原生写入函数交给 XTP。也可在时间参数前传入 `WriteBudget`。可靠字节流的 `streamID` 为零时选流 1。不可靠记录需要已配置的数据报通道，且只能是一整条通知。超过当前数据报上限时，检查 `XTP_DROPPED`、本轮 `Dropped` 和完成原因。不要自动改为字节流重发。

若宿主已经在用 `drain`，也可在写入回调内调用 `view.writeRudp(transport, streamID, channelID, nowUs, accepted)`。传入同一次回调的接收计数对象，直接返回写入状态，不要再覆盖计数。两种方式都借用传输对象。会话不代管连接。宿主仍需在有工作或定时到期时调用 XRUDP 的 `poll`，并按输入类型分发收到的字节或完整数据报。
