# xtp

这组练习用 XTP 3.0 在内存中编解码单帧并增量读取字节流和记录。配套包包括 xws 和 xrudp，无需连接服务器。包版本 3.0.0 对应本次协议接入，包 ABI 1 由 xlang 使用。上游没有单独声明这两项版本号，协议版本取自 `XTP_WIRE_VERSION`。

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

`Codec` 的写入方法只编码一个帧。命令为数字时读取 `Header.CommandID`，命令为名称时读取 `command` 字节。普通方法采用空表。数组和键值表方法默认处理全部参数，键与值列必须等长。可选的非负 `limit` 限制处理的前缀，以最短列为界。数组映射会临时分配描述符。列长度不符或分配失败会抛出语言错误。上游编解码错误通过返回码报告，写入失败保留缓冲区。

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

当前使用默认 XRT 分配器。自定义分配器、批量编码、会话和传输操作尚未向语言层开放。
