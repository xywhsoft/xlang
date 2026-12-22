# xssh 线格式与报文编解码

这个候选包采用 XRT 的 xssh 合并头。原生层含 586 个公开函数，当前面向 xlang 的接口覆盖线格式、报文编解码、通道窗口、关闭状态、回复队列、单通道管理、通道消息、全局消息、通道收发、终端参数、通道请求、多通道管理、传输层消息、KEXINIT 协商消息、传输状态、更新策略、传输对象、公钥、指纹、主机记录检查、密钥交换基础操作、密钥交换会话、连接级交换、认证消息、资源限制、认证方法、认证会话、转发报文、连接会话、统一会话核心、TCP 传输、TCP 会话、会话读取器、OpenSSH 密钥容器、客户端核心、流式会话、事件驱动客户端、客户端通道、会话请求、异步等待、入站连接接管和按主机名拨号的全部 586 个函数。只需本机数据即可运行以下示例。

| 顺序 | 运行命令 | 观察结果 |
| --- | --- | --- |
| 1 | `./xl run extlibs/xssh/examples/name_choice.xl` | `blue` 是按首选列表顺序找到的第一个共同名称 |
| 2 | `./xl run extlibs/xssh/examples/banner_retry.xl` | `8 12 22` 分别是起点、长度和包含换行的总消费量 |
| 3 | `./xl run extlibs/xssh/examples/wire_roundtrip.xl` | `42 5 3` 分别是标记、正文起点和长度，NUL 保留在正文里 |
| 4 | `./xl run extlibs/xssh/examples/signed_integer.xl` | `2` 是 −129 编码后的补码字节数，长度前缀另占四字节 |
| 5 | `./xl run extlibs/xssh/examples/packet_dimensions.xl` | `8 12 16` 依次为填充长度、长度字段的值、完整报文长度 |
| 6 | `./xl run extlibs/xssh/examples/packet_split.xl` | `5 3 16` 是补齐最后一个字节后取得的正文范围和下一位置 |
| 7 | `./xl run extlibs/xssh/examples/packet_padding.xl` | `1 16` 是下一序列号和写入长度，演示分两次填满临时区域 |
| 8 | `./xl run extlibs/xssh/examples/codec_commit.xl` | 准备报文后输出 `16 true 0`，提交后输出 `false 1`。改用 `writeAbort()` 观察序列号是否前进 |
| 9 | `./xl run extlibs/xssh/examples/codec_roundtrip.xl` | 在内存中往返一条三字节消息。`36 1 3` 分别是消费的字节数和明文中的载荷偏移、长度 |
| 10 | `./xl run extlibs/xssh/examples/channel_window.xl` | 输出 `8 4` 和 `8 22 2`。将发送窗口从 12 改为 9，观察剩余额度 |
| 11 | `./xl run extlibs/xssh/examples/channel_close.xl` | 本端发送 EOF 后输出 `false true`。双方都关闭后输出 `true` |
| 12 | `./xl run extlibs/xssh/examples/reply_queue.xl` | 查看队首后输出 `41 2`。随后取出 `41` 和 `12`，剩余数量依次减为 1 和 0 |
| 13 | `./xl run extlibs/xssh/examples/reply_resize.xl` | 容量用尽后扩容，取出的两个请求编号依次为 `7` 和 `9` |
| 14 | `./xl run extlibs/xssh/examples/core_open.xl` | 确认通道编号后，按对端给出的单包上限发送数据。输出 `7 12 16` 和 `84` |
| 15 | `./xl run extlibs/xssh/examples/core_accept.xl` | 接受通道并消费数据。输出 `20 12`，额度返还后窗口恢复为 `32` |
| 16 | `./xl run extlibs/xssh/examples/core_drain.xl` | 双方关闭后输出 `true 10`，取走已缓冲数据后输出 `0` |
| 17 | `./xl run extlibs/xssh/examples/message_open.xl` | 用开通请求与确认消息驱动通道状态，输出 `7 256 32` 和 `12 16` |
| 18 | `./xl run extlibs/xssh/examples/message_data.xl` | 从连续写入的两条消息中分别取出数据范围与 EOF 的接收方编号 |
| 19 | `./xl run extlibs/xssh/examples/message_packet.xl` | 在报文内直接定位数据，输出 `5 14 3` 和首字节 `65` |
| 20 | `./xl run extlibs/xssh/examples/message_reply.xl` | 将请求成功消息关联到应用编号 41，队列长度回到 0 |
| 21 | `./xl run extlibs/xssh/examples/message_global.xl` | 查看全局请求名称长度、回复标志和扩展字段，再读取失败回复 |
| 22 | `./xl run extlibs/xssh/examples/message_failure.xl` | 开通失败说明为 12 个 UTF-8 字节，语言标签为 5 个字节 |
| 23 | `./xl run extlibs/xssh/examples/io_send.xl` | 一个 6 字节的写入分两次提交，分别发送 4 和 2 字节，剩余窗口为 58 |
| 24 | `./xl run extlibs/xssh/examples/io_receive_window.xl` | 先准备 5 字节并观察可读数量，读取并返还额度后窗口恢复为 32 |
| 25 | `./xl run extlibs/xssh/examples/io_inspect.xl` | 在错误流上找到换行符的位置 4，消费首行后还剩 4 字节 |
| 26 | `./xl run extlibs/xssh/examples/io_blocks.xl` | 比较引用、接管和缓冲链移动，最终队列含 14 字节 |
| 27 | `./xl run extlibs/xssh/examples/io_pool.xl` | 两条流共享预算。关闭队列后池内在用块数回到 0 |
| 28 | `./xl run extlibs/xssh/examples/pty_modes.xl` | 写入并逐项读取回显和输入速率，结果为 `53 1` 和 `128 38400` |
| 29 | `./xl run extlibs/xssh/examples/pty_size.xl` | 读取接收方编号、回复标记和终端名长度，窗口有 80 列、24 行 |
| 30 | `./xl run extlibs/xssh/examples/pty_nested.xl` | 从完整消息中定位 6 字节的模式表，其中有一项，操作码为 1、值为 3 |
| 31 | `./xl run extlibs/xssh/examples/request_env.xl` | 读取变量名和值的字节范围，在值中读出零字节 |
| 32 | `./xl run extlibs/xssh/examples/request_window.xl` | 区分窗口大小和流量控制通知，观察回复标志 |
| 33 | `./xl run extlibs/xssh/examples/request_exit.xl` | 分别读取状态码和退出说明。两个汉字占 6 个 UTF-8 字节 |
| 34 | `./xl run extlibs/xssh/examples/request_subsystem.xl` | 比较普通消息的扩展字段和专用接口返回的名称，二者相差 4 字节长度前缀 |
| 35 | `./xl run extlibs/xssh/examples/request_break.xl` | 读取中断持续时间 250 毫秒和请求回复标志 |
| 36 | `./xl run extlibs/xssh/examples/channels_open.xl` | 创建一个本端通道，收到确认后读取对端编号 41 和窗口 64 |
| 37 | `./xl run extlibs/xssh/examples/channels_accept.xl` | 解析开通请求并接受，显示入站标志、对端编号和单包上限 |
| 38 | `./xl run extlibs/xssh/examples/channels_tokens.xl` | 按需预留回复容量，取出令牌 72 后还有一项等待回复 |
| 39 | `./xl run extlibs/xssh/examples/channels_iterate.xl` | 遍历三个通道，按本端编号 0、1、2 依次返回 |
| 40 | `./xl run extlibs/xssh/examples/channels_removed.xl` | 开通失败后移除通道，观察器收到编号 0，集合回到空状态 |
| 41 | `./xl run extlibs/xssh/examples/transport_debug.xl` | 调试提示要求显示。两个汉字占 6 字节，语言标签占 2 字节 |
| 42 | `./xl run extlibs/xssh/examples/transport_service.xl` | 在同一个缓冲区顺序写入请求和确认，两个服务名分别从偏移 5、14 开始 |
| 43 | `./xl run extlibs/xssh/examples/transport_disconnect.xl` | 输出应用主动断开的原因码 11、说明长度 4、语言标签长度 2 |
| 44 | `./xl run extlibs/xssh/examples/transport_sequence.xl` | 读取未实现消息的序列号 42，整条消息共 5 字节 |
| 45 | `./xl run extlibs/xssh/examples/transport_extensions.xl` | 顺序读取两项扩展的名称和值，长度分别为 `5 4`、`4 2` |
| 46 | `./xl run extlibs/xssh/examples/kex_defaults.xl` | 读取上游客户端默认值，显示主机密钥类型和压缩偏好 |
| 47 | `./xl run extlibs/xssh/examples/kex_proposal.xl` | 让 XRT 填入随机标识，读回标识的偏移和长度，不输出其内容 |
| 48 | `./xl run extlibs/xssh/examples/kex_selection.xl` | 在内存中生成双方消息，定位客户端列表中选中的名称 |
| 49 | `./xl run extlibs/xssh/examples/kex_features.xl` | 从服务端视角查看首次协商时两端对扩展信息和严格顺序的支持 |
| 50 | `./xl run extlibs/xssh/examples/state_identification.xl` | 先后确认两端的标识，比较原始状态与两次提交后的快照 |
| 51 | `./xl run extlibs/xssh/examples/state_rules.xl` | 查看两个方向的消息额度和原始空规则的差别 |
| 52 | `./xl run extlibs/xssh/examples/state_prepare.xl` | 在内存中完成一轮状态推进，观察动作掩码 3、7 和打开状态 |
| 53 | `./xl run extlibs/xssh/examples/state_close.xl` | 查看协议关闭与状态内容清空的结果 |
| 54 | `./xl run extlibs/xssh/examples/rekey_time.xl` | 把 500 毫秒转换为时钟上的半秒，比较到期前和到期时的建议 |
| 55 | `./xl run extlibs/xssh/examples/rekey_budget.xl` | 观察最后一个允许的包和被拒绝的下一包，计数停在 3 |
| 56 | `./xl run extlibs/xssh/examples/rekey_directions.xl` | 仅更新发送方向，接收字节数保持 48 |
| 57 | `./xl run extlibs/xssh/examples/rekey_request.xl` | 两个方向分开更新，完成后才清除主动请求标记 |
| 58 | `./xl run extlibs/xssh/examples/transport_retry.xl` | 撤销尚未入队的写入并重试，提交后序号才增加 |
| 59 | `./xl run extlibs/xssh/examples/transport_read.xl` | 从带前缀的输入中检查、读取并提交一个协商包 |
| 60 | `./xl run extlibs/xssh/examples/transport_policy.xl` | 使用自定义时限查询更新建议，关闭协议后检查状态 |
| 61 | `./xl run extlibs/xssh/examples/transport_exchange.xl` | 在内存中传递两端的初始提案，检查双方所处的阶段 |
| 62 | `./xl run extlibs/xssh/examples/hostkey_blob.xl` | 写入一个 SSH 公钥，比较通用算法字段和具体公钥的长度 |
| 63 | `./xl run extlibs/xssh/examples/hostkey_text.xl` | 解析 OpenSSH 公钥行，取出注释并解码和比对完整公钥 |
| 64 | `./xl run extlibs/xssh/examples/hostkey_verify.xl` | 用公开测试向量核对 Ed25519 签名验证结果 |
| 65 | `./xl run extlibs/xssh/examples/hostkey_fingerprint.xl` | 查询长度并输出 OpenSSH 格式的 SHA256 指纹 |
| 66 | `./xl run extlibs/xssh/examples/known_hosts_line.xl` | 读取单行主机记录，解码并比较公钥 |
| 67 | `./xl run extlibs/xssh/examples/known_hosts_patterns.xl` | 比较通配符、排除条件和非默认端口 |
| 68 | `./xl run extlibs/xssh/examples/known_hosts_cursor.xl` | 跳过注释，显示坏行和有效记录的行号 |
| 69 | `./xl run extlibs/xssh/examples/known_hosts_trust.xl` | 比较单独匹配和后续撤销记录的判定 |
| 70 | `./xl run extlibs/xssh/examples/known_hosts_hashed.xl` | 使用公开测试向量，核对哈希记录的主机与端口 |
| 71 | `./xl run extlibs/xssh/examples/method_init.xl` | 读取示例初始消息中的字段位置 |
| 72 | `./xl run extlibs/xssh/examples/method_reply.xl` | 从带前缀的回复中取得三个字段 |
| 73 | `./xl run extlibs/xssh/examples/method_transcript.xl` | 检查、测量并保存双方的版本与提案 |
| 74 | `./xl run extlibs/xssh/examples/method_pair.xl` | 生成临时密钥对，核对公开部分并清理私钥 |
| 75 | `./xl run extlibs/xssh/examples/method_digest.xl` | 用教学数据演示摘要和派生输出的空间要求 |
| 76 | `./xl run extlibs/xssh/examples/session_events.xl` | 查看会话的空闲和终止事件 |
| 77 | `./xl run extlibs/xssh/examples/session_proposal.xl` | 得到客户端提案中选定的算法、主机密钥类型和加密算法的名称长度 |
| 78 | `./xl run extlibs/xssh/examples/session_client.xl` | 客户端准备首条方法消息，读取公钥并撤销未发送的输出 |
| 79 | `./xl run extlibs/xssh/examples/session_retry.xl` | 扩容重试，依次提交传输层和会话层 |
| 80 | `./xl run extlibs/xssh/examples/session_server.xl` | 服务端读取客户端消息并取得待签名的 32 字节摘要 |
| 81 | `./xl run extlibs/xssh/examples/exchange_version.xl` | 在传输提交前撤销或更改版本串 |
| 82 | `./xl run extlibs/xssh/examples/exchange_pool.xl` | 检查连接级记录占用和归还的缓冲池块 |
| 83 | `./xl run extlibs/xssh/examples/exchange_record.xl` | 将双方版本和提案复制到一个缓冲区并读取协商结果 |
| 84 | `./xl run extlibs/xssh/examples/exchange_inspect.xl` | 进入只读回调，读取当前事件和算法 |
| 85 | `./xl run extlibs/xssh/examples/exchange_prepare.xl` | 在可写回调里准备消息，将输出留给调用方 |
| 86 | `./xl run extlibs/xssh/examples/auth_notice.xl` | 读取公告中文本和语言标记的字节长度 |
| 87 | `./xl run extlibs/xssh/examples/auth_request.xl` | 量取、封装和解析请求字段 |
| 88 | `./xl run extlibs/xssh/examples/auth_prompts.xl` | 按顺序读取提示文字和回显设置 |
| 89 | `./xl run extlibs/xssh/examples/auth_choices.xl` | 逐条读取合成响应的长度和下一位置 |
| 90 | `./xl run extlibs/xssh/examples/auth_budget.xl` | 检查消息计数、字节数和超时决策 |

安装匹配的包后，在 SDK 根目录执行命令。在源码目录试用时把 `XLANG_PACKAGE_PATH` 设为仓库的 `lib/bindings` 绝对路径。

## 读写游标

`WireReader` 在每次调用时借用 `bytes` 或 `Buffer`。`WireWriter` 把 `Buffer` 的当前长度作为容量，先调用 `resize` 准备空间。两者的 `init` 返回原生布尔值和初始位置。省略位置时默认从零开始。每次读写把原生状态码放在首位，把下一位置放在末位。检查 `XSSH_OK` 后再使用输出字段。空间不足会返回 `XSSH_ERROR_SPACE`。输入不足会返回 `XSSH_NEED_MORE`，保留已有字节并从返回的原位置重试。

`WireRange.Offset` 和 `Size` 是从零开始的字节位置和长度。范围对应本次输入，名称匹配时对应首选列表。它不持有缓冲区或指针。保留原始数据直到读完，修改内容或缩短缓冲区后需要重新解析。整数读取给出编码区段，带符号读取还返回负号标志。写入整数时传入绝对值的大端字节串。

`reserveInputs` 检查给定输出长度和一组不可变输入，默认计数 −1 选择全部元素，非负计数取可用前缀，超过实际长度会截短，其他负数引发语言错误。编译器在调用期间构造描述数组，失败时释放已持有的输入。普通读写只重建栈上的借用记录，将输出位置和范围作为标量或值记录返回。代码中的字节字面量、转换、数组和 `toBytes()` 可能另有开销。

## 普通报文

1. 用 `Packet.measure` 取得填充长度和报文长度。给输出预留额外四字节放长度字段。块长为零表示八字节，读取上限为零表示默认的 35,000 字节。
2. 用 `writeSecure` 让系统随机源填充，或用 `securePadding` 填充独立缓冲区。这里的随机填充不提供加密或身份认证。
3. 用 `Packet.read` 读取报文。成功时 `PacketView.Sequence` 是原序列号，返回的下一序列号按 32 位无符号数回绕，正文和填充区段指向本次输入。将 `trackSequence` 设为 `false` 等同于向上游传空序列号指针，视图序号为零，输入序号原样返回。
4. 如需自定义填充，`Packet.write` 的同步回调可以多次向 `Padding` 追加数据。每次写入前检查剩余容量，超长会返回 `false` 并保留已写部分。原生临时区未经初始化，回调返回成功也必须填满才允许提交。回调返回 `false` 或短写对应 `XSSH_ERROR_CALLBACK`，抛出的语言错误则传回调用方。失败保持原写入位置、原缓冲区和序列号。不要在回调里调整输出容量，回调返回后不能继续使用 `Padding`。

## 有状态报文编解码

使用 `PacketCodec.open()` 创建编解码器，用 `writeMeasure` 测量空间，确认目标缓冲区已调整到所需大小。`writePrepare` 成功后，`writePending` 为真。等整个报文被发送队列接受后再调用 `writeCommit`。完全没有交给传输层的报文可以用 `writeAbort` 撤销。处理部分写入时保留原报文和未发送的位置。

`inspect` 可以在输入不完整时查询所需空间。读取后先检查返回码，再按返回的范围访问对应缓冲区。填充回调结束后，临时的 `Padding` 视图失效。回调中不能再次进入同一个编解码器。使用结束后关闭 `PacketCodec` 或单独持有的 `AesGcm` 对象。范例仅演示内存中的编解码，不建立 SSH 会话。

## 通道窗口与关闭

`Channel.windowInit` 返回成功标志和窗口初值。先用 `sendLimit` 判断可以发送多少字节，再在数据成功入队后调用 `sendCommit`。收取数据时用 `receiveCommit`，应用取走数据后用 `receiveConsume`。用 `receiveAdjustReady` 和 `receiveAdjustLimit` 判断是否需要通告返还额度以及最多可返还多少。通告成功入队后才调用 `receiveAdjustCommit`。主动增加窗口用 `receiveGrantCommit`。

`Channel.stateInit()` 创建已打开的状态。EOF 仅关闭单向数据流。对端先发出关闭消息时，`closeReplyNeeded` 指示本端需要回应。双方都完成关闭后，`closed` 才会返回真。

窗口和关闭状态均按值传递。每次提交返回状态码和新值。检查 `XSSH_OK` 后，后续操作应使用返回的新值。输入值保持不变，失败时仍可保留原状态。这两节只演示流量控制和生命周期，不涉及网络连接。

## 按顺序匹配回复

`ReplyQueue.open(capacity)` 创建一个由当前线程管理的队列。每个独立的回复序列使用自己的队列。请求成功发出且需要回复时，用 `push` 登记应用分配的 64 位编号。实际发送前应预留位置，以免发送后无法登记。`count` 是当前等待回复的数量。`front()` 查看队首，`pop()` 消费队首。两者都返回状态码和编号。空队列返回 `XSSH_ERROR_PROTOCOL` 和 0，成功时编号也可能为 0，应以状态码为准。

当 `push` 返回 `XSSH_ERROR_SPACE` 时可以扩容后重试登记。`resize` 保持已有编号的顺序。容量可以为 0，但不能小于待处理数量。容量不合法时返回 `XSSH_ERROR_ARGUMENT`，扩容分配失败时会抛出 `MemoryError`，原队列仍可使用。用完调用 `close()`，同一队列的所有别名同时失效。

## 单通道管理

`Core` 将通道编号、窗口和关闭状态组合在一个 `ChannelCore` 值中。`openInit` 用于本端发起的请求，等待对端确认或拒绝。`acceptInit` 用于接收对端请求，发送确认或拒绝后再提交相应状态。`ids` 的三个结果分别表示编号是否可用、本端编号和对端编号。对端发来的数据和窗口通知必须指向本端编号。`confirmationCommit` 和 `acceptInit` 只使用已解析消息中的编号和额度，消息格式、类型和附加数据应在上层检查。

每次提交前保留当前值，成功后切换到返回的新值。`Window` 和 `State` 是快照。关闭后不能再发送数据，仍可用 `dataConsume` 标记已从应用缓冲区取走的字节。`clear` 返回已清空的副本，应用自行管理实际数据和回复队列。

## 通道和全局消息

`ChannelMessage` 处理开通、确认、拒绝、额度调整、普通和扩展数据、EOF、关闭以及请求与回复。`GlobalMessage` 处理不带通道编号的请求和回复。它们处理一条完整消息的正文，外层报文由 `Packet` 或 `PacketCodec` 处理。写入前先把 `Buffer` 的长度调到可用空间。写入函数的最后一个参数是起始位置，默认从 0 开始。返回状态码和写入后的结束位置。位置或容量不合要求时保留原位置与原内容。

读取函数接受 `bytes` 或 `Buffer`。只传输入时，整个输入都属于这一条消息。若缓冲区仍有空余，或存在前后缀，另传 `WireRange` 指定实际范围。`Offset` 从 0 开始，`Size` 是字节数，指定 0 表示空范围。可直接传入 `PacketView.Payload`。成功结果里的各个范围都相对原输入计算。保存范围时还需保留对应的原始内容。缓冲区重用后，旧范围不再代表原消息。

先检查状态码。显式范围越界返回 `XSSH_ERROR_ARGUMENT`，消息截断通常返回 `XSSH_NEED_MORE`，类型不匹配或固定消息带多余字节返回 `XSSH_ERROR_PROTOCOL`。开通消息、可扩展请求和全局成功回复会把剩余内容保留为专用字段。应用应按已识别的消息类型另外解释它们。这里的范例全部使用本地内存。

## 通道收发

`ChannelIo.open(core, config)` 保存一份独立的 `ChannelCore`。用 `ChannelIo.configInit()` 取得默认限额。接收限额至少应覆盖本端接收窗口，普通数据与标准错误流共用各方向的总限额。可选的第三个参数 `ChannelPool` 可供多个队列共用。队列会持有池直到清理。创建后使用队列上的确认、窗口、EOF 和关闭操作，原先传入的值不会同步变化。用 `snapshot()` 取当前状态。

- 发送时先写入队列，接着调用 `sendPrepare(stream, output)`。结果包含状态、完整通道消息在输出中的范围和新的结束位置。下游接受消息后才调用 `sendCommit()`。下游暂时无法接收时用 `sendAbort()` 保留队首，稍后重试。`XSSH_NEED_MORE` 可能表示队列为空或远端窗口已用尽。
- 接收时将通道编号和数据正文传给 `receivePrepare`。可将 `ChannelMessage.readData` 返回的 `Data` 范围与原缓冲区一起传入。准备成功后，`receiveCommit()` 使数据可读，`receiveAbort()` 放弃本次输入。一条通道同时只能有一项待提交操作。
- `read` 复制并消费数据。只查看时用 `readBuffer`。回调内的 `ChannelInput` 支持查询大小、查找和复制部分内容，离开回调即失效。回调中不能再次操作同一队列。需要时在返回后调用 `consume`。在实际发出窗口调整消息后，用 `adjustSend` 登记返还的额度。
- `write` 复制输入。`ChannelBlock.copy` 先把数据复制到独立块，随后 `writeRef` 由原生释放回调管理引用，`writeBorrow` 按流跟踪实际发送进度。两种写入成功后均可关闭调用方的块句柄。`writeTake` 只接管无其他引用的非空块，成功后 `taken` 为真。`writeBuffer` 成功时移走 `ChannelChain` 中的数据。失败时输入仍归调用方。
- 在创建线程使用并关闭这些对象。`closeSend` 和 `closeReceive` 只更新协议状态。`clear()` 丢弃队列、结算已缓冲的数据并返回通道状态，此后不能继续收发。请在 `finally` 里用 `close()` 释放本地句柄。

## 终端参数

`ChannelPty` 读写完整的伪终端分配请求。`Terminal` 和 `Modes` 是相对原始消息的范围，可直接传入对应的读取函数。这里只处理内存中的消息，范例无需连接服务器。

使用 `TerminalModes.write` 逐项写入模式，再调用 `finish` 添加结束标记。将实际写入的内容作为 `ChannelPty.write` 的最后一个数据参数。每项占 5 字节，另留 1 字节给结束标记。空模式表也可以传入空字节串。

`TerminalModes.read` 先验证长度，返回包含 `Count`、`Index` 和 `Unsupported` 的游标。每次调用 `next` 都要传入同一份未改动的输入，使用返回的新游标继续读取。游标只保存范围和进度，不持有底层地址。遇到操作码 160 及以上时，按协议保留已经识别的各项并设置 `Unsupported`。若结束标记后仍有数据，读取会返回协议错误。

## 通道请求

`ChannelRequest` 负责内存中的消息编解码，不会执行消息所描述的操作。`Shell`、`Exec`、`Subsystem`、`Env` 和 `Break` 的写入方法可以设置回复标志。`WindowChange`、`XonXoff`、`Signal`、`ExitStatus` 和 `ExitSignal` 使用协议规定的无回复格式。信号名使用 `TERM` 等短名，可先用 `signalValid` 检查。

读取方法接受完整的请求消息，包括通道消息类型、编号、请求名称、回复标志及参数。若一份输入包含多条消息，另传 `WireRange` 限定当前消息。名称、文本及二进制字段的结果范围都从原输入开头计算。只有状态为 `XSSH_OK` 时才使用返回的字段。对于未知请求类型，使用 `ChannelMessage.readRequest` 查看通用字段。

## 多通道管理

`Channels.init(Channels.configInit())` 创建有数量和内存上限的集合。可选的第二个参数是共享的 `ChannelPool`。`open()` 创建等待确认的本端通道，`accept` 读取完整开通请求并创建等待本端决定的通道。两者返回状态和本端编号，编号 0 也有效。先判断状态，再使用编号。若 XRT 同时报告运行时错误，调用会抛出异常，例如超过 `MaxChannels` 时的 `RangeError`。

- `lookup` 返回是否找到和可保留的状态快照。`resolve` 返回是否找到、通道核心快照和待回复数量。未找到时不要使用其余结果。
- 通过 `visit` 更新通道状态、预留回复容量和处理令牌。`ChannelRef` 只在回调内有效。`iterate` 的游标按本端编号升序返回快照，离开回调时自动结束，也可以用 `finish` 提前结束。回调内不得再次操作同一个集合。
- 正常关闭的通道要先消费完数据和回复，再用 `remove` 移除。开通失败的通道也可移除。`discard` 直接丢弃指定通道。移除活跃通道会引发状态错误。
- `onRemoved` 保留一个同步观察器。再次注册会替换旧观察器，`stopObserving` 取消观察。通知发生在删除完成后，观察器抛错也不会恢复通道。`clear` 取消观察并一次性释放集合内容，不会逐个通知。清理后不能继续操作。请在创建线程的 `finally` 中调用 `close()` 释放句柄。

## 传输层消息

`TransportMessage.messageType` 只查看首字节。随后用对应的 `read…` 检查整条消息。可传入独立的 `bytes`、`Buffer` 或另附 `WireRange` 限定范围。写入时可指定起始位置，返回值包含状态码和写完的位置。NEWKEYS 和 NEWCOMPRESS 仅编解码单字节通知，调用它们不会改变传输状态。

`ExtensionInfo.write` 将两个 `array<bytes>` 中同一位置的名称和值配对。名称按上游规则检查，值允许任意字节。默认 `count=-1` 要求数组等长，长度不一致或 `count < -1` 会在调用前抛出错误。非负 `count` 表示配对上限，实际写入的项数取上限及两个数组长度中的最小值。

`ExtensionInfo.read` 预检完整消息并返回游标。请将同一份未改动的输入和上次返回的游标传给 `next`。游标的 `Position` 相对于消息起点，返回的名称和值都相对于原始输入起点。游标不持有输入。遇到越界或结束时，`next` 返回 `false` 和原游标。若要在迭代期间重用缓冲区，先调用 `toBytes()` 并从快照开始读取。

## KEXINIT 协商消息

`KexInit.defaults(role, initial)` 返回状态和 5 个字符串，依次为协商算法、主机密钥算法、双向共用的加密算法、消息认证算法及压缩算法偏好。首次协商与后续协商的扩展标记不同。

- 构造消息时优先使用 `writeSecure`。它调用 XRT 生成随机标识。`writeSecureCustom` 允许分别设置两个方向的偏好列表。`write` 和 `writeCustom` 接受显式的 16 字节标识，便于复现离线测试。
- `read` 检查整条消息并给出字段范围。`negotiate`、`features` 和 `guessSkip` 始终先传客户端消息，再传服务端消息。两条消息可同为 `bytes` 或同为 `Buffer`，也可在每个输入后紧跟一个 `WireRange`。每次调用都重新解析这两段输入。
- `negotiate` 选择的名称范围以原始客户端输入为基准。若某个方向无需单独选择消息认证算法，对应范围为空。`features` 和 `guessSkip` 的角色指本端，后者按本次匹配结果判断对端预发报文是否应跳过。
- 这些方法处理消息和偏好匹配。范例不建立网络连接，也不执行密钥交换或身份验证。

## 传输状态

`Transport.init` 创建一个 `TransportState` 值。`kexRulesInit` 和 `kexRuleSet` 按方向设置方法消息额度。`kexConfigure` 的原始输入和 `KexInit.negotiate` 顺序相同，客户端在前，服务端在后。请保留原始输入和范围，直到配置结束。配置完成后状态只保存计数和标记。

- `Check` 方法只查询是否允许该动作。`Commit` 返回状态码和新快照，原快照保持不变。只在成功后采用新快照。实际接入时由同一个执行流按顺序提交状态，发送端等待报文可靠入队，对端报文须先通过验证并解析完成。
- `newKeysCommit` 还返回动作掩码，由调用者按方向处理。该接口记录协议状态，不切换密钥，也不收发数据。`authSuccessCommit` 记录协议层已经确认的成功事件，不能用它完成身份认证。
- `close` 和 `clear` 都会返回新快照。关闭或清空状态不会操作套接字。请将结构字段视作只读，避免手动修改内部标记和计数。

## 密钥更新策略

`Rekey` 只管理计数、计时和更新建议。`init(timerSeconds)` 采用上游默认策略。需要自定义时，从 `policyInit()` 的返回值开始修改，再调用 `init(policy, timerSeconds)`。传入的单调时钟读数使用秒，配置字段 `TimeLimitMs` 使用毫秒。

在处理每个包之前，调用对应方向的 `reserveSend` 或 `reserveReceive`。先检查状态码，再看决策。只有状态码为 `XSSH_OK` 且决策允许当前包时才采用返回的新状态。

- `XSSH_REKEY_NONE` 表示已登记，尚未达到更新阈值。
- `XSSH_REKEY_RECOMMENDED` 表示已登记，应该启动更新。
- `XSSH_REKEY_REQUIRED` 表示额度已耗尽，未登记当前包。此时即使状态码为 `XSSH_OK`，也不能再用原密钥处理该包。

`check` 只查询当前建议。实际切换写入或读取密钥时分别调用 `resetSend`、`resetReceive`，双方都生效后用 `complete` 清除请求标记。只有两个方向同时切换时才用 `reset`。这些操作都返回新快照。

## 传输对象

`TransportCore.init(role, timerSeconds)` 创建每条连接独占的传输对象。可以在时间后传入 `RekeyPolicy` 和包长上限。时钟读数用秒。对象管理传输状态、编解码器和计数器。应用负责网络读写与身份校验。教学范例只在内存中传递提案。

1. 交换版本行后分别调用 `identificationCommit` 确认本端和对端。通过 `snapshot()`、`budget()`、`writeInfo()` 和 `readInfo()` 获取独立快照。
2. 准备输出时调用 `writePrepare`，它使用上游默认的安全随机填充。成功后将有效字节加入发送队列，再调用 `writeCommit`。如未入队可调用 `writeAbort` 并丢弃这次输出。使用 `writePrepareWithPadding` 时，填充回调只能同步访问传入的临时区域，不能在其中重入或关闭该对象。
3. 调用 `inspect` 检查输入需求。`readPrepare` 返回状态码、报文视图、下一位置和工作区标志。成功时，标志为真表示字段偏移相对于明文工作区，否则相对于原始输入。使用视图期间保持对应字节不变。若输入不足，补齐后从原位置重试。处理成功后调用 `readCommit`。对已消费的包调用 `readAbort` 会关闭传输。
4. 调用 `kexConfigure` 时始终先传客户端提案再传服务端提案，选择结果的偏移应对应同一对输入。分方向提交密钥切换，并核对 `readKeysPending` 和 `writeKeysPending`。用 `canApplication` 检查对应方向能否传应用消息。

所有操作都在对象所属线程执行。`shutdown()` 结束协议，`clear()` 清理原生状态。无论中途是否发生错误，都要在 `finally` 中调用 `close()` 释放对象。释放后所有别名失效。

## 公钥、签名与指纹

`HostKey.readPublicKey` 读取完整 SSH 公钥 blob 的算法名和余下的参数区。`readSignature` 读取算法名与签名字节，拒绝尾随数据。两者及其 `readEd25519PublicKey`、`readEd25519Signature` 专用版本均接受 `bytes` 或 `Buffer`，可用 `WireRange` 选择输入片段。成功时偏移相对于原始输入。专用版本还会检查算法和字段长度。`writeSignature`、`writeEd25519PublicKey` 和 `writeEd25519Signature` 支持从已有长度续写，第二个返回值是写入后的总长度。

- `readLine` 按字节返回文本中的选项、算法、Base64 与注释范围。将同一行和原样保留的字段传给 `decodeLine` 或 `matchLine`。按 `BlobSize` 准备解码缓冲区，返回的公钥视图相对于该缓冲区。只有状态码为 `XSSH_OK` 才能使用内容。`matchLine` 直接与完整二进制公钥比较。
- `verifyEd25519` 接受完整 SSH 公钥 blob、完整 SSH 签名 blob 和原始消息。应用还需独立核对公钥是否受信。验签范例使用 RFC 8032 公开测试数据。
- `digestSha256` 需要至少 `XSSH_FINGERPRINT_SHA256_SIZE` 字节的输出。`fingerprintSizeSha256` 返回文本长度，调用 `fingerprintSha256` 前应再多留 1 字节写入结尾零。请为输入与输出使用不同的缓冲区，同一 `Buffer` 同时读写会触发 `RuntimeError`。

## 主机记录检查

`KnownHosts` 处理调用方提供的 `known_hosts` 文本。它不会打开用户文件、联网或修改信任记录。范例只使用固定的本机测试数据。

- `readLine` 读取单条记录。`init(source)` 创建文本游标，`next(source, cursor)` 返回状态码、新游标和条目。每次都传同一份未修改的源文本并保存新游标。空行和注释会被跳过，行号从 1 开始。`XSSH_NEED_MORE` 表示到达文本末尾。所有文本范围相对于原始文本，`decodeLine` 返回的公钥范围相对于解码输出。
- `matchPatterns`、`matchLine` 和 `matchHashedLine` 检查主机名，`matchKey` 单独比较完整公钥。传入未加方括号的主机名并另传端口。非默认端口的记录写为 `[host]:port`。否定规则优先。`hash`、`hashSize` 和 `writeHash` 需要 20 字节盐。文本输出容量需比查询结果多 1 字节。
- 核对主机时，将可信配置的完整内容、目标主机名、端口与 SSH 公钥 blob 一起传给 `check`。先检查状态码，再检查 `Trust`。只有 `XSSH_KNOWN_HOST_TRUST_MATCH` 表示已有记录与该公钥匹配。`REVOKED` 优先于匹配，`CERT_AUTHORITY` 只提供证书机构候选，仍需验证主机证书。`NEW`、`CHANGED`、`INVALID` 都不能作为匹配依据。公钥匹配与服务器签名验证是两个步骤。
- `init` 和 `check` 默认使用 `XSSH_KNOWN_HOST_DB_STRICT`。严格模式的坏行可通过 `Entry.LineNumber` 定位。显式传入 `0` 才会采用上游的宽松行为。对调用错误，`check` 返回非零状态，且判定默认为 `INVALID`。

## 密钥交换基础操作

`KexMethod` 直接调用 XRT 提供的 SSH 接口。范例使用本机数据，其中的简化消息只用于演示格式。建立实际连接还需要校验服务端公钥和签名，并按协议推进状态。

- `writeInit` 和 `writeReply` 允许从指定位置续写。`readInit` 和 `readReply` 接受 `bytes` 或 `Buffer`，也可指定 `WireRange`。返回的偏移相对于整个输入。读取时会检查消息类型和尾随字节。
- `validateTranscript`、`measureTranscript`、`writeTranscript` 的四段输入依次为客户端版本、服务端版本、客户端提案和服务端提案。版本行不含换行符，提案不含外层包头。写入成功时返回各段在输出区内的位置和写入后的总长度。
- `keyPair` 使用 XRT 的随机源生成临时密钥对。`publicKey` 得到对应的公钥，`shared` 使用对端的公开部分计算共享结果。以上固定长度数据都用 32 字节，输入和输出分别使用独立的缓冲区。不要把私钥或共享结果转换为不可擦除的字符串。
- `hashSha256` 在上述四段输入之后依次接收主机公钥、客户端与服务端临时公钥、共享结果和摘要输出区。`deriveSha256` 的输出长度由已调整的缓冲区长度指定，交换摘要和会话标识均为 32 字节，标签使用 A 到 F 的字节值。调用者应在 `finally` 中使用 `wipe` 清零仍在使用的临时私钥、共享结果和派生数据区，再释放或调整缓冲区。`wipe` 只清理当前缓冲区的有效长度。

## 密钥交换会话

`KexSession` 在同一线程上与同一角色的 `TransportCore` 配对使用。一个连接在更新密钥时继续使用这两个对象。完整双端流程见 [kex_duplex.xl](test/kex_duplex.xl)，其中的固定数据来自上游公开测试，仅供离线复验。

1. 双方提交协议版本和 KEXINIT 后，调用 `begin`。按客户端、服务端的顺序分别传入版本行和提案。客户端传入空主机密钥，服务端传入 SSH 格式的公钥。`begin` 使用 XRT 安全随机源。显式传入 `beginWithPrivate` 的 32 字节临时私钥由调用者在 `finally` 中用 `KexMethod.wipe` 清理。
2. `nextEvent` 提示下一步。`negotiation` 返回相对于原客户端 KEXINIT 的范围。会话自行保存所需记录，合计超过 768 字节时另行分配。开始新一代失败时保留原记录。保留客户端提案即可在脚本中用这些范围读取名称。
3. 输出先由会话准备，再由传输层封包。确认可靠交付后依次调用传输层和会话层的 `writeCommit`。尚未交付时可以用 `writeAbort` 放弃本次准备。收到输入时先由传输层准备，按返回的工作区标志和 `Payload` 范围调用会话的 `readPrepare`，再依次提交传输层和会话层的读取。会话的 `readAbort` 会使本代交换进入失败状态。
4. 服务端把 `exchangeHash` 交给签名服务，将返回的 SSH 签名交给 `ecdhReplyPrepare`。客户端验签通过后，用 `hostKey` 复制公钥，按主机名和端口核对预先信任的记录。仅在匹配且未撤销时调用 `acceptHostKey`。拒绝时调用 `fail` 并终止连接。
5. 发送和接收 NEWKEYS 后分别调用 `activateWrite` 和 `activateRead`，时间使用单调时钟秒数。`complete` 确认两个方向都已切换。`sessionId` 始终返回首次协商的摘要。读取摘要、会话标识或公钥时，缓冲区不足会返回所需字节数。`clear` 擦除会话状态，最终仍应 `close` 释放对象。

## 连接级交换

已有完整版本和提案时，可以直接使用 `KexSession`。若需要随传输进度逐段保存握手记录，可用 `KexExchange` 管理记录和内部会话。完整双端流程见 [exchange_duplex.xl](test/exchange_duplex.xl)。

- `init(role)` 使用全局分配器。`init(role, pool)` 持有缓冲池的引用，调用方可以提前关闭自己的池句柄。结束时调用 `close`。`clear` 清空动态记录并释放对池的引用。
- 版本标识先 `versionPrepare`，再提交传输层的版本和交换对象的 `versionCommit`。未提交的版本可以撤销。发送 KEXINIT 前先 `kexInitPrepare`，接收时从传输层读取已验证的区间。传输提交成功后调用 `kexInitCommit`。
- `ready` 成立后，可用 `transcriptSize` 量取空间并通过 `transcript` 复制版本串和两份提案。`begin` 使用 XRT 的安全随机源。服务端传入主机公钥，客户端传入空字节串。显式指定临时私钥时，调用者仍需清理原缓冲区。
- `inspectSession` 提供只读视图。`withSession` 还可推进事务、确认已核对的主机公钥和激活双向密钥。两个回调均同步执行，离开回调后视图失效。需要长期保留的数据应在回调内写入自有缓冲区。回调内不可重入交换对象，关闭请求会等待回调结束后释放原生资源。
- 双方向均已切换后，离开回调并调用交换对象的 `complete(core)`，然后才能继续下一代协商。失败时调用 `fail` 并终止连接。

## 认证消息和资源限制

- `AuthMessage` 处理 SSH 认证请求、失败、成功、公告和键盘交互报文。只负责本地编解码，认证结果由连接的信任策略和实际验证过程决定。范例仅使用公开的合成文本。
- 读操作支持完整的 `bytes` 或 `Buffer`，也可以提供 `WireRange`。字段位置相对于原输入的开头。交互提示和响应的游标记录区间及当前位置。用同一份未修改的输入继续调用 `nextPrompt` 或 `nextResponse`，以返回的新游标继续遍历。游标不持有输入地址。
- `writeChallenge` 按下标配对提示文本和回显标记。默认使用全部条目且数组长度必须一致。`writeResponses` 按数组顺序写入文本。输入和输出不共享存储。不要记录敏感消息内容。
- `AuthGuard` 按值返回更新后的状态。传入单调时钟秒数，`TimeoutMs` 使用毫秒。先检查状态码，再根据决策允许、忽略或断开。每次 `reserve` 按事件累计消息数和字节数，并按需计入尝试次数或交互轮数。非零计数和字节限制允许刚好达到上限，超过后保持拒绝状态。到达超时时刻即停止。完成后，后续消息返回忽略决策。

## 认证方法报文

- `AuthMethod` 提供密码、公钥和基于主机的认证报文读写。只处理格式。解析成功仍需验证相应的身份、签名和权限。消息号 60 在不同方法中含义不同，请按当前方法选择读取函数。
- `writePassword` 和 `writePasswordChange` 使用可擦除的 `Buffer`。仅在提供机密性和完整性保护的传输层使用。用独立的输入和输出，将有效报文范围传给读取函数。在 `finally` 中擦除所有承载明文的工作区。不要先缩短缓冲区，`KexMethod.wipe` 只擦除当前长度范围。
- 读取结果以相对原始输入开头的 `WireRange` 表示。先看 `Change` 和 `HasSignature`，缺失的新密码和签名区间均为零。缓冲区改写前处理完需要的字段。不要把秘密转为不可变字符串或写入日志。
- `writePublicKeySignData` 和 `writeHostBasedSignData` 只构建待签名数据。`hostNameValid` 只检查 DNS 名称格式。以下范例全部采用离线合成字段。

独立范例包括[更改提示](examples/methods_notice.xl)、[明文清理](examples/methods_cleanup.xl)、[公钥回复](examples/methods_reply.xl)、[主机名](examples/methods_identity.xl)和[主机字段](examples/methods_fields.xl)。

## 认证会话

`AuthSession` 协调客户端和服务端的认证事务。它接收已完成首轮密钥交换、角色相同的 `TransportCore`。由应用选择认证方法和信任策略。完整离线流程见[双端测试](test/exchange_duplex.xl)，其中包含服务协商、公告、失败回复、重新协商、交互消息、成功和放弃读事务。

- `init` 创建对象，`begin` 启动会话，`nextEvent` 决定下一步。`check` 使用单调时钟秒数，检查返回状态后再读决策。`budget` 返回已提交的配额。完成后用 `complete(core)` 确认传输层状态。`fail` 结束活动会话，`clear` 清空状态，最终仍需 `close`。单个会话由创建线程操作。
- 写入时先调用会话的 `writePrepare` 验证应用报文，再调用传输对象的 `writePrepare`。两次使用同一份未改写的输入。可靠移交整包后，先提交传输，再提交会话。如果两个写事务均已准备好，但整包尚未移交，可按相同顺序调用 `writeAbort` 取消，配额不变。
- 读取时先调用传输对象的 `readPrepare`，按照其返回标志选择原输入或解密工作区，把同一块存储和 `packet.Payload` 交给会话的 `readPrepare`。根据返回的报文类型调用 `request`、`failure`、`banner` 或 `method`。只保存相对所选输入开头的区间，读取原文仍需保留输入。异步处理前复制必要字段，及时清零含明文的空间。
- 确认接收后，先提交传输，再提交会话。读事务结束后不能再查询报文字段。如果决定拒收已通过传输校验的整包，调用会话的 `readAbort` 并终止传输。不能继续使用原链路。
- 独立范例包括[握手前置条件](examples/login_start.xl)、[服务报文](examples/login_service.xl)、[可擦除输入区间](examples/login_payload.xl)和[超时策略](examples/login_limit.xl)。

## TCP/IP 转发报文

`ForwardMessage` 仅负责内存中的报文编解码，不创建监听、连接或转发服务。地址按二进制字段保留，端口有效范围为 0 至 65535。端口零可以表示请求动态分配。

- [请求](examples/forward_request.xl)和[取消](examples/forward_cancel.xl)先解析全局消息，再核对请求名和回复标记。读取结果给出地址区间和端口。[成功回复](examples/forward_result.xl)必须刚好有五个字节。
- [通道字段](examples/forward_envelope.xl)展示如何读取公共通道头，以及目标与来源两个地址字段。`readDirectOpen` 和 `readForwardedOpen` 分别要求对应的通道类型。
- 可在 `bytes` 和 `Buffer` 上读取完整报文，也可以传入 `WireRange`。区间从原始输入开头计算。写入失败时有效长度保持原值。所有例子都使用合成字节。

## 连接会话

`ConnectionSession` 在首轮密钥交换和认证完成后接管连接层报文。一个会话始终搭配同一端的 `TransportCore`，由创建线程操作。保留两个对象直到最后一个事务结束。`init` 可分别配置并发通道数、单通道应答上限和全局队列容量，`begin` 确认角色和传输状态。

1. `openChannel` 分配本地编号。发送开通报文前可以用 `discardOpening` 撤销分配。发送提交后等待确认或拒绝。对端先提交读取，再用 `acceptChannel` 建立本地记录，随后发送确认或拒绝报文。应答使用对方的编号作为接收方，传给 `writePrepare` 的仍是本地编号。
2. `writePrepare` 验证完整报文或 `WireRange`。全局请求使用默认编号 −1。需要应答时指定标记，通道首次请求前先用 `reserveReplies` 预留队列。把同一段未修改的报文交给传输对象，可靠移交整包后先提交传输，再提交会话。未移交的写事务可依次撤销。
3. 读取时先准备传输事务，再把返回的有效输入和载荷区间交给 `readPrepare`。根据 `Kind` 选择字段。所有区间从输入开头计算，异步使用前复制原文。`HasReplyToken` 为真时读取 `ReplyToken`，传输和会话依次提交后，标记才出队。`readAbort` 会使连接会话失效，应结束传输。
4. `lookup` 返回通道快照。收到数据后由应用保存内容，处理完再 `consume`。发出窗口调整并提交后才恢复额度。双方都关闭或开通被拒绝且没有待收回复时，用 `removeChannel` 回收通道。最终调用 `close` 释放会话。

会话使用私有通道表和原生解析函数 `xrtSshChannelsResolve`，没有开放自定义解析回调。读写事务期间禁止改动通道记录和应答存储。全局与各通道独立维护应答顺序。`ChannelMessage` 的请求为选择应答队列会额外解析一次。

[启动条件](examples/connection_start.xl)演示配置和认证检查。[开通参数](examples/connection_open.xl)、[应答顺序](examples/connection_tokens.xl)和[窗口恢复](examples/connection_window.xl)分别使用独立组件演示会话的三个步骤。[完整双端测试](test/exchange_duplex.xl)在内存中完成从版本交换到认证、请求、通道传输、窗口恢复及关闭的全过程。

## 统一会话核心

`SessionCore` 把版本交换、密钥协商、认证和连接层状态放在同一个对象中。传输仍由应用持有，始终与同一端的 `TransportCore` 搭配使用。会话和传输由同一线程操作。计时参数采用单调时钟秒数。内存演示使用固定时间点。

1. [查看下一动作](examples/session_core_actions.xl)。`phase(core)` 表示当前阶段，`action(core)` 指示下一步。对本端和对端各调用一次 `versionPrepare`，在传输确认后 `versionCommit`。传输尚未确认时可调用 `versionAbort`。
2. [发送首条提案](examples/session_core_proposal.xl)。已有完整输入和输出空间时，使用 `writePrepareAndBind` 一次完成会话准备、传输封装和绑定。输入和输出不能重叠。失败会撤销本次尚未绑定的准备操作，已准备好的 KEX 方法消息需要按其当前动作重新构建。
3. [空间不足后重试](examples/session_core_retry.xl)。需要分步写入时，`writePrepare` 保存输入副本。`writeBind` 封装时若空间不足，扩大输出后重试。成功绑定、撤销或清理会擦除并释放副本。两条路径在完整线路数据移交后都先提交传输，后提交会话。移交前放弃时先 `session.writeAbort(core)`，若传输已准备好再 `core.writeAbort()`。
4. [双端收发](examples/session_core_pair.xl)。先由传输准备读取，根据返回标志选择原始输入或明文工作区，再把该存储和区间交给 `readPrepare`。`SessionPacket` 给出报文分类、消息号、输入区间、子协议分类和连接报文。控制和认证字段由既有消息读取器在相同输入和区间上解析。读提交同样先传输后会话。`readAbort` 会终止会话。

双方提案就绪后用 `kexBegin` 启动，`withKex` 和 `inspectKex` 的访问权仅限回调期间。应用显式校验主机信任。会话自动处理 NEWKEYS 的方向激活和协商收尾。`authBegin` 开始认证，`checkAuth` 检查时限，`authBudget` 返回配额快照。认证成功后 `connected` 为真，可使用连接会话的通道和队列操作。外部通道解析回调仍未开放，子对象仅提供受限访问。退出时释放会话及传输。

[协议回归](test/session_core_duplex.xl)演示完整流程，覆盖请求等待应答期间的重新协商。测试使用固定协议向量和合成回复，仅限本机验证。实际接入时需要应用提供主机信任和认证策略。

## TCP 传输

`TransportTcp` 持有一端的 SSH 传输状态、待发数据和有界接收队列。应用持有 `TcpStream`，负责接收并调用 `feed`。在同一线程上使用传输对象，计时参数为单调时钟秒数。下面的固定时间点用于演示。

1. [配置与撤销](examples/transport_tcp_start.xl)。`configInit` 生成角色默认值。`init` 最后一个参数限制缓存字节数，默认值容纳最大版本信息或一个带标签的最大数据包。调小后要保证能容纳应用实际接收的完整帧。
2. [分段接收版本行](examples/transport_tcp_banner.xl)。`identificationReadPrepare` 返回 `XSSH_NEED_MORE` 时继续接收。成功时 `copyInput` 可以按区间复制内容。`readCommit` 消费整个版本区段，保留后续数据。`readAbort` 也会消费当前区段并终止传输，不能用于重试。
3. [有界输入](examples/transport_tcp_limit.xl)。`feed` 按整段复制 `bytes` 或 `Buffer`，允许指定区间。空间不足时保留原有队列，处理后再送入未接收的部分。读事务未完成时不允许追加。
4. [本机回环](examples/transport_tcp_loopback.xl)。`writeSubmit` 调用期间借用流，普通堆缓冲区由 XRT 发送队列接管。返回值为网络结果和更新决策。成功表示已入队。遇到背压且仍有待发数据时再试，未入队时可 `writeAbort`。已关闭的流可能抛出异常。不要在已开始交换的连接之间迁移传输状态。

读包时先 `readInspect` 获得工作区大小，再调用 `readPrepare`。第三个返回值为真时，报文内区间相对于调用方的明文工作区。否则相对于当前待提交的输入，提交前可用 `copyInput` 复制。区间不持有底层数据，提交或撤销后失效。配置协商和安装方向密钥前需结束读写事务。同步填充回调禁止重入。[回环测试](test/transport_tcp_duplex.xl)使用本机合成的方法标签和固定协议向量，仅演示传输层。实际连接需要完整的密钥交换、主机身份校验和认证。

## TCP 会话

`SessionTcp` 组合传输、密钥交换、认证和连接状态。会话持有接收队列、明文工作区、通道表和应答队列，应用持有 TCP 流。时间参数为单调时钟秒数。演示中的固定时间点仅用于本机测试。

1. [查看动作](examples/session_tcp_actions.xl)。`action()` 指示下一步，`phase()` 给出当前阶段。`identificationWritePrepare` 准备版本行，网络接管前可 `writeAbort`。
2. [读取版本行](examples/session_tcp_receive.xl)。`feed` 追加全部或部分输入。`identificationReadPrepare` 允许分段接收。返回区间在本次读事务内有效，提交前可用 `copyInput` 取出。空间不足时不部分追加。
3. [本机双端](examples/session_tcp_pair.xl)。同一线程创建两个独立会话，连接仅使用本机回环地址。`writeSubmit` 同步借用流，成功入队时一并提交传输和会话，遇到背压且仍有待发数据可稍后重试。
4. [提交首条提案](examples/session_tcp_offer.xl)。`writePrepare` 同时准备两层事务。`readInspect` 可预读长度，`readPrepare` 同时给出传输和会话报文。两层的区间都可在提交前交给 `copyInput`。明文工作区按需增长，在读事务结束时擦除已用区间。`readAbort` 消费当前输入并终止会话。

后续按 `action()` 调用 `kexBegin`、`withKex` 和 `inspectKex`。回调结束后访问权即失效。应用负责验证主机身份和认证策略。`authBegin` 启动认证，连接就绪后可分配通道、保留回复容量和确认已消费数据。通道查找使用会话自己的通道表。`clear` 结束会话，`close` 释放句柄。详见[双端回归](test/session_tcp_duplex.xl)，固定向量与合成认证仅用于本机测试。

## 会话读取器

`SessionTcp` 可以启用 XRT 的会话读取器。与 `readPrepare` 路径相比，读取器自动为当前报文和对端主机公钥分配工作区，并可保留最近一次提交的主机公钥。两种路径直接使用同一个输入队列。

1. [启用与停用](examples/reader_start.xl)。`readerInit` 在会话上启用读取器，`readerState` 给出当前状态，`readerPhase` 查看会话阶段。`readerRekeyRequest` 仅在无待处理事务时申请重新协商。
2. [不完整输入](examples/reader_input.xl)。版本行仍使用 `identificationReadPrepare` 和 `readCommit`。后续数据包使用 `readerPrepare`。缺少数据时继续 `feed`。空间不足且读取器停在 `HOST_KEY` 或 `RETRY` 状态时，释放外部资源后用同一会话重试，不可切换输入。
3. [复制提案并提交](examples/reader_offer.xl)。准备成功后，`copyInput` 可在提交前按区间复制载荷。`readerCommit` 完成当前读事务，`readerAbort` 中止并结束会话。普通 `readPrepare` 不能与已启用的读取器混用。

`readerHostKey` 将主机公钥复制到调用方缓冲区，空间不足时报告所需大小。确认身份由应用负责。存在待处理读事务或保留的主机公钥时，`readerClear` 返回假，避免提前释放协商仍在使用的存储。释放会话会同时清理读取器。双端回环[对照测试](test/session_tcp_duplex.xl)使用同一组报文分别运行两条读取路径。

## OpenSSH 密钥容器

使用可清零的 `Buffer` 存放输入和解码工作区。以下范例只使用 XRT 的固定公开测试数据。请勿把实际密钥放入源代码、不可擦除的字符串或日志，也不要将范例密钥用于真实连接。

1. [解码与识别](examples/identity_size.xl)。`PrivateKey.pemSize` 查询 PEM 的解码大小。`readPem` 同时检查内部结构，在 `Blob` 返回实际范围。输入和目标不可重叠。空间不足时保留原目标，格式错误或解码状态错误会清空目标内容。已有二进制数据可以直接用 `read`，也可传入整个容器在输入中的区间。
2. [枚举公钥](examples/identity_list.xl)。`publics` 创建游标，`nextPublic` 返回下一个游标和公钥区间。区间从原始二进制缓冲区的首字节算起。失败保留原游标，到末尾返回 `XSSH_NEED_MORE`。加密容器可以查看元数据和公钥，当前接口不提供解密。
3. [离线签名与验签](examples/identity_sign.xl)。`readEd25519` 支持未加密的单个 Ed25519 身份。`signEd25519` 写入 64 字节原始签名，`writeEd25519Signature` 写入带算法名称的 SSH 签名。调用方独立选择受信任的公钥。

所有视图只包含数值和范围。视图使用期间须保持对应缓冲区内容不变。改写或清理缓冲区后丢弃旧视图。`finally` 中使用 `KexMethod.wipe` 清理输入和工作区，清理前不要缩小缓冲区。

## 客户端核心

`SessionTcp` 在客户端角色下可以使用 XRT 的客户端状态机。网络收发仍由调用方控制。下列范例只需要本机环境。

1. [限制资源](examples/client_core_config.xl)。在首次发送前调用 `clientInit`。默认启用会话读取器和一次无凭据的方法查询。可传入 `clientConfigInit` 返回的配置调整认证限制、首次查询、输出初始大小和上限。用户名与版本号由客户端复制保存。
2. [准备本地版本行](examples/client_core_start.xl)。调用 `clientNext`，按返回的动作继续。`IDENTIFICATION` 和 `PAYLOAD` 已经准备好对应的写事务，使用 `writeSubmit` 提交。`TRANSACTION` 表示已有事务需要处理。只有在确认无需发送时才调用 `writeAbort`。
3. [准备首次协商报文](examples/client_core_offer.xl)。`INPUT` 需要继续接收数据。版本行走 `identificationReadPrepare` 和 `readCommit`，后续报文使用 `readerPrepare` 和 `readerCommit`。`clientObserve` 可在读提交前提取认证失败报文中的方法列表，重复调用不重复保存。提交会自动补做这一步，分配失败时保留原事务，可重试。
4. [完整的双端测试](test/client_core_duplex.xl)。收到 `HOST_KEY` 后先用 `readerHostKey` 拷贝公钥，与独立可信来源核对。匹配时调用 `clientAcceptHostKey`，不匹配则调用 `clientRejectHostKey` 并关闭会话。`AUTH` 时可用 `clientMethods` 读取可选方法和部分成功标记。`clientPassword` 和 `clientEd25519` 只在当前调用内借用可清理的输入，完成后由调用方擦除。测试用的公开身份和合成数据不可用于实际连接。
5. `READY` 后可进入通道操作。`CLOSING` 后结束会话。`clientClear` 仅停止客户端状态机，要求没有未决事务。`close` 同时释放客户端、读取器和 TCP 会话，网络流由调用方关闭。

## 流式会话

`SessionStream.connect` 使用已启动的 `NetEngine`、`SessionTcp.configInit` 返回的传输选项、IP 字面量、端口和回调建立连接。可指定工作线程的亲和值。它自动安装 XRT 的网络事件表，独立持有连接及回调。该入口只负责主动建立连接。以下示例均只用本进程的回环接口。

1. [连接与停止](examples/stream_open.xl)。`stop` 请求断开，`wait` 等待网络回调注销，成功返回 0，超时返回 1。在所属引擎的工作线程上不能阻塞等待。`close` 使句柄和别名失效，未结束的回调仍会运行。需要等到通知结束时，先在外部线程调用 `stop` 和 `wait`，再关闭会话和引擎。
2. [版本行](examples/stream_version.xl)。`StreamEvent` 只能在当前回调里使用。`kind` 区分事件。`value` 返回动作、报文类别、更新决策、错误码或关闭状态，`queued` 返回水位通知中的字节数。`version` 和 `packet` 把借用内容复制到调用者的 `Buffer`，空间不足时返回所需长度。
3. [暂停与恢复](examples/stream_hold.xl)。版本行和报文默认暂停。调用 `decide` 可接受、暂停或中止。其他线程通过 `wake` 投递通知，在 `STREAM_WAKE` 中调用 `accept`、`reject` 或 `drive`。提交后驱动继续处理，返回 `XSSH_NEED_MORE` 也可能表示已接受且正在等待下一个报文。不要阻塞事件线程。
4. [本机双端测试](test/stream_duplex.xl)。按 `STREAM_ACTION` 准备版本和报文，驱动自动提交待写内容。在协商时使用 `kexBegin`、`withKex` 和 `inspectKex`，由调用方用 `readerHostKey` 取出对端公钥并与独立可信来源核对。确认后才开始认证。测试专用的公开身份不可用于真实服务。
5. [所有权测试](test/stream_race.xl)覆盖回调仍在执行时排队唤醒和关闭句柄。应用应保持处理函数简短，避免将流对象本身长期保存在回调捕获的容器里。

## 接收单条连接

`SessionStream.listenOnce` 用服务端角色在指定地址接收一条连接。传入端口 0 时，通过 `localPort` 读取系统分配的端口。首条连接在自己的工作线程上绑定 SSH 驱动，随后停止接收新连接。可以在连接到来前调用 `stop` 取消监听。要同时接收多个客户端，需要独立的会话和接收策略。

- [本机接收](examples/stream_server.xl)用普通 TCP 发送版本行。绑定在接收回调内完成，应用只收到一次 `STREAM_OPEN` 通知。
- [两个流式端点](examples/stream_pair.xl)让两端各自写入并核对版本行。等两端都读完后再关闭，避免未读输入干扰对端。
- [接管期间关闭](test/stream_accept_race.xl)和[分配失败](test/stream_attach_oom.xl)展示异步引用何时结束。事件表接管失败时，驱动在原工作线程完成清理。

## 事件驱动客户端

`Client.connect` 使用已启动的 `NetEngine` 和 IP 地址。它复制用户名和版本行，自动开始握手。回调由连接保活，可能在工厂返回前执行。只在回调内使用 `ClientEvent`，不要把它留给其他线程。

1. [配置](examples/client_config.xl)展示握手超时、输出上限和回复队列的设置。超时单位是毫秒。
2. [读取版本行](examples/client_banner.xl)用本机 TCP 端点观察客户端最先发出的内容。收到 `CLIENT_HOST_KEY` 时，先用 `hostKey` 取得公钥并与独立可信记录逐字节核对，再调用 `acceptHostKey` 或 `rejectHostKey`。不决定时握手暂停。
3. [回复容量](examples/client_budget.xl)在所属工作线程上调用 `reserveGlobal`。预留容量不会增加已有回复的数量。超限或分配失败后可缩小容量再试。
4. [本机双端测试](test/client_duplex.xl)展示显式公钥核对、身份验证和就绪通知。`CLIENT_AUTHENTICATE` 中用 `methods` 读取可用方法。一次 `password` 或 `ed25519` 只提供一次请求所需的内容。调用者应及时擦除可写缓冲区。测试只使用公开样本和合成数据。
5. `CLIENT_PACKET` 默认接受报文，用 `decide` 选择暂停或中止。暂停后由其他线程调用 `wake`，再在 `CLIENT_WAKE` 中调用 `acceptPacket`、`rejectPacket` 或 `retryPacket`。`packet` 复制载荷到调用者缓冲区，容量不足时返回所需长度。
6. `stop` 请求断开，`wait` 在工作线程以外等待网络回调结束，`close` 释放句柄并使所有别名失效。关闭期间已经在执行的回调仍可完成。最后再关闭网络引擎。

## 客户端通道

连接进入 `CLIENT_READY` 后，通过 `ClientEvent` 操作通道。应用保存连接对应的本地编号，把操作投递到所属工作线程。`lookup` 取得快照，`notice` 提供事件涉及的本地编号、拒绝原因、方向和可选的回复令牌。编号只在对应连接内有效。

- [构造请求](examples/client_message.xl)和[构造开通道消息](examples/client_open.xl)用 `ClientWriter.measure` 和 `measureOpen` 在本地试写，返回状态码和成功写入的长度。试写窗口为 1 到 4,096 字节，失败时长度为零。`build` 和 `openChannel` 使用同样的函数，实际发送时受客户端控制缓冲区上限约束。空间不足时 XRT 可多次调用构造函数，构造时不要改变外部状态或递归发送。写入器只在当前回调内有效。
- [通道收发测试](test/client_channels.xl)展示 `openChannel`、发送排队、`flush`、读取、`adjust`、`eof` 和 `closeChannel`。应用应在打开确认后写入，处理数据和窗口通知。`CLIENT_DATA` 的 `value` 指明普通数据或标准错误流。
- [全局请求和入站通道测试](test/client_replies.xl)展示 `build` 和 `send` 的回复令牌。全局请求传 `local=-1` 和 `channelReply=false`，接收队列由会话自动选择。通道请求需要回复时先预留通道回复容量，传本地编号和 `channelReply=true`。只有通道打开报文可以使用 `acceptChannel` 或 `rejectChannel`。延后处理时先暂停报文，在 `CLIENT_WAKE` 中选择后再调用 `acceptPacket` 提交。
- [握手期间的限制](test/client_guards.xl)和[构造边界](test/client_writer.xl)覆盖未就绪、无效编号、超限、错误的构造上下文和回调失败。在线测试只连接同一进程中的回环端点。

## 会话、终端和转发消息

[本机终端请求](examples/client_terminal.xl)演示握手、打开会话通道、申请终端和核对回复令牌。客户端与模拟服务端在同一进程中。这里的测试身份是公开样本，不能用作实际服务的身份。

- 在 `CLIENT_READY` 后调用 `openSession`，再等 `CLIENT_CHANNEL` 通知 `XSSH_CLIENT_CHANNEL_EVENT_OPENED`。`environment`、`terminal`、`resize`、`request`、`sendBreak` 和 `signal` 使用本地编号。`shell`、`execute` 和 `subsystem` 用于选择会话用途。需要回复时传入 `true` 和令牌，收到成功或失败通知时核对 `notice().ReplyToken`。参见[逐请求测试](test/client_session.xl)，模拟服务端只核对协议，不执行命令。
- [入站消息字段](examples/client_forward_check.xl)展示如何读取目标和来源。实际应用应先用 `packet` 复制报文，按自己的接收策略核对后再调用 `acceptForwarded` 或 `rejectChannel`。返回的地址范围对应这条报文的载荷副本。`requestForward`、`cancelForward` 和 `openDirect` 仅提交 SSH 协议请求。应用负责本地端点和数据收发。端口大于 65535 时返回参数错误。[本机模拟测试](test/client_forward.xl)不会建立到报文所列地址的连接。
- [性能对照](bench/client_session.xl)在已建立的通道上提交消息，由另一端逐条读取。循环中重复发送相同字段时，可在循环外先创建 `bytes` 和名称并复用。

## 异步等待

[等待关闭](examples/client_wait_close.xl)和[取消等待](examples/client_wait_cancel.xl)演示如何把网络事件交给应用线程。以关闭为例，在 `CLIENT_OPEN` 中调用 `event.waitAsync(s.XSSH_CLIENT_WAIT_CLOSE)`，通过信号量传递返回的登记号，再从应用线程调用 `client.takeFuture(ticket)`。不要在网络回调里阻塞等待。

- `waitAsync` 用于就绪、排空和关闭。`channelWaitAsync` 监听通道状态，`channelReadAsync` 监听指定数据流。`channelReplyAsync` 和 `globalReplyAsync` 使用提交请求时的回复令牌。先登记再等待，读取通知时仍需检查通道和协议状态。
- 登记失败返回 0。每个登记号只能由原客户端领取一次，也可以在回调中通过 `discardWait` 放弃。已经完成的结果在网络关闭后仍可领取。释放客户端时，未领取的等待将随客户端一起清理。
- 领取后由应用线程持有 `ClientFuture`。`waitFor(0)` 立即检查，返回 1 表示超时。完成时用 `state` 区分成功、失败和取消，用 `raiseCause` 取得失败原因。`cancel` 只取消等待。请在 `finally` 中调用 `close`，它也会取消未完成的等待。

参见[通道数据](test/client_channels.xl)、[请求回复](test/client_replies.xl)、[并发领取](test/client_wait_race.xl)和[内存分配失败](test/client_wait_oom.xl)。

## 客户端接管入站连接

常规场景用 `Client.connect` 主动建立连接。需要由对端先发起 TCP 连接时，可使用 [Client.listenOnce](examples/client_listen_once.xl)。本端仍负责 SSH 客户端握手和主机身份核对。示例监听本机回环地址，传 0 让系统分配端口，再通过 `localPort` 查询。

只接管第一条连接，之后停止监听。应用可在接管前调用 `stop` 取消监听。`CLIENT_OPEN` 在接管过程中同步触发，请在回调中使用 `event` 访问当前连接。`wake` 在接管前返回 false。参见[双向建连测试](test/client_duplex.xl)、[接管时关闭](test/client_attach_race.xl)和[分配失败](test/client_attach_oom.xl)。

## 按主机名建立连接

[按本机名称连接](examples/client_dial_local.xl)使用 `Client.dialConfigInit()` 创建拨号选项。可以指定地址族、工作线程亲和性、尝试次数和超时，再用 `Client.dialConfigValid(options)` 检查配置。`Timeout` 单位为毫秒，控制拨号过程。SSH 握手另受 `ClientConfig.ReadyTimeout` 约束。

- 在应用线程调用 `Client.dial`。它等到 TCP 建连交接后返回，此时即可关闭解析器。SSH 握手及主机身份核对仍由事件回调推进，等到 `CLIENT_READY` 再进行通道操作。
- `CLIENT_OPEN` 可能早于工厂返回，回调应直接使用事件对象，不能等待外层取得客户端。禁止在同一网络引擎的工作线程里调用这个工厂。交接失败也可能已经发生打开及关闭回调。
- [预先取消](examples/client_dial_cancel.xl)展示了可选的 `CancellationToken`。取消和连接交接会竞争完成，已交接的连接用 `stop` 停止，在 `finally` 里调用 `close`。主机名不能为空或含内嵌零字节，端口不能为零。
- 此入口依赖 XRT 在打开回调返回并发布拨号结果后才执行关闭的修复。请配套使用含该修复的编译器和运行库。

参见[参数和取消](test/client_dial_invalid.xl)、[快速断开](test/client_dial_race.xl)、[工作线程拒绝等待](test/client_dial_worker.xl)、[内存分配失败](test/client_dial_oom.xl)和[主机名连接后的握手](test/client_duplex.xl)。

## 验收

`test/` 分别验证原生向量、截断和失败回滚、名称、标识行、整数规范、序列号回绕、回调作用域、输出借用及分配失败。`bench/` 使用相同的原生实现做手写 C 对照。验收入口见仓库中的 `tools/check_xssh.py`、`tools/check_xssh_host.py` 和 `tools/check_xssh_bench.py`。
