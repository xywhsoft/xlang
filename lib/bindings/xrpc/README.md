# xrpc 的请求、响应和精确 ID

这十八个例子不需要网络、服务端或外部凭据。使用 `import "xrpc" as rpc` 导入。当前候选支持 ID 比较、待处理请求登记、消息编解码、方法表、同步分派、响应接收、单次及批量调用和双向端点。

1. [比较 ID](examples/id_keys.xl) 分别比较数字、字符串和转义写法。预期输出为 `equal numbers true`、`same as text false`、`escaped text true`。尝试将例子里的数字换成 9007199254740992 和 9007199254740993，观察精确十进制比较。
2. [匹配单条回复](examples/pending_reply.xl) 用数字 42 登记调用，收到 42.0 后按 ID 取出。此时旧令牌不能再次取消它。观察 `reply matched 100` 和 `still pending 0`。
3. [批量匹配](examples/pending_batch.xl) 给一个请求传入三个回复 ID。依次得到 `matched 1`、`repeated in batch` 和 `unknown ID`。将第三个 ID 换成数字 7，比较结果。
4. [识别请求和通知](examples/decode_requests.xl) 读取一批消息，输出 `call "add" id 42` 和 `notification "log"`。把第一项的 ID 改为 null，比较它和省略 ID 的区别。
5. [保存响应](examples/response_snapshot.xl) 关闭解码器以后，仍能从快照读出 `result 9007199254740993`。这个数字没有经过浮点转换。
6. [完整验证后再匹配](examples/receive_reply.xl) 故意给第二项传入 false，观察 `still pending 1`。只发送第一项后得到 `matched user 7`。
7. [编码一条请求](examples/encode_call.xl) 先计算长度，再准备 Buffer，输出 `{"jsonrpc":"2.0","method":"add","params":[2,3],"id":42}`。将 ID 改成带 JSON 引号的字符串，再看结果。
8. [批量编码并解码](examples/encode_requests.xl) 在同一个数组里发送请求和通知。解码后输出 `messages 2` 和 `notification "log"`。试着给第二项加上 ID，观察通知的限制。
9. [响应一次调用](examples/dispatch_reply.xl) 把 ping 交给处理函数，得到 `{"jsonrpc":"2.0","result":"pong","id":42}`。把请求中的 ping 改为 ping2，观察未知方法的错误响应。
10. [批次中的通知](examples/dispatch_batch.xl) 同时处理通知和请求，输出 `notifications 1 replies 1` 和 `[{"jsonrpc":"2.0","result":true,"id":1}]`。把输入换成两个通知，检查第二行是否消失。
11. [取回调用结果](examples/call_reply.xl) 用已匹配的响应完成一次调用，关闭生产者后输出 `42`。将响应中的 ID 改为 8，观察匹配失败。
12. [观察取消](examples/call_cancel_demo.xl) 先请求取消，再由生产者检查。依次输出 `pending true`、`cancelled true` 和 `not sent true`。把 Timeout 改为 0，观察超时和取消同时出现时的结果。
13. [按输入顺序取回一批响应](examples/call_batch_demo.xl) 把逆序的两条响应放回请求、通知、请求的原始顺序，依次输出 `10`、`notification` 和 `20`。尝试把首项索引改为 0，检查重复索引怎样被拒绝。
14. [发送一条通知](examples/duplex_notify.xl) 观察提交、推进、选择、开始和完成五个步骤。输出 `{"jsonrpc":"2.0","method":"tick","params":[1]}` 和 `sent true`。
15. [内存中的两端收发](examples/duplex_exchange.xl) 让客户端发出 ping，服务端离开处理函数后再回复。观察两条消息中的字符串 ID `"1"` 和最后的 `replied true`。将回复 ID 改成数字 1，检查原始 ID 匹配。
16. [唤醒创建线程](examples/duplex_wake.xl) 工作线程先提交再取消。等待线程退出后推进端点，输出 `cancelled true` 和 `not sent true`。尝试去掉取消操作，观察结果何时才能读取。
17. [查找方法](examples/methods_lookup.xl) 将名称登记成方法表，保留一份独立引用并关闭原对象。分别查找带转义的英文、中文和大小写不同的名称，依次输出 `3`、`1`、`2`、`-1`。调整名称数组的顺序，观察返回的下标。
18. [按名称分派](examples/methods_dispatch.xl) 处理原文为 `"p\u0069ng"` 的方法名，回复 `"pong"`。把请求中的方法改成 `status` 会收到 `"ready"`。改成未登记的方法即可观察标准的未找到错误。

在仓库根目录运行源码示例。已安装候选包时，用相同目录下的 xl 运行包内示例即可。

```powershell
$previous = $env:XLANG_PACKAGE_PATH
try {
    $env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/id_keys.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/pending_reply.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/pending_batch.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/decode_requests.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/response_snapshot.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/receive_reply.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/encode_call.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/encode_requests.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/dispatch_reply.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/dispatch_batch.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/call_reply.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/call_cancel_demo.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/call_batch_demo.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/duplex_notify.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/duplex_exchange.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/duplex_wake.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/methods_lookup.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/methods_dispatch.xl
} finally {
    $env:XLANG_PACKAGE_PATH = $previous
}
```

## 保留原始 ID

`Id.keySize(raw)` 接收一个完整 JSON 值的原文，允许字符串、数字和 null。字符串需要保留 JSON 引号。数字按精确十进制值比较，转义字符按解码后的字节比较。缺失 ID 与 null 要分别处理。请求方仍需保存原文以便回显。

用返回的长度调整 Buffer 的可写长度。调用 `Id.keyWrite(output, raw)` 写入比较键，失败时原缓冲区保持不变。比较整个键的字节和长度。键可以包含零字节，只在当前实现中用于比较，请勿作为消息内容发送或长期保存。两个方法都可以在最后传入 `Id.configInit()` 返回并调整过的限制。

## 在一个线程上管理请求

- `Pending.open()` 默认支持 1024 个请求，拥有的存储最多为 2 MiB。可以先调用 `Pending.configInit()` 调整容量和 ID 限制。登记表的默认字符串和键长度上限分别为 256 与 512 字节，低于单独比较 ID 时的 4096 与 8192。
- `table.insert(raw, deadline, user)` 接收原始 ID、同一单调时钟域内的绝对刻度和可选的机器字标记。在两个已验证的 64 位平台上，`c_size` 标记对应上游借用的 User 位值。默认 0 对应 NULL。表只保存标记，不持有语言对象，建议由应用按标记管理自己的数据。
- 插入返回状态和令牌。只在 `XRPC_PENDING_OK` 时使用令牌。重复优先于已满。无效 ID、配置错误和内存不足抛出保留原生诊断的错误。令牌中的序号防止错误地取消复用同一槽位的请求。网络上的旧响应仍可能命中同名新请求，应使用新的线上 ID 或连接代次。
- 手动匹配时，应用先检查消息类型和响应资格，再调用 `takeId(raw)`、`takeToken(token)` 或 `expire(now)`。返回 `XRPC_PENDING_MISSING` 表示没有命中。成功时先移除再返回。相同截止时间按插入顺序处理，最大无符号 64 位值表示永不过期。`takeFirst()` 也可取出永不过期的项，便于关闭前排空。
- `Resolutions.allocate(capacity)` 提供可复用的批量输出区。调用 `takeBatch(ids, -1, output)` 匹配整个数组。任一 ID 无效时都不会从表中移除请求。只有成功后再读 `output.count()` 和 `output.get(index)`，只有 MATCHED 项的 Call 有效。批量结果可在表关闭后继续读取。
- 登记表和批量输出区限创建线程使用，都需要调用 `close()`。关闭登记表不会替调用者执行回调或完成业务请求。

## 解码时保留原文

用 `Decoder.allocate(capacity)` 分配可复用的消息区，容量是一次能处理的最大消息条数。解码器限创建线程使用。调用 `decoder.decode(wire)` 返回状态和文档。也可传入 `Decoder.configInit()` 生成的配置，默认为双向模式，可单独限制请求、响应、深度和字节数。

| 情况 | 应用如何处理 |
|---|---|
| `XRPC_DECODE_DONE` | 用 `document.Count` 遍历 `decoder.get(index)`，再看每条消息的 Kind 和 Reason。空数组产生一条无效消息，Batch 为 false。 |
| `XRPC_DECODE_PARSE_ERROR` | JSON 格式错误，文档计数为零。 |
| `XRPC_RESPONSE_INVALID` | JSON 合法，但文档里至少有一项不符合响应协议。 |
| `XRPC_RESPONSE_PARSE_ERROR` | 读取或接收响应时 JSON 格式错误。 |
| 本地失败 | 配置错误、容量不足、内存不足等直接抛出错误。不能当作对方的协议错误。 |

协议错误保留在解码器内。调用 `decoder.raiseDiagnostic()` 可抛出原生错误。在下一次解码、读取或接收前处理它。单条无效消息的分类直接看 Reason。

`message.Wire` 和 `message.Id.Raw` 等范围均为相对整份输入的字节偏移和长度。用 `Decoder.text(wire, message.Method.Raw)` 提取原文，字符串包含 JSON 引号和转义。范围按值保存，不保留原文。请传回同一份原文，范围检查只能验证边界，不能判断内容是否相同。下一次解码、读取或接收会复用消息区，此前取出的范围值仍可配合原文使用。

## 快照与整批接收

- `decoder.read(wire)` 只验证响应并保存一份不可变快照。`table.receive(wire, decoder, results)` 还会先检查整批 ID 和结果区容量，再一次性移除已匹配的请求。两者都可在末尾传入 `Responses.configInit()` 生成的配置，其中 Decode.Mode 必须为 `XRPC_DECODE_RESPONSES`。
- 只有返回 `XRPC_RESPONSE_DONE` 时才有新快照。调用 `decoder.snapshot()` 取得独立引用。可用 `info()`、`wire()`、`id(index)`、`get(index)` 和 `text(range)` 读取，索引从零开始。文本按需复制。可用 `retain()` 取得另一份引用，安全交给其他线程。每个引用和解码器都要独立调用 `close()`。
- 接收成功后用 `decoder.receiveInfo()` 查看各类计数，按相同索引访问 results 和快照。请求此时已经移除。如果创建独立引用失败，只重试 `snapshot()`。不要重复提交整份响应。快照不会接管 User 标记关联的应用数据。
- 接收失败时请求仍在表内，前一次成功的快照和接收统计保持不变，本次结果区不可用。单独调用 `read` 成功会替换快照并清空接收统计。应用仍需决定哪些连接和响应允许参与匹配。

## 编码时区分原始 JSON 和普通文本

`Encoder.size(...)` 给出精确的字节数。`Encoder.write(output, ...)` 写入已有可写长度的 Buffer 并返回实际字节数，不添加结束符。已有足够空间可跳过 size。write 会独立验证所有输入，失败时不改变输出。用 `output.text(int(written))` 只读出写入部分。

| 参数顺序 | 输入形式 |
|---|---|
| kind | CALL、NOTIFICATION、RESULT 或 ERROR 对应的 `XRPC_MESSAGE_*` 常量 |
| id | 原始 JSON 数字、字符串或 null，通知必须省略 |
| method | 普通方法名，编码器负责引号和转义 |
| params | 可选的原始 JSON 数组或对象 |
| result | 结果消息必须提供的原始 JSON 值 |
| errorCode | 错误消息必须提供的整数值 JSON 数字原文 |
| errorMessage | 普通错误文本，可为空，编码器负责引号和转义 |
| errorData | 可选的原始 JSON 值 |

单条消息可省略尾部未用字段，中间的空位填 `""`。原始 JSON 中的显式 null 写作 `"null"`。最后可传入 batch 控制是否加外层数组，单条默认 false。调整上限时用 `Encoder.configInit()`，填齐全部字段和 batch 后再传入配置。初始化后的默认消息数为 256，输出上限为 1 MiB。

批量时将上表的八个字段分别换成按相同顺序排列的八列数组，之后可传入 count 和 batch。默认 count 为 -1，要求八列等长。非负 count 是上限，只取所有列共有的前缀，最长不超过 count。批量默认 batch 为 true，只有一条消息时才可以设为 false。每批至少一条。请求和通知可以混合，结果和错误可以混合，不能把这两组放进同一个批次。

## 在当前线程处理请求

1. 用 `Dispatcher.allocate(c_size(容量))` 预留一批消息的解码空间。容量包括通知和无效项。在创建它的线程上复用，最后调用 `close()`。嵌套处理另一批输入时另建 Dispatcher，避免覆盖正在读取的消息。
2. 调用 `dispatcher.dispatch(input, handle, emit)`。可在 input 之后加上 `Dispatcher.configInit()` 返回的配置，分别调整 Decode、Reply、MaxReplies 和 MaxOutputBytes。默认最多 256 个回复，整份输出最多 1 MiB。
3. `handle(request, reply)` 收到请求或通知。用 `request.wire()` 取得这一个对象的原文，`request.message()` 的各项偏移从该对象开头算起。id、method 和 params 也可按需单独读取。文本会复制，缺失 ID 返回语言 null，显式 JSON null 返回字符串 `"null"`。方法名带引号，同一个名字可能有多种转义写法。保留的 `rpc.` 方法不会交给处理函数。
4. 已处理时返回 `rpc.HANDLED`。未知方法返回 `rpc.UNHANDLED`，或者把整个处理函数传为 null。负数保留给回调失败。对带 ID 的调用，用 `reply.result(raw)` 返回一个 JSON 值，或用 `reply.error(code, message[, data])` 回复错误。code 是整数的 JSON 原文，message 是普通文本，data 是可选 JSON 原文。每项最多尝试一次。已处理却未回复会产生 Internal error。通知始终没有响应。
5. `emit(item, batch, bytes)` 同步接收一个回复。bytes 只计算单个对象，`item.write(output)` 将其写入 Buffer。调整了 Reply 上限时把同一份 EncodeConfig 传给 write。batch 为 true 时，用逗号拼接对象再加一对方括号。零个回复就没有输出。回调返回 true 表示已接收，false 表示拒收并中止整批。请求、回复和输出对象只在各自回调期间有效。

语法错误会生成一条 Parse error，批内无效项生成 Invalid Request。独立的本地错误可调用 `reply.abort()`，也可传入由 `Diagnostic.state(domain, code, message)` 创建的诊断，或直接传入 catch 捕获的错误。abort 返回 false，分派结束时抛错。传入的诊断仍由调用者关闭。处理函数抛异常也会中止分派，保留原异常。

用 `dispatcher.info()` 检查统计。输入容量、配置或回复数量在处理前被拒绝时，前一次统计保持不变。开始处理后即使失败，统计仍保留实际进度。Invoked 是已调用的处理函数次数，Visited 是已完成的消息数，Replies 和 OutputBytes 只计算接收端已确认的输出，包含批次分隔符。失败时丢弃未完成的输出，已执行的业务操作可能生效，请勿盲目重放。

## 使用方法表

1. 调用 `Methods.configInit()` 获取限制。默认允许 4,096 个方法，单个名称解码后最多 4,096 字节，查找时 JSON 原文最多 24,578 字节。`MaxTotalNameBytes` 和 `MaxOwnedBytes` 分别限制所有名称的总长度和原生索引占用。
2. 调用 `Methods.open(names, names.length, config)` 复制名称。传入解码后的字符串，允许空名和内嵌零字节。重复名称和保留前缀 `rpc.` 将触发错误。建表后修改原数组不影响索引。`info()` 可查看方法数、名称字节数和原生分配字节数。
3. `find(rawMethod)` 接受带引号的完整 JSON 字符串，例如 `request.method()`。匹配时返回原数组从 0 开始的下标，未找到时返回 `-1`，格式错误或超限时抛出异常。查找会解码转义，区分大小写，不进行 Unicode 规范化。这里的返回值是下标，不能与 C 的 `XRPC_METHODS_*` 状态枚举比较。
4. `methods.dispatch(dispatcher, input, handle, emit)` 只为命中的方法调用 `handle(index, request, reply)`。也可以在 `input` 后加一个 `DispatchConfig`。处理器和输出回调只在本次分派中有效。未找到的方法由分派器生成协议错误，未找到的通知不会产生回复。嵌套分派需要另一个 `Dispatcher`。
5. 多个线程可以通过 `retain()` 各自持有同一份只读索引。每个线程单独创建分派器、设置回调并在使用后关闭自己的方法表引用。回调或借用视图不保存在索引里。

在仓库根目录使用 `python tools/check_xrpc_bench.py --xl <xl路径> --out <新目录> --workload methods --linkage static --pairs 9 --warm 1000` 对照建表、查找、未命中、保留引用、分派和读取信息。改用 `dynamic` 和新的输出目录可验证动态链接。

## 管理一次调用

1. 用 `CallFuture.allocate()` 预留一个观察对象，调用 `Call.open(observer)` 取得生产者。需要调整超时时，用 `config = Call.configInit()` 得到原生默认值，修改毫秒数 Timeout，再调用 `Call.open(config, observer)`。保留 Size。默认 5000 毫秒，0 表示立即到期，`XRT_WAIT_FOREVER` 表示无期限。创建失败可复用同一个观察对象，成功后只允许绑定一次。
2. 创建线程独占生产者。其他线程可通过 observer 查询、等待或请求取消。库不会自行发送请求，也不启动线程或定时器。传输首次接受请求字节时调用 `markSent()`。用 `deadline()` 取得单调时钟的绝对秒数，在截止时间或收到取消后调用 `poll()`。其结果为 `XRPC_CALL_PENDING`、`XRPC_CALL_FINISHED` 或 `XRPC_CALL_ALREADY_DONE`。
3. 观察线程可调用 `observer.cancel()` 请求取消。想立即唤醒调用方时，将独立的 `WakeSignal.allocate()` 作为 open 的最后一个参数。用 `signal.waitFor(ms)` 等待取消信号，触发后保持有信号，直到调用 reset()。信号不代表完成，完成也不保证产生信号。用有限等待兼顾截止时间和其他工作。原生 Wake 只发信号，不会执行语言代码。每个成功的生产者独立保活信号，最后一次原生引用释放时归还。调用方仍需关闭自己的句柄。
4. 手动关联 ID 后，用 `finish(status, responses, index[, cause])` 提交响应。成功结果用 `XRPC_CALL_OK`，远端错误用 `XRPC_CALL_REMOTE_ERROR`。其他状态不传响应，索引保持 0。通知必须先标记已发送，再用 `XRPC_CALL_NOTIFY_DONE` 结束。配置、状态或响应不合法会抛出错误，未发布的调用可以更正后重试。已经结束时返回 `XRPC_CALL_ALREADY_DONE`。
5. `observer.waitFor(ms)` 返回等待状态，等待超时不会改变调用。即使 `state()` 为 `XFUTURE_RESOLVED`，也要读 `result().Status` 判断业务结果。Delivery 为 `XRPC_NOT_SENT`、`XRPC_MAY_HAVE_EXECUTED` 或 `XRPC_REPLIED`。截止时间和取消同时可见时超时优先。已验证的响应仍会记录 REPLIED，但这两种停止结果不再保留响应。不要据此自动重发。
6. 观察者未完成时读取结果会抛错。完成后 `responses()` 返回独立的响应引用，没有响应时返回 null。显式诊断可以来自 Diagnostic 或捕获的错误，通过 `raiseCause()` 重新抛出。没有诊断时该方法直接返回。分别关闭响应、生产者和观察者。关闭观察者不取消工作，关闭未完成的生产者会尝试提交 CLOSED，仍遵循超时和取消优先级。

## 管理一批调用

`Call.openBatch(count, observer)` 接受 1 到 65536 个输入项，包含通知。也可以在 count 前面加上配置。按输入顺序准备 `array<c_size>`，通知填 `Call.noIndex()`，其他项填自己已匹配的响应下标。用 `finishBatch(responses, indices)` 完成整批。每条响应必须恰好出现一次。库检查范围和覆盖情况，调用方负责核对 ID 和通知身份。成功后返回的 Count 是输入项数，通过 `observer.index(item)` 分别读取结果映射。状态 `XRPC_CALL_BATCH_DONE` 仍可能包含远端错误。整批超时、取消或失败时所有下标都返回 noIndex。

## 由应用驱动双向端点

`Duplex.open()` 建立客户端端点。`Duplex.host(config, handler)` 还会处理传入的请求。两种形式都可在最后传入 WakeSignal。用 `Duplex.configInit()` 取得默认配置。MaxOperations 计入正在构造的操作，MaxIncoming 限制待回复任务，MaxWork 限制一次 step 的工作量。

1. 用 `call(method, params, timeout, observer)` 或 `notify(...)` 提交。方法名是普通文本，参数使用数组或对象的 JSON 原文，空字符串表示省略。批量调用 `batch(flags, methods, params, -1, timeout, observer)` 逐项读取三个等长数组，flags 中 true 表示通知。普通调用的字符串 ID 由端点生成。
2. 返回 `XRPC_DUPLEX_ACCEPTED` 才会绑定观察者。`XRPC_DUPLEX_OVERLOADED` 表示本次未接收，可以在有余量时重试。`XRPC_DUPLEX_CLOSED` 表示端点正在关闭。`XRPC_DUPLEX_PROTOCOL` 表示协议错误，检查端点状态并停止传输。参数或本地执行错误会抛出异常。
3. 创建线程调用 `step()` 推进，`info().More` 为 true 时继续。等待期间要同时考虑网络输入、信号和 `NextDeadline` 指定的单调时钟绝对秒数。使用信号时先 reset 再检查待办。其他线程可经 `sender()` 取得的入口并发提交或请求关闭。用 `sender.release()` 释放这个入口，`sender.close(reason)` 会关闭整个端点。
4. 用 `next()` 选取一条完整输出。返回 null 说明当前没有消息。有消息时立即取 `selectionToken()`，空选择不会改写上次令牌。首次交给传输前调用 `started(token)`，如失败不得发送。全部字节被接收后才能调用 `sent(token)`。保留输出直到实际发送不再借用它。传输中断时不能把部分发送标成成功。每个输出和每次 `retain()` 都需单独关闭。`wire()` 返回一份有独立生命周期的文本。
5. 用 `receive(input[, context])` 一次提交一条完整消息。Context 是可选二进制上下文。传入响应由库匹配。请求交给 handler。回调参数只在当次有效，读取 input、context 会复制，get 取得的字节范围相对于整个输入。语法错误时 `hasDocument()` 为 false，可以在返回后通过 `raiseDiagnostic()` 查看上一次接收的诊断。主动返回 false 表示未接收工作，抛出的异常原样向外传递。
6. handler 接受请求时保存 `job.token` 和必要数据，返回 true。退出回调后用 `reply(token, wire)` 完成。保持原始 ID、输入顺序和批次形状，跳过通知。全部为通知时传空字符串。回复被拒绝后仍保留任务令牌，关闭会让尚未完成的令牌失效。任务令牌和发送令牌只在各自端点及操作中使用。
7. `close(reason)` 发起关闭，第一个理由生效。停止新的提交，在创建线程推进至 `info().Drained`，再调用 `dispose()` 释放端点。销毁被拒时可以继续推进并重试。独立结果和输出在端点销毁后仍可读取，提前保留它们会占用相应配额。示例中的同步循环只用于本地有限工作，有并发持有者时遵循 More 和 NextDeadline 指示等待。

`vendor/xrpc.h` 和 `vendor/LICENSE` 来自 XRT，构建清单记录具体版本和校验值。
