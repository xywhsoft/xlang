# xrudp 报文与数据报队列

导入 `import "xrudp" as r`。本包目前提供 XRT 的 `rudp_wire` 和 `rudp_datagram` 两个模块，覆盖 25 个原生函数。适合学习二进制报文、窗口与有界队列，所有示例都能离线运行。尚未接入会话、加密、握手、可靠传输、UDP 端点和异步操作。不要把解码成功当作对端已通过认证。

## 按顺序练习

在已经安装扩展的环境中，进入本目录运行 `xl run examples/packet.xl`。从源码树运行时，先把环境变量 `XLANG_PACKAGE_PATH` 指向仓库的 `lib/bindings` 绝对路径。下面每个文件都能独立运行。

| 顺序 | 示例 | 动手观察 |
|---|---|---|
| 1 | [生成和读取 HELLO](examples/packet.xl) | 48 字节头部加 3 字节载荷。修改载荷时一起修改头部长度和可写空间 |
| 2 | [遍历两帧](examples/frames.xl) | 先检查整组，再用 Next 继续。最后一帧的载荷长 2 字节 |
| 3 | [预查和提交序号](examples/replay.xl) | 预查后最大值仍为 0，提交 42 后再次预查返回重复 |
| 4 | [确认一条发送记录](examples/send_ticket.xl) | 写入、查看、由模拟传输层接收，再按票据移除。实际交付还需要独立的网络传输 |
| 5 | [重试短读](examples/read_retry.xl) | 2 字节空间收到 5 字节消息。重试前后票据相同 |
| 6 | [更新和过期](examples/latest.xl) | 依次到达 1、3、2，最终保留 3。替换、陈旧和过期计数各加一 |

## 读写报文

- `Wire.packetEncode` 和 `frameAppend` 写入已调整长度的 `Buffer`，返回状态和本次写入量。构造时给出的容量需要配合 `resize` 设置可写长度。追加帧时偏移按字节计，失败返回零写入量，已有内容保留。多个独立输入可用 `bytes` 或只读 `Buffer`。输入输出重叠时用 `packetEncodeInPlace` 或 `frameAppendInPlace`，在同一缓冲区内指定源范围。
- `WireHeader.ConnectionHigh` 和 `ConnectionLow` 分别对应 16 字节标识的前、后八字节，各按大端解释。报文头不包含宿主结构体的填充。解码只返回字段和范围，`WirePacket.PayloadOffset` 配合 `Header.PayloadSize`，`WireFrame.DataOffset` 配合 `Size`。保留原输入，按需用 `Wire.slice` 从同一份不可变字节中取独立副本。修改了原缓冲区后要重新解析。
- `frameNext` 成功时读取 `Next`，到末尾返回 `XRUDP_DONE`，其他失败也保留传入偏移。处理明文帧前用 `framesValidate` 验证完整输入。数据包结构、帧结构和身份认证是三项独立检查。
- `Replay.open()` 为一个接收方向创建 1,024 位窗口，`check` 无副作用。只有已经完成认证的包才能调用 `accept`。序号 0 无效，重复和过旧分别返回 `XRUDP_DUPLICATE` 和 `XRUDP_TOO_OLD`。用 `largest()` 和 `word(0..15)` 查询位置和位图。复用时 `init()` 清空窗口，只应在协议允许重置时使用。

## 管理队列

`Datagrams.configInit()` 默认最多 16 个通道，收发各 32 条，每条至多 1,112 字节。`allocationSize` 返回原生池所需字节，语言所有者另有成本。`open` 创建固定容量池。两类所有者都限创建线程访问，在 `finally` 调用 `close()`，所有别名同时失效。构造失败抛出受检错误，非法配置的错误码是 `XRUDP_ARGUMENT`。其他返回状态的操作应先检查状态，仅在上游规定输出有效时读取元组的其余项。

1. 用 `channelInit` 取默认通道配置，设置非零 Id 后调用 `configure`。双方要预先约定模式。独立消息不使用序号，有序模式允许跳号，最新模式替换尚未读取的同通道快照。`ReplacePending` 单独控制未发送消息的替换。
2. 时间用本地单调微秒，发送截止时间为 0 表示不限时，非零时必须在未来且至多提前 10 分钟。`maintain` 清理过期记录。后退时间和最大无符号时间无效。查询不会推进时间。
3. `write` 成功才花费序号和票据。只需元数据时用 `peekSendInfo`。要独立载荷时用 `peekSend`，取得状态、信息和一份字节副本。队列为空返回 `XRUDP_BACKPRESSURE`，合法的空载荷返回 `XRUDP_OK`。传输层接收后用当次票据和完整报文字节数调用 `sent`。替换前的旧票据失效。`trimSend` 仅移除当前超过指定长度的待发送记录。
4. `input` 仅接收通过认证和整包预检的帧。策略丢弃仍可返回成功，结合 `state` 与 `channelState` 查看计数和最大序号。`peek` 不消费，`read` 先维护再读取。`XRUDP_TRUNCATED` 会给出所需长度并保留记录。传入空指针可消费空消息。
5. `abort` 清除收发记录并保留统计，重复调用返回 `XRUDP_DONE`。最终仍需关闭对象。

## 验证

上游单头和许可原样保存在 `vendor`。安装包的 `upstream.json` 记录两个内容相同的许可来源。原生静态和动态提供者共享同一版实现，动态提供者校验宿主布局和头文件哈希。独立契约、分配失败与线程测试放在 `test`，[性能工作负载](bench/wire.xl)和[手写 C 对照](bench/reference.c)放在 `bench`。从仓库根目录运行 `python tools/check_xrudp.py --help`、`python tools/check_xrudp_host.py --help` 和 `python tools/check_xrudp_bench.py --help` 可查看验证命令。
