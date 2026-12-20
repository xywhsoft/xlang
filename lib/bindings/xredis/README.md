# xredis 命令、回复、发布订阅、客户端与连接池

从 `import "xredis" as redis` 开始。40 个示例都无需安装 Redis。第 1 至 8 课、第 19、22、24、28 至 31 课和 38 至 39 课只处理内存中的数据。第 25 课只模拟种子连接失败。第 32 课只检查授权。第 34 课通过零超时观察两个调用方共用一次刷新。第 36 课拒绝访问种子节点，演示命令超时。其他示例在本机回环地址分配临时端口。先学命令和回复，再练习辨认推送消息、建立和复用连接，接着学习订阅消息和断线重连，随后处理缓存失效、检查服务角色，然后通过 Sentinel 发现主节点并跟随切换，最后从键的槽号找到集群中的目标节点，复用连接池、刷新集群快照，再让客户端自动完成路由。使用旧 `redis` 的程序可先看第 38 至 40 课。

[本地 PING](examples/client_ping.xl) 先检查默认值，再为这条 TCP 连接分别设置发送和接收缓冲区。XRT 2.1 的 `config.Stream.SendBuffer` 和 `config.Stream.ReceiveBuffer` 均以字节为单位，某个方向为零时继承引擎对该方向的设置。

## 按顺序练习

1. [PING](examples/ping.xl) 先用 `Command.size(args)` 算出 14 字节，再把 `Buffer` 的可写长度设到 14，写入并逐字节核对结果。
2. [二进制 SET](examples/binary_set.xl) 演示已有足够空间时直接调用 `Command.write(wire, args)`，使用返回值截取有效数据。零字节和换行都属于参数本身。

3. [分段回复](examples/read_reply.xl) 读两段批量字符串，关闭读取器后查询已完成的回复。预期输出 `payload bytes 5`。
4. [连续两条回复](examples/reply_pipeline.xl) 把每次的工作量限定到三个字节，用 `consumed` 推进偏移。预期输出 `sum 83`。
5. [遍历映射](examples/reply_map.xl) 保留重复键，按顺序输出 `k 1` 和 `k 2`。
6. [按事件处理](examples/read_events.xl) 只在回调内读取正文，累计各段长度。预期输出 `payload bytes 5`。
7. [订阅天气频道](examples/pubsub_message.xl) 编码 `SUBSCRIBE weather`，把一条模拟的 RESP3 推送分成频道和正文，输出 `weather rain`。
8. [辨认 PING 回复](examples/pubsub_ping.xl) 区分无参数和显式空参数。预期分两行输出 `PING -> PONG` 和 `echo bytes 0`。
9. [发送 PING](examples/client_ping.xl) 异步提交一条命令，分段接收并核对请求，返回回复。清空请求后继续读取回复，输出 `PING -> PONG`。
10. [协商 RESP3](examples/client_hello.xl) 校验握手命令，返回含服务名、版本和协议号的映射，读取协商结果并输出 `HELLO 3`。
11. [按域名连接](examples/dial_localhost.xl) 用标准库解析 `localhost`，限定 IPv4，使用 RESP2 收发 PING。预期输出 `localhost PING succeeded`。
12. [执行事务](examples/transaction.xl) 用 MULTI、PING、EXEC 看清提交、排队与执行的区别。预期输出 `EXEC returned PONG`。
13. [放弃 WATCH](examples/watch.xl) 观察 UNWATCH 的清理完成信号，随后在原连接上发送 PING。预期输出 `WATCH closed and reusable`。
14. [验证 TLS 对端](examples/tls_localhost.xl) 在本机建立 TLS 连接，等待 HELLO 回复后才报告就绪。预期输出 `verified localhost HELLO 3`。保留示例旁的 `fixtures` 目录，教学 CA、私钥与固定校验时间仅供本机练习。
15. [借出与归还](examples/pool_lease.xl) 用同一条连接先后取得两次独占租约。观察 `returnToPool()` 与 `closed()` 的先后关系。预期输出 `one connection, two leases`。
16. [共享连接](examples/shared_pool.xl) 先后提交 PING 和 ECHO，先等第二个结果，再检查两个回复。预期输出 `shared PING and ECHO completed`。
17. [自动补连](examples/pool_refill.xl) 把第 15 课的归还改为中止。再次借出时，连接池仍只有一个槽位，累计已连通两条连接。预期输出 `one slot, two connections`。
18. [接收天气消息](examples/subscriber_weather.xl) 把第 7 课的内存示例换成真实回环连接。等待订阅确认，再检查可读通知并从推送队列取得消息，输出 `weather rain`。
19. [离线记录订阅](examples/subscriptions.xl) 把重复的天气频道合并为一项，保留快照后再添加新闻频道。依次输出 `first channel weather` 和 `channels now 2`。
20. [在新连接上恢复订阅](examples/subscription_replay.xl) 用第 19 课的集合保存天气频道，在新连接上发送订阅，等待确认后核对版本。输出 `restored 1`。
21. [断线后自动重连](examples/subscription_session.xl) 在本机主动断开一次连接。会话用同一份清单重新订阅。依次输出 `generation 1 revision 1` 和 `generation 2 revision 1`。
22. [读出失效键](examples/tracking_keys.xl) 遍历一条推送中的两个键。第一个键内含零字节，第二个键为空。依次输出 `invalidate key bytes 3` 和 `invalidate key bytes 0`。
23. [按接收顺序丢弃旧值](examples/tracking_sequence.xl) 先取推送，再取查询结果。比较同一连接的序号，输出 `reply 1 invalidation 2` 和 `discard old value`。
24. [查看副本](examples/role_replicas.xl) 从一条 ROLE 回复读出主节点的复制偏移量，再逐项查看副本。输出 `primary offset 12` 和 `replica port 6380 offset 11`。
25. [选择下一个种子](examples/sentinel_seeds.xl) 第一个种子不可达，第二个认证失败。观察为什么只尝试了三个种子中的两个，最后输出 `stopped after 2 seeds`。
26. [移交已验证的连接](examples/sentinel_handoff.xl) 用本地对端分别扮演 Sentinel 和主节点。输出 `verified primary port 6379` 后关闭发现对象，在接管的连接上执行 PING。
27. [跟随主节点切换](examples/sentinel_switch.xl) 事件里的端口是 2222。观察池重新发现并验证的地址，输出 `generation 1 port 6101` 和 `generation 2 port 6102`。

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
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/pubsub_message.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/pubsub_ping.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/client_ping.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/client_hello.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/dial_localhost.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/transaction.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/watch.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/tls_localhost.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/pool_lease.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/shared_pool.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/pool_refill.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/subscriber_weather.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/subscriptions.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/subscription_replay.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/subscription_session.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/tracking_keys.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/tracking_sequence.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/role_replicas.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/sentinel_seeds.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/sentinel_handoff.xl
    ./release/win_x64/xl.exe run lib/bindings/xredis/examples/sentinel_switch.xl
} finally {
    $env:XLANG_PACKAGE_PATH = $old
}
```

在安装了原生候选的独立工具链中，直接运行 `xl run extlibs/xredis/examples/ping.xl`。预期两例分别输出 `PING 14` 和 `SET 31`。
28. [计算键的槽号](examples/cluster_tags.xl) 比较两个业务键。花括号里的内容相同，两个键都在槽 15880。再看空标签为什么使整个键参与计算。
29. [读懂重定向](examples/cluster_redirect.xl) 区分 MOVED 和 ASK。从地址中读出端口，识别省略主机的情况。
30. [查找主节点](examples/cluster_shards.xl) 读取一条 SHARDS 回复，查槽 15880 和槽 1。观察命中与空缺时的返回值。
31. [在发包前检查目标](examples/cluster_policy.xl) 用 SLOTS 回复创建路由。地址没有列入允许连接的清单时，回调拒绝提供池，最终发送次数为 0。
32. [检查节点权限](examples/cluster_permissions.xl) 给同一端点传入两个时间预算。剩余时间为 0 时跳过授权，给足时间后拒绝该地址。观察 `denied 1 created 0`。
33. [跨槽复用节点池](examples/cluster_reuse.xl) 本地监听器模拟目标节点。第一次查槽 42，释放池引用后再查槽 43。输出 `created 1 hits 1`，说明只创建了一个池。
34. [共用一次刷新](examples/cluster_coalesce.xl) 让两个请求共用一次刷新。观察 `started 1 joined 1` 和 `both timed out`，确认两个调用方共用原来的截止时间。
35. [保留集群快照](examples/cluster_snapshot.xl) 本地监听器答复一次 CLUSTER SLOTS 查询。释放请求和刷新协调器后，仍可读取 `generation 1 port 6379` 和 `assigned slots 16384`。
36. [区分等待和执行结果](examples/cluster_managed.xl) 用零超时提交一次 GET。观察 `accepted` 和 `timed out before routing`，理解为什么等待成功时命令仍可能超时。
37. [在第一张地图发布前提交 GET](examples/cluster_bootstrap.xl) 用本地监听器依次答复 SLOTS 和 GET。工作线程自动完成路由，输出 `map generation 1` 和 `color is blue`。试着把返回值和断言中的 blue 改为 gold。

38. [混用文本和二进制参数](examples/compat_arguments.xl) 从文本 GET 开始，用含零字节的封面数据构造 SET，输出 `cover bytes 3`。
39. [分开读取多条回复](examples/compat_replies.xl) 区分空值和空字符串，把未读完的整数和下一段拼起来，输出 `answer 42`。
40. [使用已有的 TCP 连接](examples/compat_stream.xl) 在本机启动只回答一次 GET 的对端，输出 `color blue`。

## 从 redis 迁移

在使用旧包的文件中把导入改为 `import xredis as redis`，保留原来的 `redis.` 调用。需要在包搜索路径中安装或提供 `xredis`。这一步不会更改其他项目导入的包。

- `encode(args)` 把字符串数组写成 RESP2 文本。参数含任意字节时使用 `encodeBytes(args)`，返回由调用方持有的 `Buffer`。参数数量为 1 至 100000，编码后最多 64 MiB。
- `isComplete(text)` 和 `isCompleteBytes(data)` 判断首条回复是否完整。字节版接受 `Buffer` 或 `bytes`。未到齐时返回 false，格式错误时抛出 `ValueError`。
- `decode(text)` 和 `decodeBytes(data)` 返回含 `value` 和 `rest` 的回复对象。每个值都有 `type` 和 `value`，数组的每个子项也保留类型。文本、批量字符串和余量遇到无效 UTF-8 时返回 `bytes`。一帧最多 64 层、100000 个值，输入总长最多 64 MiB。
- `command(stream, args, timeoutMs = 5000, maxReplyBytes = 67108864)` 在已有的 `TcpStream` 上顺序收发，每次只允许一条在途命令。可用 `get`、`set`、`exists`、`incr` 和 `del` 简写。对端返回一条完整的错误回复时抛出异常，连接仍可继续使用。超时、半帧断线、格式错误、同一缓冲区多出回复或超出限制会中止连接。正常关闭由调用方负责。

采用 RESP3、推送、并行请求或连接池的程序可直接使用下文的类型化接口。

### 复验迁移代码

有旧包及其测试目录时，可在仓库根目录运行以下命令。请为每次运行指定一个尚未创建的输出目录。

```shell
python tools/check_xredis_compat.py --xl release/win_x64/xl.exe --legacy release/win_x64/extlibs/redis --out build/redis-comparison
```

脚本把旧版 6 项测试和 4 个教学程序分别用原导入和新导入编译运行。它还用旧测试包的独立 Python 解析器对照新实现，检查逐字节输入及缓冲区地址变化。没有旧包时可以运行当前包内的 `compat_contract`、`compat_commands`、`compat_allocations` 三个测试。

性能对照用 `tools/check_xredis_bench.py --workload compat`。C 端持有三个参数视图，xlang 端从调用方的参数数组出发，两端均创建并释放输出。兼容接口的参数转换和结果包装仍有额外分配。已有字节数组、需复用输出缓冲区时可用 `Command.size` 和 `Command.write`。

## 输入、输出与错误

两个静态方法接收 `array<bytes>`，首项是命令名。数组至少包含一项，参数内容可以为空。可选的末尾参数 `count` 默认为 -1，表示全部。指定非负值时，编译器选取至多这么多项，即使请求数超过数组长度也只读取已有项。其他负数由编译器拒绝。

`Buffer(n)` 只预留空间。先用 `resize(n)` 设置可写长度。上游函数只写返回值指定的字节数，不追加终止符，不改动缓冲区剩余部分。容量不足时产生 `RangeError`，错误域为 `xrt.redis`，错误码为 `XREDIS_COMMAND_CAPACITY`。失败时整个缓冲区保持调用前的内容，可以扩容后重试。空数组对应 `XREDIS_COMMAND_ARGUMENT`。另保留上游的溢出与重叠错误码。

两个方法按调用借用输入。编译器固定输入数组并临时构造一张 `xbytesview` 表，记录实际地址和字节数，返回前释放。内联函数将上游布尔状态转换为编译器输出参数所需的整数状态，每次只调用一次原生函数。原生成功路径自身无需分配，xlang 的描述符表有额外成本。

## 订阅命令与推送消息

`PubSub.commandSize(op, names)` 和 `PubSub.commandWrite(wire, op, names)` 用常量指定命令，数组只放名称或 PING 参数。订阅频道、模式或分片频道时传 1 至 1024 个名称。对应退订命令接受空数组，表示退订这一类的所有名称。PING 允许零个或一个参数。这些方法仅编码，不建立连接或保存订阅状态。

调用 `PubSub.eventRead(reply)` 得到状态、事件信息、频道、模式和正文。先检查状态。只有 `XREDIS_PUBSUB_EVENT` 表示识别到有效事件。无关回复、格式错误和参数错误分别返回 `OTHER`、`MALFORMED`、`ERROR`（均加 `XREDIS_PUBSUB_` 前缀）。`Envelope` 记录实际封装。订阅确认中的 `Subscriptions` 保留服务端计数，分片与普通订阅分开计数。退订全部时可能收到名称缺失标记 `XREDIS_PUBSUB_NAME_ABSENT`，该值与名称为 `b""` 的频道有区别。

三个可空字节串按需复制，可在 `reply.release()` 后继续使用。事件信息不增加回复引用。通过 `PayloadNode` 访问结构化失效通知，或查询原回复上的属性时，须保留同一个 `Reply`。确认消息的节点编号是 `XREDIS_REPLY_NONE`。

已知当前等待 PING 回复时调用 `PubSub.pongRead(reply)`。如果请求带参数，调用 `PubSub.pongRead(reply, expected)` 核对原始字节，包括空串。可以把第 8 课第二次调用的 `b""` 去掉再观察状态，空串回显会变成 `XREDIS_PUBSUB_MALFORMED`。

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

## 使用 TCP 客户端

先启动 `NetEngine`，传入数字地址 `NetAddress`。`Client.connect(engine, remote)` 只建立连接。`Client.connectInit(engine, remote)` 默认要求 RESP3，业务命令会等初始化成功才发送。两种连接均可指定第三个参数 `uint64` 亲和值和 `Client.configInit()` 得到的配置。这两个入口只接受数字地址，使用明文传输。需要 TLS 时使用下文的专用入口。客户端不会自动重连或重放命令。

需要自定义握手时，把 `Client.initConfigInit()` 得到的设置放在连接配置之后，也可以省去连接配置。随后按顺序传入用户名、密码和客户端名三个 `bytes`，默认均为空。设置对应的 `Flags` 标明有意使用的字段，包括显式空值和数据库 0。只在建立连接时借用这三个输入。配置中的 `Size` 由初始化方法填写。选择 `XREDIS_INIT_AUTO` 时只有服务端明确不支持协议或 HELLO 才允许降级。检查 `ready().waitFor(...)`、`poll()` 返回的状态与 `Downgraded`，按需取得 `hello()` 的独立引用。用完关闭这个就绪观察对象。

用 `Request.allocate()` 准备一个结果位置，调用 `client.callAsync(args, -1, timeout, request)`。第二个参数是参数个数，-1 表示全部。第三个参数为毫秒，-1 无限等待，0 立即到期。`call` 同步等待请求完成，不能在同一引擎的工作线程上调用。

| 提交结果 | 下一步 |
| --- | --- |
| `XREDIS_ADMISSION_ACCEPTED` | 用 `request.waitFor(ms)` 等待，返回 `XWAIT_TIMEOUT` 只表示本次等待超时。用 `poll()` 读取完成标记和结果 |
| `XREDIS_ADMISSION_OVERLOADED` | 当前没有容量。先处理已有请求，再决定是否提交 |
| `XREDIS_ADMISSION_CLOSED` | 连接已关闭，未提交新请求 |
| `XREDIS_ADMISSION_ERROR` | 用 `request.raiseAdmissionError()` 抛出提交诊断。原有请求仍保留 |

`poll()` 的第一项为 0 表示空位置或未完成，1 表示有结果，-1 表示读取结果失败。仅在 1 时使用第二项。`Status` 区分成功、服务端错误、超时和取消等结果。`Delivery` 区分未发送、可能已执行和已回复。调用 `cancel()` 后继续等待终态，已发送的请求仍占用队列位置直到其回复被排空或连接关闭。处理 `HasCause` 时调用 `raiseCause()`。服务端错误也可以有回复。

`request.reply()` 和 `ready.hello()` 为非空回复增加独立引用，`client.takePush()` 转交一条推送，队列为空时返回 `null`。每条引用最后调用 `release()`。请求位置限定在创建线程使用。`clear()` 放下旧结果以便复用，`close()` 释放位置，两者都不会取消已提交的请求。

跨线程使用连接前先 `client.retain()`，每个持有者独立 `release()`。所有持有者共享同一条连接，任意一方的 `close()` 都会发起关闭。最后一个引用释放时也会请求关闭。正常退出时显式 `close()`，等待 `closed()` 返回的观察对象完成，释放观察对象与连接，最后关闭并等待引擎退出。在卸载原生模块前必须等到引擎工作线程退出。

## 验证 TLS 对端

用 `Client.tlsConfigInit()` 取得 TLS 流、拨号、元数据和写入限制。元数据与每轮明文写入的默认上限各为 64 KiB。标准库的 `TlsClientContext` 提供验证器、会话策略与 ALPN。示例用本地 CA 验证服务端，实际使用时应配置自己的信任来源和时间策略。

| 已有信息 | 调用方式 | 名称选择 |
| --- | --- | --- |
| 数字地址 | `Client.tlsConnect(engine, remote, uint64(0), options, context, "localhost")` | 显式传入证书 DNS 名称 |
| 主机与端口 | `Client.tlsDial(engine, resolver, "localhost", port, uint64(0), options, context)` | 默认从主机名推断。数字主机只推断验证名 |
| 地址列表 | `Client.tlsDialAddresses(engine, addresses, uint64(0), options, context, "", "localhost")` | 示例仅指定验证名，省略 SNI |

亲和值后、`options` 前可依次插入连接配置和初始化配置，也可只指定其中一项。上下文后依次是服务端名称和验证名。指定初始化配置时，还可追加 Redis 用户名、密码、客户端名三个字节串。完整的初始化超时包含 TLS 握手。验签失败不会退回明文。只有 `ready().poll()` 表明已成功，才能按协商的协议使用连接。

服务端要求双向 TLS 时，分别改用 `tlsAuthConnectV1`、`tlsAuthDialV1` 或 `tlsAuthDialAddressesV1`，在上下文后、两个名称前传入 `Client.tlsAuthConfigInitV1()` 和标准库 `TlsIdentity`。使用允许客户端认证的证书和匹配的密钥。默认要求服务端发出证书请求，仅当业务允许无客户端证明时才将 `RequireCertificate` 设为 `false`。这三个入口要求完整握手，不支持显式会话恢复。

上游在受理期间保存名称、协议和必要的共享引用。解析器应保留到连接关闭，验证器及签名器依赖的外部资源应保留到引擎退出。关闭流程与 TCP 客户端相同。

## 按域名或地址列表连接

只有主机名时，创建共享的 `NetResolver()`，将解析器、主机名和端口交给 `Client.dial`。已有候选地址时，用 `Client.dialAddresses` 跳过域名解析。两个入口默认都要完成 HELLO 3。提交成功后继续等待 `ready()` 并检查状态。

```xl
auto policy = redis.Client.dialConfigInit()
policy.Family = redis.XNET_FAMILY_IPV4
policy.MaxAttempts = c_uint(2)
auto client = redis.Client.dial(engine, resolver, "localhost", c_ushort(6379), uint64(0), policy)
```

已有地址时可以把上面的最后一行换成下面两行。每个地址须带非零端口，最多 64 个地址，至少一个符合所选地址族。原生库在提交时保留列表，调用方可以释放自己的引用。

```xl
auto endpoints = NetAddressList([NetAddress.loopback(4, 6379), NetAddress.loopback(4, 6380)])
auto client = redis.Client.dialAddresses(engine, endpoints, uint64(0), policy)
```

- 不带配置时可省略亲和值，默认 0。要传配置时，在亲和值后依次传入 `ClientConfig`、`ClientInitConfig`、`ClientDialConfig` 的任意子集。提供初始化配置时才可在最后附加用户名、密码和客户端名。
- 默认允许任一地址族，拨号超时 30000 毫秒，后续尝试间隔 250 毫秒，最多尝试 8 次，主机名最长 1024 字节。不可传入含零字节的主机名。初始化超时独立计算，覆盖解析和连接等待。
- 所有使用同一解析器的客户端都完成 `closed()` 后，再执行 `resolver.close()` 和 `resolver.wait(5000)`，最后关闭并等待引擎。提前显式关闭共享解析器不受支持。

## 一次提交多条命令

先用 `connectInit`、`dial` 或 `dialAddresses` 建立托管连接，等到就绪。准备一个 `TransactionRequest`。把每条命令的名字和参数依次放进同一个字节数组，再用一列长度标明命令边界。下例第一条命令有两个参数（包括命令名），第二条有一个。

```xl
auto tx = redis.TransactionRequest.allocate()
try
    array<bytes> args = [b"ECHO", b"A\x00B", b"PING"]
    array<c_size> widths = [c_size(2), c_size(1)]
    auto code = client.transactionAsync(args, -1, widths, -1, 5000, tx)
    if code == redis.XREDIS_ADMISSION_ERROR then tx.raiseAdmissionError() end
    assert code == redis.XREDIS_ADMISSION_ACCEPTED
    assert tx.waitFor(5000) == redis.XWAIT_OK
    auto done, result = tx.poll()
    assert done == 1
    println(result.Request.Status, result.Execution, result.QueueErrors)
finally
    tx.close()
end
```

两个 `-1` 分别选中全部参数和全部命令长度。显式非负计数选择各自的前缀，最多取现有项数。长度之和必须刚好覆盖选中的参数。两列均为空时可以提交空事务。可在超时前传入 `Client.transactionConfigInit()` 得到的配置，默认最多 256 条命令，上限 65536 条。同步版本 `transaction` 等待结果，勿在引擎工作线程上调用。

- `Request.Status`、`Request.Delivery` 和 `Execution` 分别表示请求结果、送达状态和执行确定性。超时或取消后如果 EXEC 已送出，可能已执行，不能盲目重试。
- 排队出错会触发 DISCARD。`queueError()` 保留第一条排队错误，`QueueErrors` 统计全部错误。正常 EXEC 数组仍可能包含单条命令的错误。用 `reply()` 检查每个元素。两个方法返回的非空回复分别需要 `release()`。
- `clear()` 放下结果以便复用请求位置。尚未清空就再次提交会得到提交错误，之前的结果不变。

## WATCH 的连接占用

在已就绪且空闲的托管连接上用 `client.watch(keys, -1, start)` 或 `watchAsync` 开始。结果位置用 `WatchRequest.allocate()` 创建。可在结果位置之前插入 `Watch.configInit()` 得到的配置。默认整个作用域为 5000 毫秒，包含应用判断的时间，另有 5000 毫秒清理时限。

刚收到上一条回复时，网络线程可能尚未释放请求占用。独占使用的连接可以先检查 `client.info().Requests` 是否归零。在多个调用方共用连接时，检查之后仍可能出现新的请求。以 `watch()` 的受理结果为准，忙时返回 `XREDIS_ADMISSION_OVERLOADED`。已受理的请求应等到完成，避免重复发送。

1. 等待已接受的启动请求完成。即使启动失败，也可用 `start.watch()` 获取独立引用并检查 `scope.closed()`。只有启动成功才可继续读写。
2. 用 `scope.call` 或 `scope.callAsync` 读取当前值。连接此时拒绝其他普通请求。用 `scope.commit` 或 `scope.commitAsync` 提交参数列和命令长度列，后接超时和 `TransactionRequest`。只能成功提交一次。发生冲突时空 EXEC 对应 `XREDIS_TRANSACTION_ABORTED`，不会自动重试。
3. 不打算提交时调用 `scope.abort()`。释放引用不会主动放弃 WATCH。等待关闭观察对象并检查 `Reusable`，再决定能否复用客户端。最后关闭观察对象和请求位置，释放每个作用域引用。

## 固定成员的连接池

要在同一条连接上连续操作、执行事务或 WATCH，选 `Pool`。普通命令可交给 `SharedPool` 分配连接。共享池在单个成员上按发送顺序收取回复，多个成员之间没有全局顺序保证。阻塞命令会拖住同一连接的后续回复，宜单独建池。

1. 准备 1 到 65536 个不同的托管客户端。它们应属于同一运行中的引擎，已就绪且没有尚未收完的请求。保持协议版本、服务、身份和数据库一致。可分别通过数字地址、拨号或 TLS 建立。池不会替你推断凭据、补建断开的成员或重放请求。
2. 分配 `PoolSlot`，调用 `Pool.open(engine, uint64(0), clients, -1, slot)`。共享池对应 `SharedPoolSlot` 和 `SharedPool.open`。要调整排队上限、租期、归还时限或总配额，在最后一个参数前传入修改过的 `Pool.configInit()`。第四个参数为 `-1` 时使用整个数组。
3. 仅在 `XREDIS_ADMISSION_ACCEPTED` 时调用一次 `slot.take()`。错误可用 `slot.raiseAdmissionError()` 查看。拒绝会回滚已认领的成员。关闭结果位置会放弃尚未取出的池。建池成功后，调用者可以释放自己的客户端引用。通过池操作成员，直接调用成员的 `close()` 会断开这条连接。
4. 独占池用 `LeaseRequest.allocate()` 创建结果位置。调用 `pool.acquire(5000, request)` 后分别检查受理状态和 `request.poll()` 的最终状态。异步版本 `acquireAsync` 还需等请求完成。成功后用 `request.lease()` 取得独立引用，随后可清空或关闭请求位置。等待租约和持有租约分别计时。
5. 用 `lease.call` 发普通命令。开始事务或 WATCH 后，租约停止接收其他命令。归还时先取 `lease.closed()`，再调用 `lease.returnToPool()` 和 `lease.release()`。单独释放引用不会归还租约。若决定放弃这条连接，改用 `lease.abort()`。等待关闭结果，检查 `Reason` 和 `Reusable`，最后关闭观察对象。取消或超时后，已发送的命令仍须收完回复才能安全复用连接。
6. 共享池直接调用 `pool.call` 或 `pool.callAsync`，每个并发命令使用独立的 `Request`。两种池结束时都先取得 `pool.closed()`，再关闭和释放池。等待关闭完成并关闭观察对象后，再停止并等待引擎退出。

### 分别读取 ASKING 和业务回复

需要相邻发送 ASKING 和业务命令时，使用租约或共享池的 `askingCall` 或 `askingCallAsync`，传入业务参数数组、数量、超时和 `AskingRequest`。完成后检查 `ControlReceived`、`Control` 和 `Query`。例如单机 Redis 可能拒绝 ASKING，同时仍成功执行 PING。用 `controlReply()` 和 `reply()` 分别取得两份回复并逐一释放。传输失败时分别用 `raiseControlCause()` 和 `raiseCause()` 查看原因。此处没有自动重定向或重试。

## 让连接池补建连接

用 `Pool.connectConfigInit()` 取得补连设置。默认协议是 RESP3，同时最多建立 4 条连接，每次限时 5 秒。失败后从 100 毫秒开始退避，最长 10 秒。并发数受槽位总数限制。使用 RESP2 时，同时设置 `options.Protocol` 和客户端的 `setup.Mode`，让每次重连采用一致的会话配置。

调用 `Pool.connect(engine, affinity, count, options, slot, factory)` 或 `SharedPool.connect`。需要另设租期或配额时，在 `options` 前传入 `Pool.configInit()` 得到的配置。受理后就能从 `slot` 取出池，此时连接可能仍在建立。独占池可以在获取租约的时限内等待补连。共享池没有可用成员时会返回 `XREDIS_ADMISSION_OVERLOADED`，调用方需处理这次未受理的请求。

工厂在池的工作线程上执行，有可能早于创建调用返回。回调内可读 `next.slot`、`next.attempt` 和 `next.timeout`。用 `next.connectInit`、`dial` 或 `dialAddresses` 启动一条私有连接。TLS 和双向认证分别用对应的 `tls…` 和 `tlsAuth…V1` 方法。参数沿用完整的客户端配置，省去引擎，初始化总时限由本次尝试提供。在回调外准备好证书和解析器，禁止在回调里等待网络或保存 `next`。不启动就返回会触发退避。成功启动后不能再启动第二条连接。

可在工厂之后传入无参清理回调。创建被拒绝时，调用方仍负责清理。创建成功后，池停止重试并清理完连接才执行一次清理回调。等 `closed()` 完成后再关闭解析器和引擎。保留池引用还能读取 `connectInfo()`，其中 `Connected` 是累计成功次数，`Failures` 也计入运行期间因中止租约而退役的连接。补连不会重放旧命令。若断线时写操作的 `Delivery` 是 `XREDIS_MAY_HAVE_EXECUTED`，先核实业务结果，避免重复写入。

## 专用订阅连接

先等待 `client.ready()`，确认客户端处于空闲状态，再调用 `client.subscriberStart()`。默认最多登记 4096 个订阅，名称总计最多 1 MiB。需要调整时，先设置 `Client.subscriberConfigInit()` 返回的配置。启动成功后，该连接专供订阅使用，直到关闭。连接仍忙或已进入订阅模式会返回 `XREDIS_ADMISSION_OVERLOADED`，已关闭会返回 `XREDIS_ADMISSION_CLOSED`，无效配置与分配失败会抛出原生错误。

`SubscriberRequest.allocate()` 创建可复用的请求。用 `subscriberCommandAsync` 提交命令后调用 `waitFor`，或者在引擎工作线程外调用同步的 `subscriberCommand`。两种方法均返回准入状态。若返回 `XREDIS_ADMISSION_ERROR`，调用请求的 `raiseAdmissionError()` 读取诊断。准入后用 `poll()` 检查实际结果，登记超限可能产生 `XREDIS_REQUEST_LIMIT` 和 `XREDIS_NOT_SENT`。取消已发送的命令后，服务端的订阅仍可能变化。复用前调用 `clear()`，用完调用 `close()`。

`Acknowledged` 统计本次命令已确认的名称，包括重复项。`Subscriptions` 和 `ShardSubscriptions` 分别统计普通订阅与分片订阅。请求的 `reply()` 单独持有最后的确认、PONG 或服务端错误。用 `client.subscriberInfo()` 查看当前登记表和消息计数。单独使用这个客户端时，断线后由调用者负责重连和恢复订阅。

消息进入推送队列。通过 `client.subscriberReadable(signal)` 登记由 `SubscriberReadable.allocate()` 创建的观察对象。多个观察者可以同时醒来，取消息前仍要检查队列。复用观察对象前先 `clear()`，最终调用 `close()`。如果连接关闭后队列仍有消息，可以继续读取。队列排空且连接已关闭时，再次登记会返回 `XREDIS_ADMISSION_CLOSED`。

用 `client.takePush()` 每次取一条，或用 `ReplyBatch.allocate(c_size(8))` 预留八个位置，再调用 `client.subscriberTakeBatch(batch)`。返回值为本次取出的数量，队列空时返回 0。两种方法共享同一个先进先出队列。用 `batch.next()` 逐条取得回复，用完分别 `release()`。`batch.pending` 表示尚未取出的数量。再次填充前须取完或显式 `clear()`。清空或关闭批次只释放尚未取出的引用。

## 订阅集合、快照与恢复

用 `Subscriptions.open()` 创建内存中的订阅清单。`apply(command, names)` 返回受理状态和版本号。集合发生变化时版本递增，重复加入同一名称会保留原版本。普通、模式、分片分别计数。传入退订命令和空列表会移除该类全部名称。超限或已有编辑正在准备时返回 `XREDIS_ADMISSION_OVERLOADED`，此时忽略版本槽位，原集合保持不变。无效参数或分配失败会抛出异常。编辑仅影响本地集合。

`snapshot()` 取得当前版本的独立引用。用 `info().Entries` 读取条目数，`at(index)` 从 0 开始返回是否存在、订阅类别和名称。存在的空名称返回空字节串，越界时返回 0 和空引用。名称复制到 xlang 后可以带出快照。集合和快照分别支持 `retain()`，每个持有者最终各调用一次 `release()`。旧快照持有的名称会一直占用内存。

恢复订阅时准备一个已经就绪的私有新连接。用 `SubscriptionReplay.allocate()` 创建回放对象，调用 `start(store, client)`。受理后由同一调用者串行驱动。默认每批最多 64 个名称、64 KiB 命令，整个过程共用 5 秒期限。程序暂停调度的时间也算在内。

| `step()` 返回 | 接下来的操作 |
| --- | --- |
| `XREDIS_SUBSCRIPTIONS_WAIT` | 把空闲的 `SubscriberRequest` 交给 `pending(request)`。返回 1 时等待该请求，再调用 `clear()`。返回 0 表示请求可能已经完成。两种情况都需继续调用 `step()` |
| `XREDIS_SUBSCRIPTIONS_MORE` | 下一轮继续调用 `step()`。不要在网络工作线程上阻塞等待 |
| `XREDIS_SUBSCRIPTIONS_DONE` | 从 `result()` 读取结束原因和确认数。只有 `XREDIS_SUBSCRIPTIONS_OK` 表示恢复成功 |

回放期间修改清单会使已捕获的版本过期，结果为 `XREDIS_SUBSCRIPTIONS_STALE`。失败、取消或提前销毁都会关闭尚未恢复完成的连接。服务端错误可用 `errorReply()` 取得独立引用，读取后 `release()`。有本地原因时用 `raiseCause()` 取得异常。成功后连接继续接收消息。最后关闭请求和回放对象，并由创建者负责客户端的关闭和释放。恢复订阅无法找回断线期间错过的消息。

## 自动重连与当前订阅

第 21 课沿用第 19 课的清单。把清单交给 `SubscriptionSession.open()`，连接工厂每次只启动一条私有连接。用 `SubscriptionSessionSlot.allocate()` 接收结果。受理成功后调用 `slot.take()` 取得会话，随后关闭槽位。遇到 `XREDIS_ADMISSION_ERROR` 时用 `slot.raiseAdmissionError()` 读取原因。清单已被其他会话占用时返回 `XREDIS_ADMISSION_OVERLOADED`。仅受理成功的会话负责最终调用清理回调。

工厂收到的 `SubscriptionConnectAttempt` 只在回调内有效。用 `connectInit()`、拨号或 TLS 方法启动客户端。每次保持同一协议、服务和安全配置。默认使用 RESP3。初次恢复与建连共用 `AttemptTimeout` 的 5 秒期限。重试间隔默认从 100 毫秒退避至最多 10 秒。`MaxFailures` 默认为 0，允许暂时性错误持续重试。服务端拒绝等终止错误可以从关闭结果查看。工厂、状态通知和清理回调都在网络工作线程执行，避免在回调内阻塞。

会话运行时，请通过 `session.apply()` 修改清单。返回的版本表示本地已受理。用 `session.info()` 比较目标版本 `DesiredRevision` 与已应用版本 `AppliedRevision`。状态通知允许合并，`event.info()` 取得该次快照，需要在回调结束后访问会话时先取 `event.retain()` 并在用完后释放。

用 `SubscriptionCurrent.allocate()` 准备空槽，调用 `session.current(current)`。恢复或更新中返回 `OVERLOADED`，开始关闭后返回 `CLOSED`。只有返回 `ACCEPTED` 后才能用它接收消息。记录 `generation` 和 `revision`，用 `subscriberReadable()` 等待，再用 `takePush()` 或 `subscriberTakeBatch()` 读取。旧连接的剩余消息仍可读取，断线期间的消息不会补发。调用 `clear()` 后可复用槽位，`release()` 释放槽位。两者都不会关闭会话的连接。

结束时先保存 `session.closed()` 的观察者，再调用 `session.close()` 和 `session.release()`，等待观察者完成后读取 `poll()` 并关闭观察者。物理关闭完成后清单才可直接编辑。

## 判断缓存值是否已经过期

第 22 课只处理一条收到的消息。用 `Tracking.eventRead(reply)` 判断它是否为失效通知。返回 `XREDIS_TRACKING_EVENT` 后再检查 `Kind`。遇到 `KEYS` 时从 `FirstKey` 开始，按节点的 `Next` 恰好读取 `Keys` 项。遍历期间保留原回复。用节点类型和长度区分空键与空值。遇到 `FLUSH` 时清空缓存。遇到 `REDIRECT_BROKEN` 时停用依赖该重定向的缓存，直到重新建立跟踪。

第 23 课演示先处理失效通知、后取到查询结果的情况。记录同一条连接上的接收顺序。输出的查询序号为 1，失效序号为 2，即使刚取到旧值，也必须丢弃。序号 0 表示没有可用的接收顺序，跨连接也不能比较序号。

1. 开始时清空本地缓存，调用 `client.trackingObserve()` 启用本地排序，默认内存预算为 64 KiB。检查受理状态。重复启用已成功的观察不会重新计数。用 `trackingInfo()` 查询当前序号和内存占用。
2. 真实服务器还需启用 `CLIENT TRACKING`。从 `Tracking.configInit()` 取得配置，设置 `Enabled` 和所需标志，使用 `trackingConfigureAsync(config, prefixes, -1, 5000, request)` 提交，等待并检查结果。`prefixes` 传入二进制前缀数组，最多 64 个。接收直接推送需要已经协商为 RESP3 的托管连接。RESP2 发送端需配置正数重定向 ID。第 23 课用本机对端主动发送消息，省去了这一步。
3. 用 `TrackingRequest` 接收配置和 `trackingCall()` 或 `trackingCallAsync()` 的结果。在 `OPTIN` 模式下，用 `CachingRequest` 和 `cachingCall(true, args, -1, 5000, pair)` 连续发送 `CLIENT CACHING YES` 和查询。控制命令失败时查询仍可能执行。先检查 `ControlReceived`，再分别检查 `Control` 与 `Query` 的状态和序号。两者都成功后还需排除后续失效通知，才能缓存结果。用 `controlReply()` 和 `reply()` 取得各自的回复，用完分别释放。
4. 用 `TrackingPush.allocate()` 准备空槽位。`trackingTake(push)` 返回真时保存 `push.sequence`，用 `push.takeReply()` 接管一条推送，处理后释放。返回假表示当前无可取推送。尚未启用观察时调用会报错。跟踪期间由同一个消费者按序处理推送，避免混用 `takePush()`。复用前用 `clear()` 清理槽位或请求，结束后用 `close()` 释放。

## 确认连接对端的角色

第 24 课读一条主节点的 `ROLE` 回复。用 `Role.allocate()` 准备结果，调用 `role.read(reply)`。需要限制条目数和负载字节数时，从 `Role.limitsInit()` 取得配置并作为第二个参数传入。只有 `XREDIS_ROLE_VALUE` 会替换已保存的结果并保留新回复。解析失败时，先检查返回码，避免误读前一次的结果。

- `role.info()` 返回角色信息、主机名和链路状态文本。主节点用 `replicaNext()` 遍历副本。副本用 `MasterPort` 与主机名识别主节点，偏移量为 -1 时表示未知。Sentinel 用 `masterNext()` 遍历监视的名称。以返回的布尔值判断是否还有下一项，空名称也可能是合法条目。
- 名称会复制为 xlang 字节串。如果复制时内存分配失败，原生游标可能已前进。保留源回复，重新调用 `read()` 后从头遍历。`clear()` 释放保留的回复，`close()` 同时释放结果槽位。
- 若业务要求特定角色，在连接初始化的 `Flags` 中选择 `XREDIS_INIT_REQUIRE_MASTER`、`XREDIS_INIT_REQUIRE_REPLICA` 或 `XREDIS_INIT_REQUIRE_SENTINEL` 中的一项。客户端在报告就绪和发送业务命令之前完成检查。要求副本角色并不能保证数据已同步。

## 用 Sentinel 发现主节点

种子是预先知道的 Sentinel 地址。第 25 课把配置中的种子数设为 3。连接回调根据 `attempt.seed` 从自己的地址表取出一个地址，索引从 0 开始。种子不可达或超时可以换下一个。认证失败会结束发现。第 26 课用一个临时监听器模拟两种服务器，实际使用时，按种子表和主节点回调给出的地址分别建连。

1. 从 `SentinelDiscovery.configInit()` 获取默认值。默认协议是 RESP3，整个发现限时 5000 毫秒，每个种子的连接和查询合计限时 300 毫秒。调用 `SentinelDiscovery.open(engine, config, service, seed, master)` 时，服务名是带长度的 `bytes`。每个回调只负责启动一条新的专用连接，连接设置使用本次剩余时间。主节点回调的 `endpoint()` 返回端口和主机名字节，拿到地址后仍须通过 ROLE 验证。
2. 回调内可以选择直接连接、拨号、TLS 或带客户端证书的 TLS。成功启动后返回 `XREDIS_SENTINEL_OK`，返回其他状态时不移交连接。回调参数只能在本次回调内使用。不要阻塞工作线程，也不要把一次尝试的连接用于其他请求。
3. 在同一个执行流程中反复调用 `step()`。收到 `MORE` 就继续。收到 `WAIT` 时可通过 `pending()` 取得需要单独关闭的观察者，也要留意 `nextWake()` 指定的单调时钟绝对秒数。没有观察者时仍可能需要等待重试或连接收尾。取消整个发现要调用 `discovery.cancel()`，如需确认已收尾则继续推进到 `DONE`。
4. `result()` 返回状态记录和可空的主机名字节。只有在 `DONE` 且状态为 `XREDIS_SENTINEL_OK` 后，才能用 `takeClient()` 移交一次。此后由调用者关闭并释放客户端。若没有取走，`discovery.close()` 会清理候选连接。重连时重新执行发现。

## 让连接池跟随切换

第 27 课使用 `Pool.sentinelConfigInit()` 配置发现策略，再把普通池配置、发现配置、服务名、结果槽和两个连接回调传给 `Pool.sentinel()`。接受后从槽中取出池。用 `sentinelInfo()` 读取当前阶段、代次、端口、最近一次发现结果和补连统计。通知回调中的 `event.info()` 是当次快照，需要在回调结束后访问池时先 `event.retain()`，用完释放。关闭过程中收到的通知可能仍处于 CLOSING 阶段。等待 `closed()` 完成后再检查最终状态。

- 需要主动核实时调用 `sentinelRefresh()`，也可以用 `sentinelSetRefreshInterval()` 设置周期，传入 0 关闭周期刷新。
- 从 `Pool.sentinelEventConfigInit()` 取得配置，调用 `sentinelListen()` 启动监听。订阅确认后会补查一次。匹配服务名的 `+switch-master` 消息会触发重新查询和角色检查。用 `sentinelEventInfo()` 区分匹配、忽略和实际触发刷新的次数。
- 角色不符的候选不能替换仍可用的主节点。切换时，旧连接上尚未收到回复的命令可能已经执行，池不会自动重放。业务层应先核对执行结果再决定是否重试。

## 从键找到集群节点

先用 `Cluster.keySlot(key)` 计算槽号。键是字节串，可以包含零字节。第一个左花括号和它之后第一个右花括号之间有内容时，只有这段内容参与计算。如果中间为空，Redis 对整个键计算槽号。多键命令要逐个检查键是否位于同一槽。

1. 把服务端的 CLUSTER SHARDS 或 CLUSTER SLOTS 回复交给 `ClusterTopology.open(reply, format, slot)`。按实际格式选 `XREDIS_CLUSTER_SHARDS` 或 `XREDIS_CLUSTER_LEGACY_SLOTS`。需要限制输入规模时，在最后一个参数前传入修改过的 `Cluster.limitsInit()`。
2. 用 `ClusterTopologySlot.allocate()` 得到的槽保存构建结果。返回 `XREDIS_CLUSTER_VALUE` 后用 `slot.take()` 接管快照。失败时检查状态，用 `slot.raiseCause()` 抛出保存的错误。最后关闭输出槽。快照保留原始回复，读取者可以先释放自己的回复引用。
3. 调用 `snapshot.lookup(number, node)` 查找主节点。传入 `ClusterNode.allocate()` 得到的对象。只在命中时读结果，空缺时节点仍保存上一次命中的内容。`node.port` 直接读取数值，`node.host()` 按需复制主机名。节点持有快照引用，用完调用 `clear()` 以便复用，或者调用 `close()`。用完快照调用 `release()`。

## 路由一次命令

`ClusterRoute.open(topology, origin, slot, arguments, count, config, provider)` 接收拓扑来源主机、目标槽、命令和选池回调。用 `ClusterRoute.configInit()` 取得默认配置。参数个数传 -1 会使用整个数组。创建时原生库保存本次命令，返回后可以释放拓扑。每次 `step()` 推进一次，直到完成。

- 收到选池请求时，用 `offer.address()` 读取端口、槽号、TLS 标志、重定向原因和主机名。即使来自重定向也应检查目标。用 `offer.selectPool(pool)` 选择一个匹配的 `SharedPool`，返回 `XREDIS_CLUSTER_POOL_READY`。回调结束后不能再用 offer，也不能从回调内重入或关闭当前路由。同样的重入限制适用于 Sentinel 发现回调。
- 返回 `XREDIS_CLUSTER_ROUTE_MORE` 时继续推进。返回 `XREDIS_CLUSTER_ROUTE_WAIT` 时，若 `pending()` 有值，就等待该请求并关闭等待句柄。若没有值，则按 `nextWake()` 给出的绝对时间安排下一步。等待上限和总超时由配置决定。
- MOVED 会改变本次请求的目标。ASK 会在目标连接上先发 ASKING，紧接业务命令。两种情况都不会改写原来的拓扑快照。控制回复失败时要同时检查业务回复。达到重定向上限、重定向槽号错误或取消时，先核对交付状态，尤其要注意 `XREDIS_MAY_HAVE_EXECUTED`。
- 完成后，`result()` 同时给出当前地址和最后尝试的地址。`resultFuture()` 在有原生请求时返回独立引用。用 `usedAsking()` 区分请求类型，用 `poll()`、`reply()` 和 `controlReply()` 检查两条回复。每条取出的回复分别释放，请求句柄和路由分别关闭。

完整的本地重定向流程见 [双连接测试](test/cluster_route.xl)。[集群互操作测试](test/cluster_interop.xl) 通过 `tools/check_xredis_interop.py --cluster` 启动临时单节点集群，分别以 RESP2 和 RESP3 读取两种拓扑，并用路由取回带零字节的值。

## 让同一节点的不同槽共用连接

单次路由会多次请求连接池。用 `ClusterNodes` 统一管理一组连接配置相同的端点，可以在下一次请求时复用已经建立的连接。

1. 从 `ClusterNodes.configInit()` 取得默认配置。默认最多容纳 64 个节点，每节点一条连接，总上限为 64。增加 `ConnectionsPerNode` 时同时检查 `MaxConnections` 能否容纳所有节点。连接池的配额在 `config.Pool` 中。
2. 调用 `ClusterNodes.open(engine, affinity, config, authorize, connect, drop)`。创建缓存时还没有连接。每次查找都要检查端点权限，包括缓存命中。授权回调可以检查状态或关闭缓存，禁止递归选池。连接回调可能在不同节点上同时运行。回调内的 `ClusterEndpoint` 和 `PoolConnectAttempt` 仅当次有效。
3. 连接回调收到的端点是节点身份，槽号为 0。按原端点的主机、端口、TLS 要求和凭据建连，遵守本次尝试的时间预算。同一端点的副本读连接单独缓存。收到 `XREDIS_CLUSTER_REPLICA_READ` 时要设置 `XREDIS_INIT_CLUSTER_READONLY`。可对照 [READONLY 测试](test/cluster_node_replica.xl) 观察初始化和退役顺序。
4. 常用路径直接把缓存作为 `ClusterRoute.open` 的最后一个参数。路由保留缓存，原生选池函数负责查找连接池。查看[单节点集群测试](test/cluster_interop.xl)，比较自定义选池回调和直接传缓存的两条路径。
5. 如果需要自己持有池引用，先创建 `SharedPoolSlot`，再调用 `cache.getPool(address, host, remaining, output)`。时间单位是毫秒。仅在返回 `XREDIS_CLUSTER_POOL_READY` 时调用 `output.take()`。此时池已创建，成员可能还在连接。返回 WAIT 时按剩余时间安排重试，返回 ERROR 时用 `output.raiseAdmissionError()` 查看原因。释放取出的引用用 `pool.release()`，关闭共享池会影响其他使用者。
6. 用 `cache.retire(address, host)` 退役指定端点，之前的连接完全关闭后才会释放容量。结束时先取得 `cache.closed()`，再 `close()`、`release()`，等待关闭通知并释放等待句柄。可选的 `drop` 只在已接管的上下文退役时调用一次。

## 刷新集群地图

已知少量种子地址时，可以让 `ClusterRefresh` 查询整张槽位表。默认用 SHARDS，要求覆盖所有槽。需要 SLOTS 时显式设置 `config.Format = redis.XREDIS_CLUSTER_LEGACY_SLOTS`。服务器拒绝 SHARDS 后不会自动换命令或改变 TLS 设置。

1. 调用 `ClusterRefresh.open(cache, hosts, ports, tls, count, config)`。地址使用字节串，端口是 `c_ushort`，TLS 标记是布尔值。三组数组按下标配对，传入 -1 使用所有元素。创建时复制种子并保留节点池，尚未联网。
2. 每个调用方分配自己的 `ClusterRefreshRequest`。调用 `refresh.start(force, request)`，仅在 ACCEPTED 后观察请求。ERROR 可用 `request.raiseAdmissionError()` 取出错误。清空旧结果用 `request.clear()`。已有刷新时其他调用方加入同一批次，指定 force 也不会延长截止时间。
3. 只由一个调用方依次执行 `step()`、`pending()` 和 `nextWake()`。WAIT 时优先等待并释放返回的原生等待句柄。没有句柄时按 `nextWake()` 返回的绝对时间安排下一步。MORE 表示仍有工作，BUSY 时不要忙等。单独等待结果不会推动刷新。取消观察者不会取消整批刷新。
4. DONE 后用 `request.poll()` 检查发布结果。查询时调用 `invalidate()` 会登记新的需求。即使成功解析并发布，旧批次也可能返回 STALE。用 `snapshot(slot)` 取当前地图，仅在返回 VALUE 时读取 `slot.stale` 并调用 `slot.take()`。也可以从某次已完成的请求调用 `request.snapshot()`。两者都返回独立持有的引用。
5. 用 `map.info()` 同时取得版本和实际查询主机。Generation 是本地发布序号，Epoch 是本地失效计数。调用 `map.topology()` 后可单独使用拓扑。空闲时让 `refresh.discover(map)` 重新选择查询种子，后续查找仍需逐次授权。服务器报错或解析失败时保留原来的地图。
6. 关闭协调器后，已发布的结果和已取得的地图仍能使用。通过 `request.resultFuture()` 查看原生查询的最终结果，晚到的结果不会改写 `QueryObserved`。分别释放地图、拓扑、回复和等待句柄。协调器、节点池和引擎各自有独立的关闭过程。

## 让客户端管理集群请求

`ClusterClient` 用一个现有的网络工作线程取得地图、推进路由并处理超时。调用方无需循环调用 `step()`。需要自行安排刷新和路由时，可以继续使用前两节的接口。

1. 调用 `ClusterClient.open(engine, affinity, cache, hosts, ports, tls, count, config)`。用 `ClusterClient.configInit()` 取默认配置，按上节的规则传入种子。节点池可以使用另一台网络引擎。传输方式由查询来源决定，保持 `config.Route.Tls` 为假。共享客户端用 `retain()` 取得独立引用。
2. 可以立即提交命令。需要先查看地图时，等待 `client.ready()`，用 `poll()` 检查状态和代数。若客户端提前关闭，等待也会结束。通过 `client.snapshot(slot)` 获取地图。发生 MOVED 会触发刷新，ASK 只影响当前命令。业务方也可以用 `invalidate()` 请求刷新。刷新失败时可能仍有旧地图，读取 `slot.stale` 判断。
3. 每个在途操作分配一个 `ClusterClientRequest`。用 `client.call(slot, arguments, -1, timeout, request)` 提交。超时单位为毫秒，传 -1 使用路由默认值。只有 ACCEPTED 表示已经提交。遇到 OVERLOADED 或 CLOSED 时没有新请求，遇到 ERROR 时用 `request.raiseAdmissionError()` 取出原因。异步等待用 `request.waitFor(milliseconds)`。等待超时后可以继续等，也可以请求取消。
4. 在引擎工作线程之外，可以改用 `callSync`。同样先判断是否 ACCEPTED，再读 `request.waitResult()`。等待失败时原来的请求仍然有效，继续等待或取消即可。重复提交可能让服务器执行两次命令。
5. 用 `request.poll()` 取得完成标记和结果。完成后先检查 `Status`，再根据 `RouteObserved` 和 `RefreshObserved` 读取路由与刷新状态。需要地址时调用 `hosts()`。业务回复用 `reply()`，ASKING 回复用 `controlReply()`。两条路径的错误分别用 `raiseCause()` 和 `raiseControlCause()` 检查。用 `resultFuture()` 取得最后一次原生操作。独立取得的回复、地图和等待句柄用完分别释放。
6. 请求用完后用 `clear()` 复用，或用 `close()` 释放。关闭客户端前先取 `closed()`，调用 `client.close()` 后等待关闭信号。用 `release()` 释放客户端引用。节点池由使用方另行关闭，最后关闭网络引擎。

在工作线程的授权回调中可以创建和关闭 `ClusterClientRequest`。当前运行时会在工作线程退出时清理所属的外部视图。请仍在创建请求的线程上使用并关闭它。对负责推进该客户端的 Worker 调用 `callSync` 会在受理前立即返回 `XREDIS_ADMISSION_ERROR`，可通过 `request.raiseAdmissionError()` 读取原因。需要等待同步结果时，请从其他线程发起。

[回归测试](test/cluster_client_worker.xl)会确认命令未受理、两个引擎均已退出。检查旧版运行时时请使用带独立进程超时的 [Worker 测试工具](../../../tools/check_xredis_cluster_worker.py)，避免卸载阶段一直等待。

## 源码来源

`vendor/xredis.h` 和 `vendor/LICENSE` 是 XRT 的原始合并头和 MIT 许可证。[上游清单](../../../dev/extlibs/xrt-integration/upstream.json)记录基线，原生包中的 `upstream.json` 记录构建版本和校验值。包版本标识用于 xlang 发行格式。
