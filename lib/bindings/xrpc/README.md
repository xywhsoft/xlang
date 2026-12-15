# xrpc 的请求、响应和精确 ID

这八个例子不需要网络、服务端或外部凭据。使用 `import "xrpc" as rpc` 导入。当前候选支持 ID 比较、待处理请求登记、消息编解码和响应接收。服务端分派、异步调用和双向端点仍待接入。

1. [比较 ID](examples/id_keys.xl) 分别比较数字、字符串和转义写法。预期输出为 `equal numbers true`、`same as text false`、`escaped text true`。尝试将例子里的数字换成 9007199254740992 和 9007199254740993，观察精确十进制比较。
2. [匹配单条回复](examples/pending_reply.xl) 用数字 42 登记调用，收到 42.0 后按 ID 取出。此时旧令牌不能再次取消它。观察 `reply matched 100` 和 `still pending 0`。
3. [批量匹配](examples/pending_batch.xl) 给一个请求传入三个回复 ID。依次得到 `matched 1`、`repeated in batch` 和 `unknown ID`。将第三个 ID 换成数字 7，比较结果。
4. [识别请求和通知](examples/decode_requests.xl) 读取一批消息，输出 `call "add" id 42` 和 `notification "log"`。把第一项的 ID 改为 null，比较它和省略 ID 的区别。
5. [保存响应](examples/response_snapshot.xl) 关闭解码器以后，仍能从快照读出 `result 9007199254740993`。这个数字没有经过浮点转换。
6. [完整验证后再匹配](examples/receive_reply.xl) 故意给第二项传入 false，观察 `still pending 1`。只发送第一项后得到 `matched user 7`。
7. [编码一条请求](examples/encode_call.xl) 先计算长度，再准备 Buffer，输出 `{"jsonrpc":"2.0","method":"add","params":[2,3],"id":42}`。将 ID 改成带 JSON 引号的字符串，再看结果。
8. [批量编码并解码](examples/encode_requests.xl) 在同一个数组里发送请求和通知。解码后输出 `messages 2` 和 `notification "log"`。试着给第二项加上 ID，观察通知的限制。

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

`vendor/xrpc.h` 和 `vendor/LICENSE` 来自 XRT，构建清单记录具体版本和校验值。
