# xrpc 的请求 ID 和待处理调用

这三个例子不需要网络、服务端或外部凭据。使用 `import "xrpc" as rpc` 导入。当前候选提供 ID 比较和待处理请求登记表。完整消息编解码、分派、应答和双向端点仍待接入。

1. [比较 ID](examples/id_keys.xl) 分别比较数字、字符串和转义写法。预期输出为 `equal numbers true`、`same as text false`、`escaped text true`。尝试将例子里的数字换成 9007199254740992 和 9007199254740993，观察精确十进制比较。
2. [匹配单条回复](examples/pending_reply.xl) 用数字 42 登记调用，收到 42.0 后按 ID 取出。此时旧令牌不能再次取消它。观察 `reply matched 100` 和 `still pending 0`。
3. [批量匹配](examples/pending_batch.xl) 给一个请求传入三个回复 ID。依次得到 `matched 1`、`repeated in batch` 和 `unknown ID`。将第三个 ID 换成数字 7，比较结果。

在仓库根目录运行源码示例。已安装候选包时，用相同目录下的 xl 运行包内示例即可。

```powershell
$previous = $env:XLANG_PACKAGE_PATH
try {
    $env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/id_keys.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/pending_reply.xl
    ./release/win_x64/xl.exe run lib/bindings/xrpc/examples/pending_batch.xl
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
- 应用先检查消息类型和响应资格，再调用 `takeId(raw)`、`takeToken(token)` 或 `expire(now)`。返回 `XRPC_PENDING_MISSING` 表示没有命中。成功时先移除再返回。相同截止时间按插入顺序处理，最大无符号 64 位值表示永不过期。`takeFirst()` 也可取出永不过期的项，便于关闭前排空。
- `Resolutions.allocate(capacity)` 提供可复用的批量输出区。调用 `takeBatch(ids, -1, output)` 匹配整个数组。任一 ID 无效时都不会从表中移除请求。只有成功后再读 `output.count()` 和 `output.get(index)`，只有 MATCHED 项的 Call 有效。批量结果可在表关闭后继续读取。
- 登记表和批量输出区限创建线程使用，都需要调用 `close()`。关闭登记表不会替调用者执行回调或完成业务请求。

`vendor/xrpc.h` 和 `vendor/LICENSE` 来自 XRT，构建清单记录具体版本和校验值。
