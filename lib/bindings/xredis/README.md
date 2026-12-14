# xredis 命令与回复

从 `import "xredis" as redis` 开始。当前候选使用上游 `xredis_command`、`xredis_reader` 和 `xredis_reply` 三个模块。六个示例均可离线运行，无需 Redis 实例。旧 `redis` 的动态回复接口和在线命令仍在迁移范围内。

## 按顺序练习

1. [PING](examples/ping.xl) 先用 `Command.size(args)` 算出 14 字节，再把 `Buffer` 的可写长度设到 14，写入并逐字节核对结果。
2. [二进制 SET](examples/binary_set.xl) 演示已有足够空间时直接调用 `Command.write(wire, args)`，使用返回值截取有效数据。零字节和换行都属于参数本身。

3. [分段回复](examples/read_reply.xl) 读两段批量字符串，关闭读取器后查询已完成的回复。预期输出 `payload bytes 5`。
4. [连续两条回复](examples/reply_pipeline.xl) 把每次的工作量限定到三个字节，用 `consumed` 推进偏移。预期输出 `sum 83`。
5. [遍历映射](examples/reply_map.xl) 保留重复键，按顺序输出 `k 1` 和 `k 2`。
6. [按事件处理](examples/read_events.xl) 只在回调内读取正文，累计各段长度。预期输出 `payload bytes 5`。

在仓库根目录使用源码候选时，指定包含本包的目录。下面用 PowerShell 保留原有包搜索路径设置。

```powershell
$old = $env:XLANG_PACKAGE_PATH
try {
    $env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/ping.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/binary_set.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/read_reply.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/reply_pipeline.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/reply_map.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/read_events.xl
} finally {
    $env:XLANG_PACKAGE_PATH = $old
}
```

在安装了原生候选的独立工具链中，直接运行 `xl run extlibs/xredis/examples/ping.xl`。预期两例分别输出 `PING 14` 和 `SET 31`。

## 输入、输出与错误

两个静态方法接收 `array<bytes>`，首项是命令名。数组至少包含一项，参数内容可以为空。可选的末尾参数 `count` 默认为 -1，表示全部。指定非负值时，编译器选取至多这么多项，即使请求数超过数组长度也只读取已有项。其他负数由编译器拒绝。

`Buffer(n)` 只预留空间。先用 `resize(n)` 设置可写长度。上游函数只写返回值指定的字节数，不追加终止符，不改动缓冲区剩余部分。容量不足时产生 `RangeError`，错误域为 `xrt.redis`，错误码为 `XREDIS_COMMAND_CAPACITY`。失败时整个缓冲区保持调用前的内容，可以扩容后重试。空数组对应 `XREDIS_COMMAND_ARGUMENT`。另保留上游的溢出与重叠错误码。

两个方法按调用借用输入。编译器固定输入数组并临时构造一张 `xbytesview` 表，记录实际地址和字节数，返回前释放。内联函数将上游布尔状态转换为编译器输出参数所需的整数状态，每次只调用一次原生函数。原生成功路径自身无需分配，xlang 的描述符表有额外成本。

## 每次交付一条完整回复

`ReplyReader.open()` 使用原生默认值。自定义预算时先调用 `ReplyReader.configInit()`，修改嵌套的 `Reader` 值并写回，再传给 `open(config)`。默认使用 RESP3。配置在创建时复制，字节、深度、节点及峰值内存各有上限。

调用 `feed(input, offset)` 时默认从头开始。返回值为可空的 `Reply`，`status` 与 `consumed` 记录刚才的原生调用。后者从本次起点计算，下一次起点要加上它。输入只借用到本次返回。

| 状态 | 下一步 |
| --- | --- |
| `XREDIS_REPLY_MORE` | 保存读取器，传入下一段字节 |
| `XREDIS_REPLY_YIELD` | 本次预算已用完，从未消费的后缀继续 |
| `XREDIS_REPLY_READY` | 取走一条完整回复，剩余字节可继续读取下一条 |
| `XREDIS_REPLY_ERROR` | 捕获异常，检查 `info().Error`、`info().Reader.ErrorOffset` 和 `consumed`，调用 `reset()` 后再读 |

原生调用之前的参数或资源预留失败不会启动解析，原进度保持不变。输入结束后调用 `finish()` 检查是否有不完整的帧。读取器限定在创建线程内使用，用 `close()` 释放。回复在读取器重置或释放后仍然有效。

`reply.info().Root` 是根下标。用 `reply.get(index)` 同时读取节点信息和原始字节的独立副本。零长度时原生视图为空指针，第二项为 `null`，用节点的 `Type` 和 `Flags` 区分空串、空数组和 RESP 的空值。`FirstChild`、`Next` 与 `Attributes` 提供有序遍历，链尾用 `uint64(index) == redis.XREDIS_REPLY_NONE` 判断。双精度转换由 `doubleValue(index)` 延后执行。

对每条回复调用一次 `release()`。普通赋值共享同一引用，`retain()` 取得可单独释放的强引用。跨线程使用时先保留独立引用，再通过同步交接传递它。不得从已释放的对象取得新引用。

## 逐事件读取

`Reader.open(callback)` 或 `Reader.open(config, callback)` 持有回调到关闭。回调可读 `info()`，不能重入 `feed`、`reset`、`finish` 或 `close`。事件仅在回调内有效。`event.data()` 按需复制该段字节。`Reader.feed` 直接返回状态，`consumed` 保留本次已消费数。返回 `XREDIS_READ_PAUSE` 后该事件已交付，必须用未消费的后缀恢复，即使剩下零字节。协议、资源限制或回调失败后丢弃半成品并重置读取器。

## 源码来源

`vendor/xredis.h` 和 `vendor/LICENSE` 是 XRT 的原始合并头和 MIT 许可证。锁定版本为 `4dec969e`，复核 `9d278380` 时产品源码树和两个合并头均未变化。包版本标识用于 xlang 发行格式。
