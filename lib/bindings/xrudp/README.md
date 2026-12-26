# xrudp 报文、有序流、地址管理、报文保护、握手、会话与 UDP 端点

导入 `import "xrudp" as r`。本包目前提供 XRT 的 `rudp_wire`、`rudp_datagram`、`rudp_ack`、`rudp_timing`、`rudp_sent`、`rudp_congestion`、`rudp_receive`、`rudp_transmit`、`rudp_message`、`rudp_stun`、`rudp_discovery`、`rudp_punch`、`rudp_crypto`、`rudp_cookie`、`rudp_noise`、`rudp_handshake`、`rudp_session`、`rudp_endpoint` 和 `rudp_endpoint_future` 十九个模块，覆盖 220 个原生函数。适合学习二进制报文、窗口、有界队列、发送恢复、字节流、消息边界、地址管理、报文保护、密钥协商、握手和会话调度，示例无需外部服务。不要把解码成功当作对端已通过认证。

## 按顺序练习

安装配套的扩展包后，从 SDK 根目录运行 `./xl run extlibs/xrudp/examples/packet.xl`。从源码树运行时，先把环境变量 `XLANG_PACKAGE_PATH` 指向仓库的 `lib/bindings` 绝对路径。下面每个文件都能独立运行。

| 顺序 | 示例 | 动手观察 |
|---|---|---|
| 1 | [生成和读取 HELLO](examples/packet.xl) | 48 字节头部加 3 字节载荷。修改载荷时一起修改头部长度和可写空间 |
| 2 | [遍历两帧](examples/frames.xl) | 先检查整组，再用 Next 继续。最后一帧的载荷长 2 字节 |
| 3 | [预查和提交序号](examples/replay.xl) | 预查后最大值仍为 0，提交 42 后再次预查返回重复 |
| 4 | [确认一条发送记录](examples/send_ticket.xl) | 写入、查看、由模拟传输层接收，再按票据移除。实际交付还需要独立的网络传输 |
| 5 | [重试短读](examples/read_retry.xl) | 2 字节空间收到 5 字节消息。重试前后票据相同 |
| 6 | [更新和过期](examples/latest.xl) | 依次到达 1、3、2，最终保留 3。替换、陈旧和过期计数各加一 |
| 7 | [合并确认区间](examples/ack_ranges.xl) | 序号 5、7、6 到达后，两个区间合并成一个，序号 7 的到达时间不变 |
| 8 | [估算往返时间](examples/round_trip.xl) | 输入本地测量，查看探测超时和一次退避的结果 |
| 9 | [预查与提交确认](examples/ack_commit.xl) | 从一条发送记录取回标签 42，确认 120 字节 |
| 10 | [观察发送节奏](examples/pacing.xl) | 在模拟时钟上发送三个满长包，观察第三包何时获准 |
| 11 | [补齐接收缺口](examples/fill_gap.xl) | 后三个字节先到，占用 6 字节额度。开头到齐后按顺序读取 |
| 12 | [按对端额度发送](examples/send_credit.xl) | 排队 4 字节，前 2 字节先发，额度增加后取出带 FIN 的后半段 |
| 13 | [批量接收两个流](examples/batch_credit.xl) | 对同一批数据分别模拟 5 和 6 字节连接额度，观察提交的原子性 |
| 14 | [处理连续两条消息](examples/message_tail.xl) | 先读出两字节正文，保留余下四字节并解出空消息，再确认流结束 |
| 15 | [检查 STUN 请求](examples/stun_packet.xl) | 用固定的 12 字节事务号写入并解析一条带指纹的请求 |
| 16 | [区分等待与超时](examples/discovery_retry.xl) | 观察本地队列暂满时的重复取包，再登记发送并检查下一次重试时间 |
| 17 | [关联请求与响应](examples/discovery_mapping.xl) | 由模拟服务端生成响应，比较服务端口与观察到的映射端口 |
| 18 | [轮流处理两个目标](examples/candidate_turns.xl) | 用虚拟时钟观察两个本机端口的调度先后，最后取消 |
| 19 | [预读和提交受保护报文](examples/packet_protection.xl) | 同一报文预读后接收序号仍为 0，提交后变成 1 |
| 20 | [观察发送上限](examples/packet_budget.xl) | 每轮只允许发送一个包，更新密钥后下一序号仍是 2 |
| 21 | [检查地址校验值的有效期](examples/cookie_age.xl) | 用同一份输入比较年龄上限和多一微秒时的结果 |
| 22 | [缓存握手首包](examples/noise_first.xl) | 首次写出 99 字节，等待应答时再次写出得到 0 字节 |
| 23 | [核对业务授权](examples/noise_policy.xl) | 首包被接受后，对端公钥已验证，此时响应方还未发出应答 |
| 24 | [检查协商参数](examples/noise_parameters.xl) | 完成两次传递，核对三字节版本和两字节应答 |
| 25 | [编解码传输参数](examples/transport_parameters.xl) | 保留默认空闲超时 30000 毫秒，把消息上限从 0 调成 4096 |
| 26 | [模拟首包的重发时钟](examples/hello_timer.xl) | 首包 144 字节，250000 微秒时重发相同内容，下一次发送时刻为 750000 |
| 27 | [完成握手与最终确认](examples/handshake_proof.xl) | 先返回 136 字节的地址挑战，双方完成密钥确认后，第一个业务包号为 2 |
| 28 | [预留流容量](examples/session_budget.xl) | 只提高流数会被拒绝，同时增大本地容量后原生预算增加 |
| 29 | [发送第一个业务包](examples/session_transfer.xl) | 写入 5 字节，调度前尚未发包，接收方最终读到 hello |
| 30 | [发送队列暂满](examples/session_retry.xl) | 首次提交被拒，按返回的时刻重试，尝试 2 次只送入 3 字节 |
| 31 | [使用消息流](examples/session_message.xl) | 双方交换控制包，接收端先查长度，再读出完整的 5 字节消息 |
| 32 | [绑定临时端口](examples/endpoint_bind.xl) | 在引擎线程上绑定，释放构造引用后仍能收到打开和关闭通知 |
| 33 | [发送一个字节](examples/endpoint_byte.xl) | 等身份确认后发送 X，在对端的可读通知中读回 |
| 34 | [分块读取到流末尾](examples/endpoint_chunks.xl) | 用两字节缓冲区收齐 hello，读到流末尾后跳过迟到的可读通知 |
| 35 | [在主线程等待异步读取](examples/endpoint_future_read.xl) | 先等待操作完成，关闭端点后仍能读取保留的结果 |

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

## 确认与发送恢复

- `AckSet.open()` 为已接收的包维护至多 32 个不相交区间。只在认证和接收都成功后 `record`。乱序到达可合并相邻区间。用 `contains` 查询本地实际保留的接收记录。缺少某个区间不等于对端已经判定丢包。调用 `encode` 写一个完整的确认帧，最大长度为 524 字节。只取写入长度的前缀用于传输或解析。
- `Ack.open()` 准备一份可复用的解码结果。`decode` 只接受单个完整确认帧。失败保留上次成功的结果，务必先检查返回码。成功后用 `delayUs()`、`count()` 和从零开始的 `get(index)` 查询。区间按包序号从高到低排列，端点均包含。结构检查不验证来源，也不判断序号是否实际发送。
- `Rtt.open()` 默认初始估计 333 毫秒，最大确认延迟 25 毫秒。所有入参和返回时间用微秒。只用本地测得的收发间隔调用 `sample`，对端报告的处理延迟单独传入。`pto` 计算带退避的探测超时，`lossDelay` 给出时间阈值，溢出时饱和。
- `SentWindow.open()` 创建固定容量发送窗口，默认 256 条，另留 32 个探测位置。已有可信的本地退役序号时可用 `openAfter`。普通发送检查 `canRecord`，纯确认检查 `canRecordAck`。同一所有者在发送前还需检查 `Congestion.canSend`。收到 `XRUDP_TIMEOUT` 时按返回的到期时间等待后重查，`XRUDP_BACKPRESSURE` 表示预算不足。仅在传输层接受后调用 `record` 与 `onSent`。UserTag 是整数标识，应用自行管理关联资源。
- 处理已认证的确认时，用 `checkAcknowledge` 预查事件数与统计，再调用 `acknowledge`。输入覆盖未来序号或仍保留的发送缺口时操作失败。事件区容量不够会返回 `XRUDP_BACKPRESSURE`，可以保留输入重试。`detectLoss` 返回丢失与纯确认过期事件，单次探测超时不能证明所有未确认包均已丢失。
- `SentEvents.allocate(capacity)` 由调用方持有。窗口操作向剩余空间追加，返回本次新增条数。`count()` 是累计条数，`get(index)` 取独立值。把一次确认产生的确认和丢失事件合并后，调用一次 `Congestion.apply`。处理完应用事件后再 `clear` 复用，失败时不要重复应用已消费的批次。每个包只应有一个最终事件。默认算法为 New Reno，可用 `openAlgorithm` 选择 CUBIC。`collapse` 只用于已证实的持续拥塞。
- `discardPacket` 退役一个包，成功后可用 `append` 将返回的单个事件加入批次。`discardPath` 结束旧路径上的在途记录，不重置包序号。`abort` 产生取消事件并停止窗口。先处理未完成工作的结果，再关闭窗口和事件区。所有可变对象限创建线程访问，状态快照与已复制的事件值可以独立保存。

## 有序字节流与消息

`Receive`、`Transmit` 和 `Message` 各自拥有一份固定大小的原生存储，限创建线程操作。先用 `allocationSize` 计算原生空间，确认连接总预算足够再 `open`。收发容量为 0 时采用默认的 64 KiB，显式值必须是 256 字节到 1 MiB 之间的二次幂。初始额度为 0 表示没有额度。用 `state` 取独立快照，使用结束后 `close`。仅在旧包引用已清空且满足上游终止条件时用 `restart` 将存储交给新流。

### 接收与流量控制

- `Receive.open(capacity, initialLimit)` 要求初始额度不超过容量。对已认证的单帧，`check` 预查，`push` 重新检查再提交。偏移从零开始。最高位置的增长量 `HighestDelta` 包括缺口，`NewBytes` 只统计新缓冲的数据。相同数据重复到达可返回 `XRUDP_DUPLICATE`。数据冲突、偏移溢出、终点矛盾和对端超额会返回 `XRUDP_MALFORMED`。
- 同一包里的多帧用 `Receive.checkBatch` 和 `Receive.pushBatch`。四列依次为接收流、偏移、字节串和 FIN 标志。同一个流可以重复出现。传 `-1` 校验四列等长并使用全部帧。非负数量只取各列共同可用的前缀，超过最短列会截短。完整包请用 `-1`。最后一个参数是连接剩余额度。每批至多 64 帧，还要满足单包编码预算。语言按列构造临时原生记录，为接收流保留调用期间的访问权，借用输入字节。操作只覆盖 STREAM 帧，实际接收者还要检查同包控制帧、权限与生命周期才能确认整包。
- `ready` 表示可以读出数据或终止状态。`peek` 指定绝对偏移，只复制。`read` 消费连续前缀，缺口返回 `XRUDP_BACKPRESSURE`，干净结束返回 `XRUDP_DONE`。两个操作都要传入长度大于零的可写缓冲区。只使用返回长度内的内容。读完后显式调用 `extend` 增加上限，最大为已读偏移加容量。
- `stop` 停止本地交付，清空缓冲区，保持原额度。后续仍检查流终点，`ConsumedDelta` 用于按实际增长释放连接额度。`reset` 处理对端给出的最终长度和原因。两者都会使读取返回 `XRUDP_CANCELLED`。仅停止本地交付还需等对方给出真实的 FIN 或 RESET 才能复用。

### 发送与反馈

- `Transmit.open(capacity, peerLimit)` 创建发送队列。`write` 可能只接收部分数据，调用方保留余下内容。`finish` 排入 FIN。`setLimit` 只增加对端允许的上限。用 `peek(false, output)` 取下一段及其偏移、长度、FIN 和新增额度。探测模式仅在恢复逻辑批准探测时使用。
- 传输层接受数据后调用 `markSent`，按包保存对应的帧信息。只向 `resolve` 提交来自本地发送窗口的可信确认或丢失结果。确认任意副本可结束该段的重传，迟到的丢失通知不会让已确认数据重新出现。`NewlyAckedBytes` 是本次新确认量，`ReleasedBytes` 是可连续回收的空间。FIN 已确认时仍要检查前面的数据是否全部确认。取消用 `cancel`，另行排空旧的发送记录。

### 消息边界

- `Transmit.messageWrite` 一次写入四字节大端长度与载荷，可写空消息。超过整个环形缓冲区容量返回 `XRUDP_LIMIT`，当前空位不足返回 `XRUDP_BACKPRESSURE`，两种情况都不会留下半条消息。
- `Message.open(maximum)` 使用显式上限，0 仅接受空消息。`push` 消费到下一条完整消息为止。即使成功也可能还在等待长度或正文。按返回值保存未消费的后缀，释放已消费的字节流额度。长度超限时也会报告已消费的头部长度。
- `peek` 查询完整载荷长度。`read` 输出空间不足时返回 `XRUDP_TRUNCATED` 和所需大小，保留消息。`read(null)` 会消费空消息。收到流终点时调用 `finish`，不完整的头部或正文会留下持续的格式错误。`reset` 丢弃正常状态下的暂存消息并取消读取。失败、取消或干净结束且已读完后，可以用 `restart` 复用。

## 地址、STUN 与本地调度

这些接口在内存中生成和解析报文，使用调用方传入的单调时钟，不会自行打开套接字。示例只模拟本地发送和接收。时间戳、截止时间及下次可操作时间用微秒，初始化的超时参数用毫秒。

### 固定长度字段

- `Address` 的 `Family` 为 4 或 6，`Port` 是数值端口，`Zone` 是区域编号。`Address[0..15]` 按网络字节序存放地址，IPv4 填前四字节并把其余字节清零。STUN 映射要求有效单播地址、非零端口和零区域编号。
- `Stun.request`、`indication`、`response` 和 `error` 接受固定的 `c_uchar[12]` 事务号。指纹开启时请求和单向通知各占 28 字节，IPv4 响应 40 字节，IPv6 响应 52 字节。先为输出 `Buffer` 设置足够的可写长度，只使用实际写入的前缀。错误码范围是 300 到 699。仅 420 需要非空的必选属性编号数组，上限 16 个。传 `-1` 使用整个数组。
- `Stun.decode` 接收一个完整的 `bytes` 或 `Buffer` 数据报。按状态码判断成功后再读结果。`Unknown` 的前 `UnknownCount` 个元素为解码时遇到的未识别必选属性，去重保存。它与 420 响应正文中的编号列表含义不同。`Fingerprint` 表明报文携带了经检查的指纹。`Integrity` 仅报告属性存在，未验证凭据。映射地址只作提示，不能据此确认对方身份。

### 查询映射

- `Discovery.open(server, nowUs, timeoutMs=0, fingerprint=true)` 要求调用方提供可信的服务地址。0 选用 39500 毫秒，显式超时范围是 1000 至 60000 毫秒。默认要求响应带有指纹。随机事务号由初始化过程生成。
- `next` 给出状态、写入长度和下次可操作时间。仅在数据报实际交给 UDP 后调用 `sent`。本地队列暂满时保留请求，再取一次不会多算发送次数。遇到 `XRUDP_TIMEOUT` 时用 `auto code, snapshot = query.state()` 取快照，确认读取成功再看 `snapshot.Reason`。值为 `XRUDP_OK` 表示还可以等待，值为 `XRUDP_TIMEOUT` 表示已经结束。
- `input` 传入实际来源、完整报文和本地时间。无关响应会增加 `Discarded`，不会延长截止时间。`XRUDP_DONE` 表示已取得映射，读取状态中的 `Mapped`。远端报错时检查 `RemoteError`。

### 候选地址调度

- `Punch.open(candidates, count, nowUs, timeoutMs=0)` 只接收应用授权的 1 至 8 个不同地址。传 `-1` 使用全数组，非负数取不超过现有长度的前缀。0 选用 8000 毫秒超时，显式范围是 1000 至 10000 毫秒。
- `next` 返回状态、写入长度、目标地址、索引和下次可操作时间。成功时才可使用目标与索引。确认本次本地发送用 `sent`，该路由确定不可用才调用 `reject`。临时背压保留同一份待发数据。每个目标最多六次，本地提交间隔至少 50000 微秒。同一个套接字上有多项任务时由调用方统一限制频率。完成仅表示本地调度结束，对方是否收到仍需独立确认。
- 两种任务都限创建线程访问。`state` 返回状态码和可独立保存的快照。`cancel` 终止未完成的工作。重新 `init` 前先结束旧的发送，初始化失败保留原状态。用完后 `close` 释放原生存储。

## 报文保护与地址校验

[报文保护示例](examples/packet_protection.xl)在同一进程中模拟两个方向，使用临时随机材料。这里只展示底层状态与调用顺序，未连接网络。真实连接还需要握手和对端身份验证。测试与基准里的固定数据只用于离线复现。

### 保护一组完整帧

- `Cipher.allocationSize()` 给出单个原生对象所需字节数。`Cipher.fromKeys(sendKey, receiveKey, localId, peerId, packetLimit=0)` 对应 `xrtRudpCipherCreate`。每个方向的密钥是恰好 32 字节的 `Buffer`，两者要不同。连接标识是非全零的 `c_uchar[16]`。同一轮密钥的包数上限传 0 时取上游默认值 16777216。发送计数从序号 1 开始。
- 调用期间借用密钥缓冲区，先检查长度再交给上游。原生对象持有独立副本，销毁时清除。仅创建线程可以操作。用 `finally` 确保调用 `close`，输入缓冲区由调用方另行处理。示例结束时用 `fill(0)` 覆盖输入缓冲区的内容。
- `seal` 接受完整帧，输出需要容纳 48 字节头部、帧数据和 16 字节标签。`inspect` 验证并复制明文，不推进接收窗口。`open` 再次验证，成功时提交接收状态。先判断返回码，再读取本次返回长度内的数据。认证失败、收到重复包和本地空间不足分别对应 `XRUDP_AUTH_FAILED`、`XRUDP_DUPLICATE` 和 `XRUDP_LIMIT`。失败时写入量为零，不修改输出和收发状态。
- 分离的输入可用 `bytes` 或 `Buffer`，输出用已经 `resize` 的独立 `Buffer`。输入输出重叠用 `sealInPlace`、`inspectInPlace` 或 `openInPlace`。传一个缓冲区、输入偏移和输入长度，输出从缓冲区起点开始。原地预读可能覆盖原报文，要再次提交时须保留原报文字节。
- `updateKey` 更新发送密钥，发送序号持续递增。通过 `state` 返回的快照检查 `SendKeyPending`，未得到确认时再次更新会返回 `XRUDP_BACKPRESSURE`。连接层负责可靠传送确认，乱序宽限期结束后由接收方调用 `retirePrevious`。

### 校验地址

- `Cookie.issue` 对应 `xrtRudpCookieCreate`，向调用方提供的缓冲区写入 40 字节。参数包含 32 字节密钥、16 字节非零域标识、32 字节 HELLO 摘要、地址和本地单调时钟读数。域标识和摘要分别用固定数组传入。示例用虚构摘要展示时间边界。实际应用须使用上游规定的完整 HELLO 摘要。
- `Cookie.verify` 使用当前密钥，轮换期可在其后显式传入上一把密钥。两个版本都接受 `bytes` 或 `Buffer` 校验值。时间与最大年龄都按微秒计，最大年龄传 0 选用 30000000 微秒。通过内容校验后，恰好达到上限仍有效，再过一微秒返回 `XRUDP_TIMEOUT`。地址校验只用于确认地址可达性，身份与业务授权由上层处理。

## Noise IK 协商

### 固定对端公钥

- `Noise.publicKey` 用 XRT 的 `xrtX25519Public` 推导本地公钥，输入输出各用独立的 32 字节缓冲区。示例每次运行都新建两把测试密钥。应用须妥善保存长期私钥，通过可信途径预先取得对端公钥。
- `Noise.open(role, secret, pin, prologue)` 创建 `Noise`。发起方和响应方分别传 `XRUDP_INITIATOR` 与 `XRUDP_RESPONDER`。两个密钥缓冲区必须各有 32 字节。原生构造期间复制密钥并混入上下文，调用返回后可清理输入。双方要按约定顺序编码相同的应用标识、版本、角色与连接标识。上下文和每次传入的协议参数各自最多 256 字节。
- 发起方先 `write`，响应方 `read` 成功后再 `write`，发起方最后 `read`。两次输出的长度分别为 96 和 48 加参数长度。准备最多 352 字节，按返回的长度缩短消息后再交给 `read`。每次成功写出后缓存那一份报文供重发，另行处理截止时间和重复包。短输出不会推进状态。
- `info` 返回状态和独立快照。`PeerVerified` 成立后才能读取已验证的公钥。`Complete` 表示密钥派生完成，此时才能读取握手摘要和通过 `peerParameters` 获取对端协议参数。检查返回状态、实际长度和协议约定。应用仍需确认对端存活、完成最终密钥确认和业务准入。

### 追加授权条件

- `Noise.withTrust(role, secret, pin, prologue, trust)` 同时要求固定公钥匹配和回调同意。只有响应方可以用 `Noise.responder(secret, prologue, trust)` 单独指定授权回调。两者返回 `AuthorizedNoise`，收发与状态接口和 `Noise` 一致。回调在创建线程执行，直到销毁才释放注册。
- `NoisePeer` 仅在当前回调有效。`matches` 可以直接比较 32 字节的 `bytes` 或 `Buffer`，确实需要保存时才使用 `copy`。查询要有界、非阻塞、无副作用，勿在其中消耗一次性凭据或重入、关闭当前对象。拒绝返回 `XRUDP_AUTH_FAILED`，回调抛出的异常原样交给调用方，两种情况都保留原状态。
- 本地策略接受身份和参数后，用 `createCipher(localId, peerId, packetLimit)` 将密钥交给一个独立的 `Cipher`。两个 16 字节标识须与上下文绑定，另一端交换顺序。创建失败可重试，成功后 `KeysTaken` 为真，再次请求会抛出代码为 `XRUDP_DONE` 的错误。两个对象各自在创建线程调用 `close`。

## 握手驱动

### 准备参数和接收槽

- `Handshake.parametersDefault()` 生成传输参数，`parametersEncode` 与 `parametersDecode` 读写固定 32 字节。连接与流额度按字节，空闲超时按毫秒，最大确认延迟按微秒。消息上限默认为 0，表示不接收消息流。检查解码状态后再使用返回值。
- 先把默认参数赋给 `HandshakeConfig.Parameters`。填写非零 16 字节 `Scope`。需要绑定应用上下文时将 `BindContext` 设为真并填写 32 字节 `ApplicationContext`。为假时给 XRT 传空指针，发起方采用全零上下文，响应方允许任意绑定的上下文。`TimeoutUs` 为 0 时默认 10 秒，显式设置时范围为 1000000 到 60000000 微秒。
- `Handshake.allocationSize()` 给出上游握手、Noise 和报文保护对象同时存活时的原生预算，另需计算分配器、语言所有权和回调。用 `Handshake.allocate()` 在收包前预留一个空槽。传入 `NoiseTrust` 时，槽从创建到关闭一直持有授权闭包，回调遵守上节的只读约定。成功启动或接收后槽只服务这一条连接。每个槽均应在创建线程关闭。

### 交换报文

1. 发起方用 `start` 传配置、32 字节私钥、预先信任的响应方公钥和单调时钟读数。用 `next(nowUs, output)` 取得状态、写入量和下次调度时间。按实际长度传递报文，最大为 312 字节。
2. 响应方用 `Handshake.retry` 根据当前地址校验密钥、作用域、缓存的本地公钥、来源地址、时钟和 HELLO 生成挑战。发起方调用 `input` 处理挑战，再调用 `next`。此阶段上层仍须限制每个来源和总负载。
3. 响应方使用预留槽的 `accept` 验证地址和固定公钥。若槽还持有授权回调，则两个检查都须通过。仅用回调授权时选 `acceptByTrust`，省去对端公钥参数。两种入口均可在当前校验密钥后传入上一把密钥。每把密钥都是 32 字节，不能用空缓冲区表示省略。未通过地址验证时可重用空槽。对已存在的连接标识，应把后续报文交给原来的对象。
4. 双方交替调用 `next` 和 `input`。由调用方保证来源地址正确。`XRUDP_TIMEOUT` 可能表示尚未到发送时间，结合 `info` 返回快照的 `Phase` 判断是否已失败。短输出不消耗发送机会。原生分配失败可能经检查通道抛出 `MemoryError`。已认证的进度可能保留在 `XRUDP_HANDSHAKE_PROOF`，可在原截止时间前调用 `next` 重试。
5. 仅在 `XRUDP_HANDSHAKE_ESTABLISHED` 后调用 `takeCipher`。过早或重复调用会抛出代码为 `XRUDP_BACKPRESSURE` 的错误。第 1 个包号已用于最终确认，业务从 2 开始。响应方在移交后仍可重发缓存的最终应答，保留到原截止时间。取出的 Cipher 可直接用于创建会话。

## 驱动会话

### 从握手移交到会话

1. 调用 `Session.configInit()` 获取默认值。默认只预留隐式双向字节流 1。每端的流容量 `StreamCapacity` 可选 1 至 64，实际预留 `2 * StreamCapacity - 1` 对收发缓冲区。`Local.MaxStreams` 不能超过它。用 `Session.allocationSize(config)` 检查配置和原生字节预算，结果包含移交的 Cipher。另算调用方的队列、分配器、语言对象和回调。
2. `Session.allocate(send)` 先保活发送函数并返回一个空槽。槽、握手、Cipher 都由创建线程串行操作。示例的[连接辅助函数](examples/fixtures/session_pair.xl)为两端生成临时材料并跑完第 27 课的握手。它把本地承诺的参数保存在 `Local`，从已认证的握手状态读取 `Role` 和 `PeerParameters`，分别填入 `Role` 和 `Peer`。
3. 握手完成后立即 `takeCipher()`，调用 `session.open(config, cipher, nowUs)`。此时下一个发送包号必须为 2，最大已收包号为 1，两个方向的密钥代次都为 1。只有成功才移交所有权。成功后通过任何别名再次访问 Cipher 都会报错，关闭空槽不会中断会话。配置错误或原生分配失败时可修正后用原对象重试。对分配异常捕获 `MemoryError`。无论是否成功，都在 `finally` 中分别关闭 Cipher 槽和会话。
4. 当前适配为每个 Cipher 增加一个共享指针槽、一次分配和每次访问的有效性检查。原生密钥保持唯一。发送回调和路径回调各持有一条可追踪的引用，释放会话时先销毁 XRT 对象，再丢弃回调。

### 调度与发送

- `write` 返回状态与已接纳字节数。部分写入时保留余下的字节。`finish` 结束本端发送。`read` 写入已调整长度的 Buffer，读取成功后按实际长度取数据并归还额度。无数据时得到 `XRUDP_BACKPRESSURE`，干净的流结束返回 `XRUDP_DONE`。
- 由调用方提供单调递增或相等的微秒时钟。写入、读取、收包后调用 `poll(nowUs)`，并按成功结果中的下次调度时间再次驱动。每次最多尝试一轮 8 个包。对端收到完整 UDP 报文后调用 `input(packet, nowUs)`。会话没有自己的套接字或后台线程。
- 发送函数只在 `poll` 中同步运行。返回 `XRUDP_OK` 前必须把报文交给传输层或复制到有界队列。用 `packet.size()` 取得长度，`packet.copyTo(buffer)` 只写入实际长度，空间不足返回假。`packet.copy()` 生成独立字节串。报文和目的地址只在当前回调中有效，禁止重入或关闭正在发送的会话。
- 队列满时返回 `XRUDP_BACKPRESSURE`，临时缺内存返回 `XRUDP_NO_MEMORY`，永久故障返回 `XRUDP_IO_ERROR`。前两种会保留待发内容，稍后重试。回调抛错时 XRT 按未接纳处理，调用者会收到异常。此时不要重新写入同一段数据。用 `state()` 查看 `OutputBackpressure`、已发送包数和终止原因。
- 需要多地址输出时，在第一次收发前用 `enablePaths(verified, send)` 登记握手验证过的地址。此后使用 `pathInput(source, packet, nowUs)`，路径发送函数多接收一个只读目的地址，用 `destination.copy()` 留下快照。`probePath` 发起验证。即使对端有数据到达，也须检查 `state()` 返回的快照中 `Path` 的活动地址与验证结果。

### 多流、消息和数据报

- `Session.streamConfigInit()` 默认选择字节流，`Priority` 范围为 0 至 3，`Weight` 为 1 至 16。调用 `streamOpen` 取得流编号，`streamNextEvent` 读取合并后的提示，空队列返回 `XRUDP_DONE`。用 `streamState(id)` 复核当前状态。`streamWrite`、`streamRead` 与 `streamFinish` 为指定的流操作。
- 两端握手前开启 `MaxMessageSize`，再用 `XRUDP_STREAM_MESSAGES` 打开消息流。`messageWrite` 整条提交，先用 `messagePeek` 查看完整长度，再用 `messageRead` 读取。短缓冲区返回 `XRUDP_TRUNCATED` 和所需字节数，原消息仍可重读。
- 需要不可靠数据报时，在创建前给 `Datagrams` 字段赋 `Datagrams.configInit()` 并调整队列预算。双方在收发前用 `datagramConfigure` 配置相同通道，`datagramChannelState` 读取通道状态。`datagramWrite` 使用当前时间和本地到期时间，`datagramPeek` 与 `datagramRead` 取出元数据和载荷。数据报受当前路径大小限制，丢包后不补发。
- `streamReset` 结束本端发送，`streamStop` 取消接收并丢弃未读数据，`stop` 用于默认流。两半都结束、已读完、包引用全部释放后才可 `streamRetire`，默认流不能回收。
- `shutdown(timeoutMs)` 开始双向可靠排空，时限为 1000 至 600000 毫秒。对端看到 `PeerRequested` 后须主动调用 `shutdown`。继续处理收包和定时器，等终止原因变为 `XRUDP_CLOSED` 并检查 `Shutdown.Succeeded`。传输完成不保证业务已处理。`abort` 用于立即终止，首次有效原因会保留。最后仍要调用 `close`。

## 使用真实 UDP 端点

第 32 至 35 课只访问本机的回环地址，使用系统分配的端口和每次新生成的密钥。第 33 课开始共用[双端辅助代码](examples/fixtures/loopback.xl)。先读完第 32 课再打开它，可以看到两个端点怎样交换可信的公钥与作用域。真实应用需要自行安排可信的身份信息来源。

### 端点和回调由谁管理

1. 用 `Endpoint.configInit()` 读取上游默认值。用 `Endpoint.loopback()` 准备 IPv4 地址，或传入 `6` 准备 IPv6 地址。两种地址分别绑定。端口为 0 时，由系统选择可用端口。
2. 启动 `NetEngine`，在它的 `post` 任务中调用 `Endpoint.bind`。输入的私钥为 32 字节，作用域为 16 字节，可选的固定公钥和应用上下文均为 32 字节。省略作用域会随机生成。监听端必须固定对端公钥或配置授权回调。绑定时复制所需材料，示例随后清空私钥缓冲区。
3. 绑定返回时为 `XRUDP_ENDPOINT_OPENING`。等打开回调到达，再通过 `info()` 读取实际端口。调用 `connect` 时，提供可信的目标地址、公钥、作用域和可选上下文。返回的 Peer 仍在协商，等确认回调后再发送业务数据。
4. `EndpointView`、`PeerView`、`StreamEventView`、`DiscoveryView`、`PunchView` 和 `EndpointError` 只在相应回调中有效。跨回调保存端点或 Peer 要先 `retain()`，保存事件或任务状态用 `copy()`。回调运行在工作线程上，不能在回调里等待同一线程处理后续事件。
5. 端点的 `close()` 可跨线程请求异步关闭。等待最终关闭回调后再停止引擎。每份拥有的端点或 Peer 引用都要 `release()`，单独释放引用不会请求关闭。最终状态和快照可在引擎销毁后读取。调用 `Peer.abort()` 可能同步触发 Peer 关闭回调。

### 三种收发方式

- 默认字节流使用 `write`、`read` 和 `finish`。写入结果只表示已接受的前缀长度。生产代码须保留未写完的后缀，收到可写提示后重试。收到可读提示后，循环读取至 `XRUDP_BACKPRESSURE`、`XRUDP_DONE` 或重置。第 34 课把读缓冲区缩小到两个字节，观察最后一个字节。反复写同一内容时，预先准备 `bytes` 或 `Buffer`，避免循环中重复构造字节字面量。
- 多路流使用 `streamOpen` 和 `streamState`，按流编号收发。消息流需在两端配置 `Session.Local.MaxMessageSize`。先 `messagePeek`，再用足够大的缓冲区 `messageRead`。读取整条消息时遇到 `XRUDP_TRUNCATED`，按返回的字节数扩容后再读。流事件是提示，处理时应重新查询状态。
- 数据报需在绑定前设置 `Session.Datagrams`，通信前在双方 `datagramConfigure` 相同通道。端点版本的 `datagramWrite` 接受相对生存时间，单位为微秒，0 关闭本条的发送过期限制。数据报可能丢失。需要可靠排空时显式 `shutdown`，双方都要参与，最后查看 `sessionState()` 的 `Shutdown.Succeeded`。

### 地址任务和异步结果

- `discover`、`punch` 和 `check` 都复用已绑定的套接字。前两项分别最多同时运行 4 和 2 个任务，受理成功返回任务编号，取消后仍有且仅有一次延迟回调，先于端点最终关闭。打洞完成只表示本地已接受发送。地址提示不能代替身份认证。
- 开启 `ConnectivityChecks` 时必须设置固定公钥和应用上下文。每个端点只能开始一次 `check`，传入 1 至 8 个可信候选地址和 1 至 10000 毫秒的时限。用 `checkInfo` 观察结果。已连接的 Peer 可用 `probePath` 验证候选路径。
- 默认关闭异步适配。绑定前同时设置 `AsyncOperations` 和 `AsyncBytes`，分别至多为 64 和 16 MiB。绑定的内存预算还要容纳这些预留。持有 Peer 的线程可使用 `OperationFuture.operationInit()` 准备请求，默认读流 1，容量 4096 字节。写入类请求随 `submitAsync` 复制数据。
- 第 35 课用事件把提交完成的通知发给主线程。主线程先 `waitFor`，再 `poll`，分别检查等待、Future 状态和协议结果。成功读取时可用 `data()` 复制字节，也可用 `copyTo` 写到预先调整过长度的缓冲区。使用 `errorDomain()`、`errorOperation()`、`errorMessage()` 查看可选的错误信息。
- `cancel()` 请求取消。工作线程已接手的请求以实际完成结果为准。丢弃观察者不会撤销已经受理的操作。每份 Future 引用都应在 `finally` 中 `close()`，最后一份引用释放后才归还已完成结果占用的配额，用 `asyncState()` 查询。

## 验证

上游单头和许可原样保存在 `vendor`。安装包的 `upstream.json` 记录两个内容相同的许可来源。原生静态和动态提供者共享同一版实现，动态提供者校验宿主布局和头文件哈希。独立契约、分配失败与线程测试放在 `test`，[报文工作负载](bench/wire.xl)、[发送恢复工作负载](bench/recovery.xl)、[有序流工作负载](bench/stream.xl)、[地址工作负载](bench/address.xl)、[报文保护工作负载](bench/cipher.xl)、[协商工作负载](bench/noise.xl)、[握手工作负载](bench/handshake.xl)、[会话工作负载](bench/session.xl)、[端点工作负载](bench/endpoint.xl)和[手写 C 对照](bench/reference.c)放在 `bench`。从仓库根目录运行 `python tools/check_xrudp.py --help`、`python tools/check_xrudp_host.py --help` 和 `python tools/check_xrudp_bench.py --help` 可查看验证命令。
