# xmqtt 报文、会话与日志候选

本包复用锁定的 `xmqtt_wire`、`xmqtt_properties`、`xmqtt_packet`、双版本 codec、`xmqtt_negotiation` 和 `xmqtt_session`。它实现 MQTT 5.0 与 3.1.1 的线协议、报文编解码、连接协商与内存会话，以及 MQTT 5.0 的属性段。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

在原生包的 [TCP 转发范例](hosted/examples/forward_a_local_mqtt_message.xl) 中，订阅端和发布端都使用独立的连接配置。XRT 2.1 的 `config.Stream.SendBuffer` 和 `config.Stream.ReceiveBuffer` 均以字节为单位，某个方向为零时继承引擎对该方向的设置。

收到消息时先检查主题和载荷。服务器可能还在更新此次投递的统计值。需要核对最终转发次数时，调用 `broker.stop()`，等 `broker.waitFor(...)` 返回 `XMQTT_WAIT_OK`，在 `broker.close()` 之前读取 `broker.info().Forwarded`。运行中的统计只反映读取时的状态。

Windows 静态归档要求原生 PE 线程局部存储。若打包时检测到 `__emutls_get_address`，可为 `tools/stage_xmqtt_native.py` 增加 `--static-clang <clang.exe 路径>`。此选项只改变归档中提供者的编译方式，使用 MinGW 头文件并保留按函数裁剪。动态库仍由 GCC 构建，JIT 默认加载动态库。安装原生包后，TCP 范例位于 `examples/forward_a_local_mqtt_message.xl`。

## 运行示例

安装配套的扩展包后，从 SDK 根目录运行以下命令。直接测试仓库源码时，将 `XLANG_PACKAGE_PATH` 设为 `lib/bindings` 的绝对路径，使用配套的 `xl` 运行 `lib/bindings/xmqtt/examples/` 中的文件。

```sh
./xl run extlibs/xmqtt/examples/measure_a_split_header.xl
./xl run extlibs/xmqtt/examples/read_a_coalesced_frame.xl
./xl run extlibs/xmqtt/examples/write_binary_into_buffer.xl
./xl run extlibs/xmqtt/examples/read_repeated_properties.xl
./xl run extlibs/xmqtt/examples/write_ordered_properties.xl
./xl run extlibs/xmqtt/examples/encode_a_connect311.xl
./xl run extlibs/xmqtt/examples/decode_a_publish5.xl
./xl run extlibs/xmqtt/examples/check_negotiated_publish.xl
./xl run extlibs/xmqtt/examples/read_connection_refusal.xl
./xl run extlibs/xmqtt/examples/send_a_qos1_publish.xl
./xl run extlibs/xmqtt/examples/resume_after_partial_send.xl
./xl run extlibs/xmqtt/examples/checkpoint_a_disconnected_session.xl
./xl run extlibs/xmqtt/examples/recover_a_persistent_publish.xl
./xl run extlibs/xmqtt/examples/append_a_journal_record.xl
./xl run extlibs/xmqtt/examples/replay_a_published_journal_prefix.xl
```

先从分片固定头计算应收长度，再从粘连的输入中定位首帧，最后向调用方缓冲区写入包含零字节的字段。三个示例分别打印两行 `more` 和 `131`、一行 `2 4 6`、一行 `0002ff00`。Linux 设置同一源码搜索目录并使用 `release/linux_x64/xl`。

属性示例依次展示读取重复的 Subscription Identifier，以及按插入顺序编码 User Property。输出分别为三行 `5`、`1`、`1` 和一行 `0e2600016e0001612600016e000162`。

报文示例依次构建 MQTT 3.1.1 CONNECT 和解码带属性的 MQTT 5 PUBLISH。输出分别为 `100e00044d5154540402001e00026964`，以及两行 `9 8 1` 和 `1`。

协商示例依次检查 PUBLISH 的发包限制和读取 CONNACK 拒绝信息。输出分别为三行 `30 1`、`13`、`qos restricted`，以及两行 `156` 和 `other`。

会话示例先构建并确认一条 QoS 1 消息，输出编码后的 `320c0006746f7069637300010078` 及标识符和完成阶段 `1 2`。再模拟发送途中断线，输出两代连接的编号 `1 2`，以及重放前后的首字节 `32 3a`。重放首字节设置了 DUP 位。

快照示例从保存一个断开的会话开始，输出账号对应的客户端 ID 十六进制和连接状态 `73656e736f72 false`。随后恢复一条已经发出、尚未完成确认的消息，输出原标识符和启用 DUP 的首字节 `7 3a`。

日志示例先将一笔应用数据追加到临时文件并打印 `1 1`。第二个示例记录第一笔的序号、位置和校验链，再从带未提交后缀的文件重放两笔事务，打印 `1 2 true`。

## 接口与数据所有权

| 上游接口 | 语言方法及行为 |
| --- | --- |
| `xmqttWireConfigInit` | `Wire.defaults` 返回 MQTT 5.0 与 1 MiB 总帧上限。接受配置的方法在省略配置时传原生空指针 |
| `xmqttVbiRead`、`xmqttVbiWrite` | `Wire.readVariableInteger` 返回状态、数值和消耗长度。`writeVariableIntegerInto` 写入规范的 1 至 4 字节表示 |
| `xmqttHeaderRead`、`xmqttHeaderWrite` | `Wire.readHeader` 只需要固定头。`writeHeaderInto` 只写固定头 |
| `xmqttFrameRead` | `Wire.readFrame` 返回首个完整帧的头、`Wire` 和 `Body` 字节范围。`Body` 包含变量头和载荷 |
| `xmqttConnectVersionRead` | `Wire.readConnectVersion` 从首个 CONNECT 前缀识别协议级别，调用方仍应对完整报文执行编解码验证 |
| `xmqttUtf8StringCheck` | `Wire.validateUtf8` 按原生错误域和错误码报告失败。`diagnoseUtf8` 返回原生检查结果与可选的零起始错误字节偏移 |
| `xmqttUtf8StringRead`、`xmqttUtf8StringWrite` | `Wire.readUtf8` 返回原输入中的文本范围和消耗长度。`writeUtf8Into` 可验证并写入语言字符串或原始字节 |
| `xmqttBinaryRead`、`xmqttBinaryWrite` | `Wire.readBinary` 返回原输入中的二进制范围和消耗长度。`writeBinaryInto` 支持内嵌零字节 |

`XMQTT_WIRE_MORE` 表示仍缺输入。再次读取时传入完整前缀。只有 `XMQTT_WIRE_DONE` 的数据输出可用。原生失败通过 `xrt.mqtt` 诊断传播，诊断分配失败也保留失败状态。`ByteRange` 的 `Offset` 和 `Size` 相对于调用时的输入，范围本身不保存或持有原始 `bytes`。即使字段为空，范围也能区分结果已完成与前缀仍待补齐。

写方法把 `Buffer` 的当前长度作为可用空间，返回实际写入的字节数。原生实现只写所需的前缀，失败后原缓冲区内容保持原样。常规读取和写入在分配探针下保持堆分配计数不变。字段及帧的返回记录只保存长度和偏移。带结果槽的 `bool` 写入口通过内联转换映射到编译器要求的 `int` 状态。

## MQTT 5 属性段

| 上游接口 | 语言方法及行为 |
| --- | --- |
| `xmqttPropertiesConfigInit` | `Properties.defaults` 返回 1 MiB 段字节上限、256 项属性上限及原生 UTF-8 规则 |
| `xmqttPropertiesRead` | `Properties.read` 返回原生五种状态，以及完成时的数量、已用字节和整个段的范围。`at` 查看已提交的有序属性 |
| `xmqttPropertiesSize` | `Properties.measure` 按显式报文范围和发送方向预检完整属性序列，返回所需字节数 |
| `xmqttPropertiesWrite` | `Properties.writeInto` 独立预检，并按原顺序写入调用方缓冲区。原生失败保持缓冲区内容 |

`Properties.open(capacity)` 为本线程建立可重用的属性表，支持容量为零的空段。原生分配同时容纳已提交和暂存的两组属性及其引用槽。读取完成时提交新表。分片、格式错误、协议错误和本地限制都保留之前提交的表。读取会保留实际输入字节值，使 `at` 可返回原输入中的范围。`addNumber`、`addText`、`addBinary` 和 `addPair` 按原生类型建立写入描述，文本与二进制持有调用方已有的字节值。追加字段的范围以该字段传入的字节值为起点。`copyFirst` 和 `copySecond` 按需复制单个字段，无对应字段时返回 `null`，存在的空字段返回空字节值。

读取的 `Status` 独立于诊断分配。`ErrorKind` 和 `ErrorCode` 来自该次可用诊断。`raiseReadError` 转移并抛出最近一次读取保存的诊断。下一次读取或 `clear` 会释放旧诊断。使用 `clear` 或 `close` 释放表持有的字节值，`close` 还使其别名失效。属性语义校验由权威实现执行，包括合法作用域、方向、重复规则和 UTF-8。

## 从 mqtt 迁移

把导入改为 `import xmqtt as mqtt` 后，可以保留原来的包名前缀。以下三个程序使用 MQTT 3.1.1，不需要安装消息服务器。

- [发布二进制采样值](examples/compat_publish.xl) 调用 `publishFrame`、`parseFrame` 和 `payloadBytes`，清空原始数据后仍可读出 `0100ff`，再为消息 42 构造 PUBACK。
- [发布连续采样值](examples/publish_buffer.xl) 从设备的 `Buffer` 直接构帧。源与目标必须使用不同的缓冲区，调用结束即可重新填充源缓冲区。要保留完整报文时，`publishFrame` 也支持 `bytes`，返回的 `Buffer` 不依赖原始数据。
- [直接读取载荷](examples/inspect_publish_payload.xl) 用 `payloadRange(frame)` 按兼容接口的约定校验单条 MQTT 3.1.1 PUBLISH（QoS 0 或 1），读取载荷的字节偏移和长度。输入可以是 `bytes` 或 `Buffer`。空载荷的偏移在帧尾。截断、尾随另一帧或报文非法时抛出异常。返回值只含数字，若要按范围读取，须保留原报文且不能改写。需要独立副本时用 `payloadBytes(frame)`。
- [按有效长度读取报文](examples/read_publish_prefix.xl) 把 `publishFrameInto` 返回的字节数传给 `payloadRange(frame, used)` 或 `payloadInto(output, frame, used)`，无需缩短复用缓冲区。输入可用 `Buffer` 或 `bytes`。前 `used` 个字节必须恰好构成一帧，截断、包含额外数据或超过输入长度都会报错。省略长度时仍校验整个输入。
- [复用载荷缓冲区](examples/copy_publish_payload.xl) 用 `payloadInto(output, frame)` 把一条完整 MQTT 3.1.1 PUBLISH（QoS 0 或 1）的载荷复制到 `output` 开头，返回写入的字节数。`frame` 可以是 `bytes` 或 `Buffer`。先用 `resize` 设置可写长度，或用 `payloadRange(frame).Size` 查询所需长度。空载荷返回 0。写入不改变长度，返回范围后的字节保持原样。报文无效、空间不足或输入输出使用同一个缓冲区会抛出异常，原输出保持不变。
- [复用发布缓冲区](examples/reuse_publish_frame.xl) 用 `publishFrameSize` 计算整帧字节数，按需调整 `Buffer` 长度，再用 `publishFrameInto` 写入文本、不可变的 `bytes` 或另一个 `Buffer` 的内容。成功时返回有效字节数，缓冲区长度和剩余部分保持原样。若缓冲区过短或报文无效，函数抛出异常，保留原内容。仅发送已写入的前缀，确认上一帧使用完毕后再复用。
- [订阅温度主题](examples/compat_subscribe.xl) 读取过滤器、申请的 QoS 和 SUBACK 中实际授予的 QoS。
- [在已有连接上握手](examples/compat_handshake.xl) 用两个本地 TCP 端点演示 CONNACK 后紧跟 PUBLISH。握手只取第一帧，`recvFrame` 能继续读出 `status ready`。

`connectFrame`、`publishFrame`、`subscribeFrame`、`pubackFrame`、`pingreqFrame` 和 `disconnectFrame` 返回独立的 `Buffer`。去掉 `Frame` 后缀的简写返回十六进制字符串。可以用 `frameToHex` 和 `hexToFrame` 转换。二进制正文用 `payloadBytes` 取出。该兼容接口保持 QoS 0/1 和单帧解析约定。使用 QoS 2、遗嘱消息或 MQTT 5 时请查看下文的 `Packet`。

`frameSize` 在固定头未到齐时返回 0，收齐固定头后就返回首帧总字节数。`parseFrame` 和 `parse` 要求输入恰好是一帧。`recvFrame` 的默认上限为 1 MiB。发送一帧时会根据 TCP 写队列上限分段。调用方持有连接，同方向操作要串行，握手期间要独占连接。

`sendFrame`、`recvFrame`、`handshake` 的 `timeoutMs` 默认 5000，取值为 -1（不限时）或 0 至 2147483647 毫秒。握手的发送和接收共享这段时间。未读到首字节就取消等待，可以重试。开始读帧后再取消、超时或发现超限时会中止连接。

旧程序如显式传入原生取消指针，需要改用 `CancellationSource` 的 `token`。省略取消参数或使用 `null` 的代码保持原样。连接应由 `TcpStream` 或 `TcpListener.accept` 创建。

## MQTT 3.1.1 和 MQTT 5 报文

`Packet.open(propertyCapacity, topicCapacity)` 创建本线程可反复使用的报文对象。两个容量分别限制解码时的属性和订阅项工作区，独立于 `CodecConfig` 的报文、载荷和项数限制。`Packet.defaults` 取原生默认配置，`start` 调用原生初始化器并设置对应的固定标志。构建时按报文类型设置头部、CONNECT 字段、PUBLISH 载荷、订阅项或应答原因。

`read311` 和 `read5` 各解码一个报文，须显式给出发送方向。只有 `DONE` 会替换当前报文，且 `Consumed` 不包含后续报文。`HasIssue` 表示原生本次写入了 `Issue`。`Status` 和 `Issue` 的分类以及偏移独立于诊断分配。`raiseReadError` 消费并抛出最近一次读取保存的诊断。

解码成功后，`Packet` 保留原始字节值和原生描述符。`connect`、`publish`、`topicAt`、`propertyAt` 和 `reasons` 使用输入中的字节范围。后续设置或追加的字段使用各自传入值中的范围。需要独立数据时，可用相应的 `copy` 方法。`copyWire` 返回最后一次成功读取的原始报文字节，后续修改通过重新编码产生新的字节。

`measure311`、`measure5`、`write311Into` 和 `write5Into` 分别执行原生预检。写入失败保持调用方 `Buffer` 的内容。MQTT 5 编码接受可选属性表和 Will 属性表，借用仅持续到本次调用结束。省略某个表时使用报文自身解码得到的属性，传入空表可显式清空。MQTT 3.1.1 会拒绝它无法编码的 MQTT 5 属性与形式。

## 连接协商与发包限制

`Negotiated.defaults` 返回原生 MQTT 5 配置。可显式选择 MQTT 3.1.1，并指明本地会话状态是否存在。`apply` 对 CONNECT 和 CONNACK 各做一次原生预检，然后给出协商状态。正常接受和正常拒绝都会提交结果。错误保留上一份已提交结果。`info` 可读到版本、原因码、收发限制、保活秒数和原生能力标记。

`check` 校验待发报文，只有 `DONE` 提供所需字节数。限制状态保留原生 `Issue` 与属性编号，诊断分配失败时仍可读取这些字段。`raiseError` 消费最近一次失败的诊断。调用 `check` 后，应用仍负责发送、QoS 流控和连接状态。

`apply` 可借用分别属于 CONNECT、CONNACK 和 Will 的属性表。`check` 可借用待发报文的属性表和 Will 表。属性表只在调用期间借用。协商对象按需持有客户端 ID、认证方法、服务器引用和响应信息所在的原始字节值，使结果可以跨报文和属性表的关闭继续使用。解码输入的完整字节缓冲区可能因此继续存活。`copy` 方法按需生成独立字节值，保留空文本与缺失字段的区别。

## 内存会话与 QoS

| 上游接口 | xlang 接口 |
| --- | --- |
| `xmqttSessionConfigInit`、`xmqttSessionCreate`、`xmqttSessionCreateUnassigned`、`xmqttSessionClientId` | `Session.defaults`、`withClientId`、`createUnassigned`、`copyClientId` |
| `xmqttSessionOpen`、`xmqttSessionEnd`、`xmqttSessionExpire`、`xmqttSessionReset`、`xmqttSessionDestroy` | `open`、`endConnection`、`expire`、`reset`、`close` |
| `xmqttSessionPublish`、`xmqttSessionNext`、`xmqttSessionSent`、`xmqttSessionAcknowledge` | `publishInto`、`nextInto`、`sent`、`acknowledge` |
| `xmqttSessionReceivePrepare`、`xmqttSessionReceiveCommit`、`xmqttSessionReceiveAbort`、`xmqttSessionReceiveRelease`、`xmqttSessionReceiveComplete` | `receivePrepare`、`receiveCommit`、`receiveAbort`、`receiveRelease`、`receiveComplete` |
| `xmqttSessionInfo`、`xmqttSessionPacketInfo`、`xmqttSessionPacket` | `Session.info`、`SessionSlot.info`、`SessionSlot.packetInfo`、`propertyAt` 及各字段的复制方法 |
| `xmqttSessionPacketRetain`、`xmqttSessionPacketRelease` | `SessionSlot.retainInto` 持有独立引用。清空、关闭或成功替换时释放当前引用 |

创建会话时给出固定客户端 ID，或为 MQTT 5 的服务端分配 ID 预留字节上限。用实际完成认证的 CONNECT 和 CONNACK 调用 `open`，时间使用非负、有限、单调的秒值。可选的 `Negotiated` 结果保存连接接受或拒绝的信息。成功重连可返回 `RESET`，表示对端已丢失可重放状态。MQTT 3.1.1 中意外丢失服务端状态需要调用方显式决定是否清空。断线后调用 `endConnection`。仅在成功发完 DISCONNECT 时传入其报文。离线后调用 `expire` 或 `reset` 处理状态，到结束使用时调用 `close`。连接仍在线时调用 `close` 会报错，调用方仍可结束连接。应在受管引用离开作用域前完成这一步。

`publishInto` 接纳带完整逻辑主题的 QoS 1 或 2 报文，可选择保留原生不可变快照。ID 为零时由会话分配。对于 `publishInto` 和 `nextInto`，只有 `DONE` 会替换给定的槽位。`nextInto` 同时持有选中帧的原生引用和令牌。`frameInfo` 给出代数、选择序号及前缀和尾部长度。需要连续缓冲区时用 `writeFrameInto` 复制整个帧，也可分别复制两段。传输层必须完整发送该帧后才能对同一令牌调用 `sent`。断开重连后使用新的令牌。旧帧在其引用释放前仍可读，已保留报文会继续占用原生对象、字节及标识符配额。

入站 QoS 2 先由调用方校验报文并准备本地交付资源，再用 `receivePrepare` 预留 ID。成功 `receiveCommit` 后才能公开交付和发送 PUBREC。失败准备可调用 `receiveAbort` 回滚。收到 PUBREL 时调用 `receiveRelease` 取得可能的 PUBCOMP 原因，完整发出 PUBCOMP 后调用 `receiveComplete`。应用自行负责传输、重连时钟、持久化和身份校验。

状态值保留原生分类，常规的空、配额限制、重复和拒绝可直接判断。需要抛出最近一次操作的原生诊断时立即调用 `raiseError`。会话修改必须由一个串行的协议所有者驱动。会话与报文信息可在相应受管引用仍有效时从其他线程读取。报文槽位遇到并发占用会报错，可另行保留独立槽位。

## 会话快照

| 上游接口 | xlang 接口 |
| --- | --- |
| `xmqttSessionImageConfigInit` | `SessionImageRestore.defaults` |
| `xmqttSessionImageSize`、`xmqttSessionImageWrite` | `Session.measureImage`、`writeImageInto` 返回状态和字节数 |
| `xmqttSessionImageRestore`、`xmqttSessionImageRestoreAssigned` | `SessionImageRestore.restore`、`restoreAssigned` 返回独立的可空 `Session` |

`SessionImageConfig` 保存单调秒、可信 UTC 毫秒和快照字节上限。每次调用借用 1 至 1024 字节的绑定值，用于核对代理、身份及存储槽。测量和写入分别获取一致的状态。两者之间如有状态变化，应处理写入的 `LIMIT` 并重新测量。写入直接使用 `Buffer` 的当前长度，失败保持缓冲区原样。在线的被动会话也可生成快照。

快照包含活动的出站 QoS 1/2 报文、已提交的入站 QoS 2 标识符和客户端 ID。恢复时验证 CRC、版本、绑定和身份。用 `restoreAssigned` 显式接收以前由 MQTT 5 服务端分配的 ID。`DONE` 和过期时的 `RESET` 都交付一个离线会话。`LIMIT` 或失败时返回 `null`，可从 `status` 读取原生状态，需要诊断时调用 `raiseError`。离线快照按 UTC 差值扣除停机时间。在线快照的断开时刻未知，恢复后仍需实际代理确认后才能重放。

CRC 用于检测损坏。调用方负责存储防篡改、避免回退、保存应用载荷，以及将协议状态与应用交付原子提交。

## 同步事务日志

| 上游接口 | xlang 接口 |
| --- | --- |
| `xmqttJournalConfigInit` | `Journal.defaults` |
| `xmqttJournalCreate`、`xmqttJournalOpen`、`xmqttJournalOpenAtPrefix` | `initialize`、`open`、`openAtPrefix` |
| `xmqttJournalNext` | `next` 返回状态、序号和字节数。用 `copyCurrent` 或 `copyCurrentInto` 读取该笔载荷 |
| `xmqttJournalAppend`、`xmqttJournalInfo`、`xmqttJournalDestroy` | `append`、`info`、`close` |

`Journal.allocate()` 准备调用方的结果对象。三个打开方法接受有同步定位读写、状态、截断和刷新能力的标准库 `File`，以及标识代理、身份和逻辑槽的二进制绑定。持有日志期间，同一个文件须由调用方独占并串行使用。日志保留一份文件的原生引用，因此 `File.close()` 应在 `Journal.close()` 之后调用。绑定、代数、协议版本和应用架构号必须与已有文件一致。创建要求文件为空，失败可能留下部分初始化内容。

打开已有日志进入 `RECOVERING`。每次 `next` 最多验证一笔记录。载荷借用持续到下一个原生日志操作。需要长期持有时应先复制，或用调用方缓冲区接收。重放中可能在数笔成功后发现后续提交损坏，因此应用应暂存恢复状态，等 `EMPTY` 完成整条提交链校验并截断未提交后缀后再公开。只有 `READY` 才可追加。

`append` 在调用线程执行同步文件操作，适合专用存储线程。它写入数据、同步、写入两个提交见证并再次同步。成功给出已提交序号。返回 `IO` 时查看 `info().Effect` 可知未提交。返回 `UNCERTAIN` 时事务可能已经提交，需关闭并重新打开日志验证实际结果。两种失败都会使当前日志进入 `POISONED`。需要抛出最近一次操作保存的原生诊断时调用 `raiseError`。日志载荷由应用解释，文件的发布、排他锁、鉴权和应用级事务边界由调用方处理。

## 异步日志工作线程

由 `tools/stage_xmqtt_native.py` 构建的 Windows x64、Linux x64 候选包提供以下接口。JIT 采用 DLL 或 SO，独立 AOT 可选择原生静态归档或动态库。源码包保留同步日志入口，工作线程依赖操作系统加载器处理原生线程局部存储。

| 上游接口 | xlang 接口 |
| --- | --- |
| `xmqttJournalWorkerConfigInit` | `JournalWorker.defaults` |
| `xmqttJournalWorkerCreate` | `JournalWorker.allocate` 后用 `attach(pool, journal, config)` 转移就绪日志 |
| `xmqttJournalWorkerAppendAsync` | `appendAsync(data, commit, timeout)` 返回接纳、过载、已停止或错误 |
| `xmqttJournalWorkerInfo` | `info` 返回计数、资源占用和最近实际完成的日志状态 |
| `xmqttJournalWorkerClose`、`xmqttJournalWorkerWaitFor`、`xmqttJournalWorkerDestroy` | `stop`、`waitFor`、`close` |

`JournalPool.allocate().start(threads, queueLimit, stackSize)` 创建调用方管理的原生执行池。一座池可供多个日志工作线程使用。`attach` 成功后，日志及其保存的文件引用一并转移，原 `Journal` 只需关闭。失败可继续操作原日志并重试。任一 `JournalWorker` 仍在使用时，关闭语言侧 `JournalPool` 只释放本次持有的引用。需要主动停止接纳或取消调度时，调用池的 `stop` 或 `cancel`。工作线程释放文件后才能关闭原 `File`，持有期间调用方应独占文件并避免同时读写。

`JournalCommit` 是可复用的原生提交结果槽。只有接纳成功才替换上一份 Future，投递前的错误可用 `raiseAdmissionError` 读取。`poll` 返回 `0` 表示当前没有可读结果，`1` 表示可读取提交状态及其字段，原生结果异常时按检查调用报告。`waitFor` 返回等候状态，计时单位为毫秒，`-1` 表示无限等候。结果的 `Status`、`Effect` 和序号分别描述请求结果与实际提交事实，活动追加可能在取消或超时后完成。`raiseCause` 可读取可用的原生原因。`copyPayload` 显式复制原生载荷，空载荷是有效结果。最后一个槽清空或关闭后，原生结果计入的配额随实际 Future 销毁释放。`retainInto` 保留同一 Future 的独立引用，关闭工作线程、池和文件后仍可读取这份结果。清空槽会释放引用，取消操作通过 `cancel` 显式请求。

从用该工具暂存出的匹配运行目录中调用 `xl run`，`extlibs/xmqtt/examples/append_with_a_journal_worker.xl` 展示一次提交及物理退役，输出 `committed 1 11`。接着运行 `extlibs/xmqtt/examples/release_journal_result_credit.xl`，它演示保留结果引起背压，再释放原生配额，依次输出 `retained result count 1` 和 `released result count 0`。

三种受管对象由创建它们的语言线程使用。池内任务继续使用上游线程模型。`JournalPool` 和 `JournalCommit` 分别持有原生 XRT 池和原生 Future。标准库 `TaskPool` 的原生借用仅限同步调用，标准库 `future<T>` 的值表示也与提交结果不同。显式释放对象后，候选包验收覆盖了下游共享库的检查式卸载。 [类型化工作线程验收回执](../../../dev/release-materials/provenance/xrt-xmqtt-typed-worker-candidate-20261205.json)

## 持久化增量与离线恢复

| 上游接口 | xlang 接口 |
| --- | --- |
| `xmqttStoreDeltaConfigInit`、`xmqttStoreDeltaSize`、`xmqttStoreDeltaWrite`、`xmqttStoreDeltaRead` | `StoreDeltaBatch.defaults`、`measure`、`writeInto`、`read` |
| `xmqttStoreStateConfigInit`、`xmqttStoreStateRecover` | `StoreRecovery.defaults`、`recover` |
| `xmqttStoreStateInfo`、`xmqttStoreStateView`、`xmqttStoreStateDestroy` | `StoreState.info`、`view`、`close` |

`StoreDeltaBatch.open` 分别指定操作数量和每个 PUBLISH 的属性工作区容量。`add` 持有传入的不可变 `bytes`。`read` 要求一份完整批次，校验成功后保留原输入和操作描述，可用 `at` 读取字段，用 `copyData` 得到独立字节。截断、格式错误、属性不足或限额拒绝时，前一份批次仍可使用。`writeInto` 以 `Buffer` 当前长度作为容量，失败时保持原内容。`raiseError` 读取最近一次编解码错误。`Epoch` 是逻辑会话代次，`Key` 是持久化流或交付标识。所有未使用字段应为零。

持久化时把 `JournalConfig.PayloadSchema` 设为 `XMQTT_STORE_DELTA_SCHEMA`，每份编码批次用一次 `Journal.append` 提交。恢复用原始重放游标、匹配的 MQTT 版本、二进制绑定、代数与预期客户端 ID，并显式传入可信墙钟毫秒数。`recover` 完整验证提交前缀后才返回 `StoreState`。返回 `null` 时用 `status` 读取原生分类，用 `raiseError` 获取诊断。恢复失败可能已经推进游标，已推进时应关闭并重开日志。日志和文件由调用方关闭，快照继续独立持有恢复出的数据，多个语言线程可并行读取。

`StoreState.view` 按接受顺序查询出站、入站和待应用交付视图。`copyWire` 对不存在的项返回 `null`，对只跟踪身份的记录返回空字节。应用确认和协议完成在持久化中是独立记录。离线恢复使用日志里已有的事实，向服务器发送确认及执行应用效果仍由实际客户端负责。

从源码搜索目录或匹配的候选包运行 `encode_a_store_delta_batch.xl` 和 `recover_an_inbox_after_expiry.xl`。第一份输出 `operations 2 encoded bytes 139` 和 `expiry seconds 60`。第二份展示会话过期后仍留存的应用交付，输出 `incoming identities 0 pending deliveries 1` 和 `delivery key 1 wire bytes 9`。 [持久化验收与同版本 C 对测](../../../dev/release-materials/provenance/xrt-xmqtt-store-state-candidate-20261205.json)

## 会话导入与离线检查点

| 上游接口 | xlang 接口 |
| --- | --- |
| `xmqttStoreSessionConfigInit`、`xmqttStoreSessionRestore`、`xmqttStoreSessionRestoreAssigned` | `StoreSessionRestore.defaults`、`restore`、`restoreAssigned` |
| `xmqttStoreCheckpointRecover`、`xmqttStoreCheckpointWrite`、`xmqttStoreCheckpointDestroy` | `StoreRecovery.recoverCheckpoint`、`StoreCheckpoint.writeInto`、`close` |

`StoreSessionRestore.restore` 要求恢复快照的 MQTT 版本、客户端身份、二进制绑定和代数全部匹配。`restoreAssigned` 为 MQTT 5.0 显式采用已绑定的身份。若需生成下一次 CONNECT，可先通过 `Session.copyClientId` 查询该身份。`MonotonicTime` 使用当前进程的单调秒，`WallMilliseconds` 使用可信墙钟毫秒。正常导入返回 `DONE`，导入期间到达过期点时返回 `RESET` 并交付一个空会话。资源上限返回 `LIMIT`，原生诊断通过 `raiseError` 获取。

导入的会话拥有独立的协议状态。上一次会话的 QoS 出站阶段和入站标识可继续使用，待交付 Inbox 仍由恢复快照管理。重启后先认证并校验 CONNACK，再按原生会话规则继续发送。导入前应先停止旧客户端和传输。`resume_a_journaled_qos2_publish.xl` 模拟续连并输出 `offline outgoing 1` 和 `PUBREL 17 62020011`。

`recoverCheckpoint` 从原始重放游标恢复完整提交前缀，空日志返回 `EMPTY`。检查点拥有快照，源日志关闭后仍可使用。`writeInto` 写入一个独立、空且 READY 的目标日志，版本、绑定和类型化 schema 与源匹配，代数由调用方选择。只有 `DONE` 后才可考虑发布该代文件。发生 I/O 或不确定提交时，目标可能带有部分写入，需要按日志的错误和恢复合同处理。上游的双文件代数选择器随应用示例提供，应用负责发布。`write_an_offline_checkpoint.xl` 写入第 2 代临时文件并重新读取，输出 `generation 2 transactions 2` 和 `pending deliveries 1 last key 1`。 [会话导入与检查点验收](../../../dev/release-materials/provenance/xrt-xmqtt-store-continuity-candidate-20261205.json)

## 实时持久化写入器

`StoreWriter` 随匹配的原生候选包提供。它复用原生 `xmqttStoreWrite`，以及已有的 `JournalPool` 和 `JournalCommit`。

| 上游接口 | xlang 接口 |
| --- | --- |
| `xmqttStoreWriteConfigInit`、`xmqttStoreWriteCreate` | `StoreWriter.defaults`，`allocate` 后用 `attach(pool, journal, state, config)` 接管 |
| `xmqttStoreWriteAppendAsync` | `appendAsync(data, commit, timeout)` |
| `xmqttStoreWriteInfo`、`xmqttStoreWriteRead` | `info`、`copyClientId`、`readInto(key, buffer)` |
| `xmqttStoreWriteClose`、`xmqttStoreWriteWaitFor`、`xmqttStoreWriteDestroy` | `stop`、`waitFor`、`close` |

从仍然打开的、完整重放后的日志取得 `StoreState`。`attach` 要求同一原生提供者生成的快照和与其匹配的 READY 日志。先让读者结束借用。已有读取时接管会立即拒绝，接管失败后源对象可继续使用。成功时日志和快照一同移交，源别名可关闭。写入器保留文件和任务池引用，在实际退役后释放。

`appendAsync` 接纳已编码的完整批次。工作线程在写盘前校验操作并准备状态更新。非法批次返回 `COMMIT_INVALID`，`AppendCalled` 为假。读取结果时分别检查 `Status`、`Effect` 和 `Sequence`，以区分请求结果和实际持久化结果。`StoreWriter.info` 的状态和工作线程指标分别采样。`readInto` 按已提交键读取到调用方缓冲区，`LIMIT` 给出需要的字节数，`EMPTY` 表示键当前不存在。应用可按返回的 `WireSize` 读取有效前缀。

由创建 `StoreWriter` 的语言线程调用受管接口。调用 `stop` 后用 `waitFor` 确认物理退役，再关闭写入器和文件。已保留的 `JournalCommit` 可以继续读取结果。运行候选包中的 `commit_a_typed_inbox_batch.xl`，将看到 `committed batch 1` 和 `pending deliveries 1 wire bytes 9`。传入 `-- 311` 可运行 MQTT 3.1.1 版本，报文为 8 字节。 [实时写入器验收](../../../dev/release-materials/provenance/xrt-xmqtt-store-writer-candidate-20261205.json)

### 在线检查点与代数切换

使用一个选择文件和两个日志文件建立 `StoreSlot`。三个文件须由应用独占，且在整个使用期保持同一组文件。首次用 `initialize`，重新打开则用 `open`。两者接收相同的最初配置和绑定标识。用 `openCurrent` 打开已发布代的日志，完成 `StoreRecovery.recover` 后将日志和状态交给 `StoreWriter.attach`。写入器持有选择器及其文件直至工作线程物理退役。在线期间通过写入器提交操作，待写入器关闭后再访问选择器。

| 上游接口 | xlang 在线压缩 |
| --- | --- |
| `xmqttStoreWriteCheckpointAsync` | `StoreWriter.checkpointAsync(config, commit, timeout)` |
| `xmqttStoreCheckpointMeasure` | 上游示例回调估算回收字节数，阈值由 `OnlineCheckpointConfig.MinReclaimBytes` 控制 |
| `xmqttStoreCheckpointStage` | 上游示例回调在备用日志中构建检查点，资源上限由 `MaxScratchBytes` 和 `MaxEntries` 控制 |
| `xmqttStoreCheckpointPublish` | 上游示例回调写入选择记录，成功后由同一个写入器接着处理排队请求 |

`CheckpointCommit.defaults` 提供上游默认策略。`checkpointAsync` 返回队列接纳状态。接纳后使用 `waitFor` 和 `poll`，分别检查 `Status`、`StorageStatus` 和 `Effect`。回收量不足时，操作可以成功完成而没有发布新代。只有 `COMMITTED` 表示新代已发布。`MAY_BE_COMMITTED` 表示发布结果不确定，应用应等待写入器退役并从同一组文件重新恢复。`raiseAdmissionError` 读取接纳诊断，`raiseCause` 读取已完成操作的诊断。

匹配的原生候选包包含 `compact_a_running_store.xl`，演示写入、在线压缩以及用选择记录重新打开。输出为 `published generation 2` 和 `reopened generation 2`。选择器与压缩策略沿用固定版本的上游 C 示例。 [在线检查点验收](../../../dev/release-materials/provenance/xrt-xmqtt-online-checkpoint-candidate-20261205.json)

#### 自定义检查点策略

`StoreWriter.checkpointWith(maxScratchBytes, maxEntries, user, apply, commit, timeout)` 在同一个写入队列提交语言回调。`CheckpointApply` 依次收到 `CheckpointCut`、含日志头与帧开销的总字节数、去除固定头部后的数据字节数和调用方传入的 `uint64 User`。用 `cut.measure()` 获取候选大小。返回 `EMPTY` 跳过，或者返回最后一次检查点操作的状态。回调运行在原生写入任务上，必须先返回，写入器才能处理下一项或完成退役。

| 操作 | 绑定 |
| --- | --- |
| `xmqttStoreCheckpointStage` | `cut.stageSelected()` 使用已绑定的 `StoreSlot`。直接从普通日志接管的写入器可调用 `cut.stage(prepare)`。 |
| `xmqttstorecheckpointprepare` | 回调收到 `CheckpointPreparation` 和原代数。通过 `current()` 读取当前日志信息，用 `openCandidate(file, config, binding)` 在独占的备用文件创建空日志。配置沿用协议版本、schema 和绑定，代数加一。返回 `DONE` 交付候选，失败时释放已创建的候选。当前代不能安全继续写入时调用 `fence()`。 |
| `xmqttStoreCheckpointPublish` | `cut.publishSelected()` 使用已绑定的 `StoreSlot`。直接从普通日志接管的写入器可调用 `cut.publish(select)`。 |
| `xmqttstorecheckpointselect` | 回调收到 `CheckpointSelection` 和候选代数。`candidate()` 给出可持久化的序号、边界和校验链。潜在持久化操作开始前用 `setEffect(MAY_BE_COMMITTED)`，完成同步后设置 `COMMITTED`。返回错误时仍保留已设置的 effect。 |

三个回调视图只在各自回调执行期间有效。清空或关闭结果视图后，已接纳请求仍由写入器执行或取消。回调异常可从 `CheckpointCommit.raiseCause()` 读取。备用文件继续由写入器持有，直至其日志退役。被替换或放弃的文件引用会在下一次自定义 Apply 或关闭写入器时释放。

`measure_a_live_checkpoint.xl` 演示测量和按阈值跳过发布。它输出 `checkpoint skipped at generation 1`。 [回调验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-checkpoint-callbacks-candidate-20261205.json)

### 数字地址 TCP 客户端

`Client.defaults()` 给出 MQTT 5 和原生 TCP 的默认限制。通过 `Client.allocate()` 创建空客户端，再用运行中的标准库 `NetEngine`、数字 `NetAddress` 和 CONNECT `Packet` 调用 `connect`。MQTT 3.1.1 用 `config.Version = XMQTT_VERSION_311` 选择。原生客户端在提交 CONNECT 时编码报文，并持有 Engine 到物理退役。建立连接的结果由 `Client.ready()` 返回，检查 `poll` 的可用状态、MQTT 状态和原因码。CONNACK 可单独保留。

| 要做的事 | xlang 接口 |
| --- | --- |
| 发布 QoS 0、1、2 报文，保留三个确认报文 | `publishAsync`、`publish` 与 `ClientWrite` |
| 订阅和取消订阅，读取各过滤器的结果和 ACK | `subscribeAsync`、`subscribe`、`unsubscribeAsync`、`unsubscribe` 与 `ClientSubscription` |
| 读取已经入队的消息 | `takeMessage()` 返回可独立持有的 `ClientMessage`，队列为空时返回 `null` |
| 停止接纳并排空后发送 DISCONNECT | `disconnectAsync` 或 `disconnect`，传入 `null` 选择正常原因码 |
| 中止连接或确认物理退役 | `abort`、`pollRetired`、`waitFor`、`close` |

异步提交的接纳状态与 Future 的协议结果分开。等待超时保留结果槽。已接受部分网络字节后取消或超时，可以使连接退役。QoS 0 的完成表示原生输出队列已退役，QoS 1 或 QoS 2 的确认表示对端的协议决定。收到的消息和确认报文可在客户端关闭后继续读取。报文原始字节由 `copyWire` 显式复制，`copyTopic` 返回解析后的逻辑主题。

`connect` 可选的 `ClientNotify` 在 Engine 工作线程上运行。`ClientEvent` 只在该次回调内有效，提供非等待的消息、状态和提交入口。从普通语言线程完成等待和物理销毁。关闭客户端之后再关闭 Engine。

候选包中的 `publish_over_loopback_tcp.xl` 使用本机回环对端，演示握手、QoS 1 发布、PUBACK 和有序断开。预期输出为 `peer acknowledged 7 for tea`。 [TCP 客户端验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-tcp-client-candidate-20261205.json)

### TCP 会话与磁盘恢复

`Client.connectSession` 使用独占的 `Session`。关闭连接后，调用方可以用同一个 `Session` 显式连接到同一逻辑代理，并由上游重放前一连接中尚未完成的协议义务。原连接的 Future 在断开时结算。`Client.connectStore` 再接收同一绑定的 `StoreWriter`。`ready()` 成功表示 CONNACK 和日志 OPEN 都已完成。应用收到的消息仍从该连接的易失队列取得。

`ClientStoreClock` 在 Engine 工作线程上运行，应立即返回可信且不回退的 Unix 毫秒数，负值报告取时失败。客户端保持 Session、StoreWriter 和时钟上下文直到 `close()` 完成。先关闭客户端，再关闭写入器和会话。`ClientWrite.storeOutcome()` 返回可用状态和 `ClientStoreOutcome`。已结算的持久化结果可读到 `Epoch`、`Key` 以及 Attempt、Pubrel、Completion 和 End 的序号与物理提交效果。未就绪或没有磁盘效果的普通网络结果返回状态 `0`。拿到对端 ACK 和确认日志提交是两个独立的结果。

先运行普通回环发布，再运行 `resume_a_durable_tcp_publish.xl`。后者创建临时日志，在收到 PUBACK 前关闭第一条连接，从落盘数据重建 `Session` 和写入器，再核对 DUP、原始报文编号及收到 ACK 后日志中的待发记录。该回环示例使用模拟墙钟，预期输出为 `durable replay acknowledged packet 7`。 [持久化 TCP 验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-durable-tcp-candidate-20261205.json)

### 主机名与有序端点拨号

`Client.dial` 接收标准库 `NetResolver`、主机名和端口。`dialAddresses` 接收 `NetAddressList`。这两种拨号入口均可组合 `Session` 或 `Session` 加 `StoreWriter`。在 `ready()` 返回前可以取消连接。通过 `ready().poll()` 区分传输失败、超时、取消和成功，必要时用 `raiseCause()` 读取详细原因。

`Client.dialDefaults()` 默认允许双栈、8 次尝试和 1024 字节主机名。额外拨号时限为 30000 毫秒，回退间隔为 250 毫秒。拨号时限设为 `0` 时关闭该计时器，设为 `-1` 时允许无限等待。`ClientConfig.SetupTimeout` 仍覆盖 DNS、TCP、MQTT 握手和持久化 OPEN。端点列表最多 64 项，应指向同一个逻辑代理。原生拨号在提交时复制主机名，并取得准备好的端点列表的引用。`NetResolver` 应在客户端完成物理退役后再关闭，以便独立收尾尚未退出的共享查询。

`dial_a_loopback_broker.xl` 先解析 `localhost`，再让第一个本机端口拒绝连接，观察拨号切换到第二个端口。使用配套的编译器和 `extlibs` 目录运行，无需外部代理。Linux 将命令中的 `./xl.exe` 换为 `./xl`。

```powershell
./xl.exe run extlibs/xmqtt/examples/dial_a_loopback_broker.xl --native-linkage dynamic
```

预期依次输出 `hostname connected to loopback broker` 和 `fallback connected to second endpoint`。 [TCP 拨号验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-tcp-dial-candidate-20261205.json)

### MQTT 5 增强认证

为 CONNECT 添加 `XMQTT_PROPERTY_AUTH_METHOD`，再调用与普通、会话或持久化客户端对应的 `*Auth` 连接入口。数字地址、主机名和预设端点均可用。`Client.authDefaults()` 提供 32 轮挑战、1 MiB 交换预算和每次决策 5000 毫秒的默认值。整个交换仍受原始 `SetupTimeout` 或重新认证超时约束。

`Client.takeAuth()` 和 `ClientEvent.takeAuth()` 取出一张待处理票据。读取 `phase()` 和 `message()` 后，挑战阶段用 `respond` 提交携带同一认证方法的 AUTH，最终确认阶段用 `complete` 提交本地判定。票据可以从 Engine 通知回调交给应用线程，每张票据只能成功提交一次。票据拥有原生的 Client 引用。等待 Client 物理退役前关闭已取出的所有票据。单独保留的 `ClientMessage` 可在票据和 Client 关闭后继续读取。

`respond` 和 `complete` 返回原生接纳状态，包括关闭或暂时过载。无效的认证阶段、重复提交等原生调用错误会抛出异常。`ready()` 在本地确认 CONNACK 的最终证明后才可成功。持久化客户端还会等待日志 OPEN 提交。

`reauthenticateAsync` 和 `reauthenticate` 使用 `ClientAuthResult`，其中 `AcceptedBytes` 表示传输接纳的 AUTH 字节数，协议结果通过 `Status` 和 `finalMessage()` 读取。示例用固定的证明数据演示时序，认证方法由调用方实现。

```powershell
./xl.exe run extlibs/xmqtt/examples/answer_an_auth_challenge.xl --native-linkage dynamic
```

使用配套候选包在本机运行。Linux 将 `./xl.exe` 换为 `./xl`。预期输出 `initial proof accepted` 和 `reauthentication proof accepted`。 [增强认证验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-tcp-auth-candidate-20261205.json)

### TLS 客户端

`tlsConnect`、`tlsDial` 和 `tlsDialAddresses` 复用标准库的 `TlsClientContext`，沿用其中的信任库、验证策略、TLS 参数、ALPN 和恢复配置。三个入口各有普通、Session 和 Store 版本，并可组合 MQTT 5 增强认证。数字地址和预设端点须指定证书名。主机名拨号默认根据主机推断证书名，IP 字面量只推断验证名。整个建立过程受原始 MQTT `SetupTimeout` 约束，独立的 TLS 握手时限也继续生效。

需要双向 TLS 时，用 `ClientTlsIdentity.fromIdentity` 保留标准库 `TlsIdentity` 的同一原生证书和签名器，再把它传给连接入口。连接接纳后可以关闭调用方句柄。TLS 双向认证的证书数量、字节数和证明要求取自 `ClientTlsOptions`。在 TLS 层成功后，选择 MQTT 增强认证的客户端还要完成各自的 MQTT 证明才能就绪。

`tlsResumeInfo()` 可观察已建立、已恢复及缓存统计。标准 TLS 上下文开启票据缓存后，可用 `takeTlsResume()` 交接原生 TLS 1.3 凭据，并传入后续连接。交接出的句柄独立于原客户端和 Engine，使用后关闭。设置 `ResumeOnly` 要求恢复握手成功。票据缓存和双向客户端证书遵循原生互斥规则。每条 TLS 连接仍要完成一次 MQTT CONNECT。

```powershell
./xl.exe run extlibs/xmqtt/examples/publish_over_verified_tls.xl --native-linkage dynamic
```

从配套候选包运行。Linux 使用 `./xl`。示例使用只在回环测试中使用的教学 CA，输出 `verified localhost` 和 `peer acknowledged tea`。 [TLS 验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-tls-client-candidate-20261205.json)

### WebSocket 和安全 WebSocket

`wsConnect`、`wsDial` 和 `wsDialAddresses` 分别使用数字地址、主机名和预设端点。显式入口的 HTTP 权威和资源路径由调用方提供。URI 入口 `wsConnectUri` 和 `wssConnectUri` 从 URI 取这两项，并保留原始路径和查询字节。URI 的严格数字地址入口可省去解析器。WSS 沿用 `TlsClientContext` 的证书验证、ALPN、客户端身份和恢复票据策略。

`Client.wsConnectDefaults()` 设置 HTTP、WebSocket 和拨号限制。`wsParseUri` 返回相对原 URI 的字节区间、端口、主机类型及查询存在标记。附加 HTTP 头使用等长的名称和值字节数组，原生校验继续限制保留头和重复 Authorization。连接接纳后可以释放输入。现有 `ready()` 在严格的 HTTP 101 和 MQTT 确认之后才成功，`wsConnectInfo()` 可读取 HTTP 状态、收发长度和缓冲统计。

通过 `WsConnectOptions.EnhancedAuth` 启用 MQTT 5 证明。显式和 URI 连接均可使用 `Session`。持久化使用 `wsConnectUriStore` 或 `wssConnectUriStore`，本地证明通过后才提交 OPEN。WSS 建立后可用 `takeTlsResume()` 交接新取得的 TLS 1.3 凭据。

```powershell
./xl.exe run extlibs/xmqtt/examples/publish_over_websocket.xl --native-linkage dynamic
```

从配套候选包运行。Linux 使用 `./xl`。示例以标准库搭建回环对端，输出 `upgraded /mqtt?room=tea` 和 `peer acknowledged tea`。如果已用标准库完成握手，可以直接移交连接，见下文。 [WebSocket 验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-websocket-client-candidate-20261205.json)

### 自动重连与连接租约

`Reconnect.defaults()` 提供原生的退避、超时、Session 限制和可重试状态。`Reconnect.start` 使用现有 `NetEngine` 和单独的清理池，复制 CONNECT 并在所属 Worker 上调用 `ReconnectFactory`。工厂通过 `ReconnectAttempt` 选择 TCP、TLS、WS 或 WSS 入口，也可用 `reject` 返回明确的失败状态。工厂读取本代的身份、Clean Start 和客户端配置，可按原生约束调整配置。工厂入参和 `ReconnectEvent` 都只在当前回调内有效。

`ClientLease.allocate()` 创建可复用租约。`tryAcquire` 返回 1 表示获得当前在线代，返回 0 表示离线或租约容量已满。发送、收件和结果接口绑定到租约所属的客户端，已返回的 Future 在重连后仍代表旧代。释放租约后，控制器才能物理销毁旧 Client 并开始下一次连接。结束时依次停止控制器、释放租约、等待物理退役并关闭控制器。连接代数与失败状态可用 `info()` 查询。

```powershell
./xl.exe run extlibs/xmqtt/examples/reconnect_a_loopback_session.xl --native-linkage dynamic
```

从配套候选包运行。Linux 使用 `./xl`。示例通过同一个回环监听器观察两代连接，输出 `online generation 1` 和 `online generation 2`。 [自动重连验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-reconnect-client-candidate-20261205.json)

### 订阅意图恢复

`Reconnect.startSubscribed` 在连接前登记初始 SUBSCRIBE 报文。两个等长数组分别传入报文和可选属性，属性缺省的项填 `null`。`initialCount` 为 `-1` 时取两数组的长度。原生控制器在启动时复制每组过滤器和属性。同一过滤器后出现的版本会覆盖前一个版本，数组里的报文和属性可以在调用返回后关闭。

用 `subscribeIntent` 和 `unsubscribeIntent` 在在线或离线时提交意图，报文的标识符保持为 0。返回值包含原生接纳状态和修订号，只有提交成功才产生修订号。已接纳的更新仍可能在发送之前被更新的意图覆盖。对同一过滤器持续使用意图接口，避免绕开登记表直接调用租约的订阅方法。

用 `subscriptionsInfo()` 检查结算进度，用 `subscriptionInfo(filter)` 查单条过滤器。单条查询返回 `1` 表示命中，`0` 表示不存在，原生参数错误会按 xlang 的错误规则抛出。`FailOnRejected=false` 允许控制器在部分过滤器被拒绝后上线，每条过滤器仍保留拒绝原因。`SubscriptionNotify` 在原生 Worker 上运行，提供本次实际发送的有序过滤器子集和对应结果。回调内可以查询、提交新意图或请求停止。请求和结果只在回调中有效，`retainAck()` 可把只读 ACK 交给应用线程并独立关闭。

```powershell
./xl.exe run extlibs/xmqtt/examples/restore_subscriptions_after_reconnect.xl --native-linkage dynamic
```

Linux 使用 `./xl`。本机回环对端两次都报告没有旧 Session，示例输出 `confirmed weather/+ in generation 1` 和 `confirmed weather/+ in generation 2`。 [订阅恢复验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-subscription-recovery-candidate-20261205.json)

### 持久化自动重连

`Reconnect.startStore` 接管一个已断线的 `Session`，持有对应的 `StoreWriter` 和壁钟回调。Session 可以从新日志创建，也可以从已提交的日志前缀恢复。Session 标识符与 CONNECT 必须一致。连接回收池与 Writer 的文件 I/O 池分别启动。壁钟返回可信、非递减的 Unix 毫秒，在原生 Worker 上执行，调用须立即返回。

启动成功后，原 Session 句柄可关闭，其原生状态由控制器负责销毁。启动失败时，可以复用原 Session 和 Writer。结束时先停止控制器并释放租约，再等待并关闭控制器，最后停止 Writer。Writer 在控制器销毁前保持保留，即使连接已物理退役。

工厂在 TCP、TLS 和 WS/WSS URI 上使用上游对应的持久化入口。`attempt.durable()` 可以判断当前工厂是否由持久化控制器调用。`Reconnect.startStoreSubscribed` 可以同时恢复协议会话和订阅意图。日志保留 QoS 会话义务，应用在新进程里重新提供订阅计划。发布结果仍属于原连接，可通过 `storeOutcome()` 检查对应日志效果。

```powershell
./xl.exe run extlibs/xmqtt/examples/reconnect_with_a_durable_session.xl --native-linkage dynamic
```

Linux 使用 `./xl`。示例将未确认的 QoS 1 发布写入本机临时日志，断线后用同一报文标识符重放，输出 `durable reconnect replayed packet 7 in generation 2`。 [持久化重连验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-durable-reconnect-candidate-20261205.json)

### TCP 服务端

`Server.defaults()` 提供原生 broker 限额。`Server.start` 使用已有的 `NetEngine`，可选 `ServerAuthorize` 和 `ServerAuthorizeTopic` 分别处理 CONNECT 和发布、订阅策略。两个回调在连接所属 Worker 上运行，应迅速返回 ALLOW、DENY 或 BUSY。回调可读原生状态或调用请求视图的 `stop()`。请求视图只在该次回调内有效，调用方可按需复制身份、主题和 Will 字段。默认允许匿名连接。需要监听外部地址时，先提供应用授权策略。

`listenTcp` 可以绑定多个 `NetAddress`，每次返回实际端口。它使用原生 XRT listener，在 Accept Worker 上由 `xmqttServerAttach` 接管流。监听器的 `Stream.ReadLimit` 应覆盖 broker 的 `Codec.MaxPacketBytes`。使用 `Allow311=true` 启用 MQTT 3.1.1，默认接受 MQTT 5。

`stop()` 封闭监听入口并请求结束活跃连接。`waitFor(timeout)` 用同一个毫秒预算等待所有 listener 回调和 MQTT 连接退役，调用在 Engine Worker 外执行。完成后用 `close()` 销毁 broker，再关闭 Engine。

```powershell
./xl.exe run extlibs/xmqtt/examples/forward_a_local_mqtt_message.xl --native-linkage dynamic
```

Linux 使用 `./xl`。两个真实 MQTT 客户端通过本机 broker 订阅和发布，输出 `forwarded sensors/room 21`。 [TCP broker 验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-tcp-broker-candidate-20261205.json)

### TLS 服务端

练习 TCP 服务端之后，可以用 `listenTls(address, config, tls)` 为同一 broker 增加 TLS 监听。第三个参数使用标准库 `TlsServerContext`，证书、SNI 选择器、ALPN 和会话恢复查找都沿用标准库配置。第四个参数可传入 `TlsStreamOptions`，例如为 TLS 握手设定单独时限。broker 的 MQTT CONNECT 时限包含 TLS 握手，TLS 明文缓冲上限需要覆盖 broker 的最大 MQTT 报文和一个最大 TLS 记录。

`listenWs(address, config)` 在 `/mqtt` 接受 WebSocket 客户端。`listenWss(address, config, tls)` 使用标准库 `TlsServerContext`，也可在第四个参数传入 `TlsStreamOptions`。两种入口均可设置精确匹配的 HTTP 请求目标，查询串参与原样匹配。默认每个监听器最多保留 64 个尚未 Upgrade 的连接，每个连接有 3 秒的 Upgrade 时限。WSS 的这段时间从 TCP 接入开始，包含 TLS 握手。MQTT CONNECT 使用 broker 自己的时限，从 Upgrade 后开始计时。

监听器校验 HTTP Upgrade 与 `mqtt` 子协议，向原生 MQTT broker 移交流及仍在输入缓冲中的前缀。客户端可在请求尾部携带首个 WebSocket 帧。broker 接受二进制消息，多个 TCP、TLS、WS 或 WSS 监听器可共享订阅与会话。停止时 `waitFor` 会等待旧 Upgrade 回调清退，未完成的 Upgrade 受现有时限约束。

可运行示例先建立默认 WS 监听，再配置带自定义请求目标和握手时限的 WSS 监听。两个本地客户端通过同一个 broker 做 QoS 1 转发。示例用课程 CA 验证服务器身份。[从 WS 发布并通过 WSS 接收](hosted/examples/forward_a_local_mqtt_message_over_websocket.xl)

```powershell
./xl.exe run extlibs/xmqtt/examples/forward_a_local_mqtt_message_over_tls.xl --native-linkage dynamic
```

Linux 使用 `./xl`。示例仅绑定回环地址，使用配套信任库验证 `localhost`，输出 `forwarded sensors/room 21 over verified TLS`。普通 TCP 与 TLS 监听可共用一个 broker。`stop()` 后使用 `waitFor()` 等待所有监听及 TLS 连接退役，再用 `close()` 释放 broker 和它持有的 TLS 配置。 [TLS 服务端验收与成对基准](../../../dev/release-materials/provenance/xrt-xmqtt-tls-broker-candidate-20261205.json)

### 服务端 MQTT 5 增强认证

`Server.startAuth` 为带认证方法的 MQTT 5 CONNECT 启用增强认证。`Server.startAuthRequired` 要求每个连接提供认证方法，缺少方法的 MQTT 5 客户端和 MQTT 3.1.1 客户端会收到拒绝。普通 CONNECT 和主题授权仍适用。TCP 与 TLS 可以使用同一套 broker 认证策略。

`Server.authDefaults()` 提供原生轮数、交换字节数和在线重新认证时限。`ServerAuthRequest.phase()` 区分首次 CONNECT、在线重新认证和后续步骤。`connect()` 在首个 CONNECT 步骤提供同一回调范围内的报文视图。应用可以用 `setExchange` 保存自己的值，用 `setExchange(null)` 清除它。原生交换完成、拒绝、超时或退役时，释放回调可读取最后保存的值。请求及释放视图只在各自回调中可用。

`setReply(b"")` 发送显式空证明，`omitReply()` 省略该属性。未设置回复时也会省略。应用用 `XMQTT_SERVER_AUTH_DENY` 表示拒绝，用 `XMQTT_SERVER_AUTH_UNSUPPORTED` 表示方法不受支持。重新认证期间，现有权限仍按原生协议规则生效。

```powershell
./xl.exe run extlibs/xmqtt/examples/run_a_broker_auth_exchange.xl --native-linkage dynamic
```

Linux 使用 `./xl`。示例在本机完成两轮挑战和在线重新认证，分别输出 `broker accepted two challenge responses` 和 `broker accepted online reauthentication`。 [服务端增强认证验收与基准](../../../dev/release-materials/provenance/xrt-xmqtt-server-auth-candidate-20261205.json)

### 服务端快照与恢复

在 broker 所属线程上调用 `closeForCheckpoint()` 停止接入并保留持久会话。`waitFor()` 确认连接和监听器全部退出后，调用 `visitRetained()` 和 `visitSessions()`。回调只在本次访问期间借用记录。要在回调外使用字节数据，请显式调用 `copyPublish()`、`copyPublisherId()`、`copyData()` 或 `copyGroup()`。如果任一次遍历返回 `false`，丢弃未完成的快照。会话记录必须按访问顺序保存。

从同一快照启动时，先在同一所属线程创建新 broker，再调用 `restoreRetainedColumns()` 和 `restoreSessionColumns()`，最后启动监听。每组列按记录序号对应，列长度必须覆盖指定记录数，缺失的可选字节字段传空字节串。向两个接口传入相同的可信停机时长（毫秒）。两次恢复分别按原生合同回滚，任一个失败时销毁新 broker。

基本示例在同一进程内重启 broker。也可用两个独立进程先写入再读取快照文件。

```powershell
./xl.exe run extlibs/xmqtt/examples/restart_a_local_mqtt_broker.xl --native-linkage dynamic
./xl.exe run extlibs/xmqtt/examples/restart_a_local_mqtt_broker.xl --native-linkage dynamic -- save broker.json
./xl.exe run extlibs/xmqtt/examples/restart_a_local_mqtt_broker.xl --native-linkage dynamic -- restore broker.json
```

Linux 使用 `./xl`。示例对应用拥有的 JSON 文件执行原子写入，用 Base64 保存二进制字段、十进制字符串保存完整的 64 位标识和时限。重启后以 MQTT 报文验证 `SessionPresent`、待送 QoS 1 消息和 PUBACK，并用新客户端订阅验证保留消息。常规持久客户端需要独立保存自己的 `Session`。 [服务端快照候选回执](../../../dev/release-materials/provenance/xrt-xmqtt-server-checkpoint-candidate-20261205.json)

### 在线提交保留消息

在新 broker 上调用 `setRetainedCommit(pendingBytes, submit)`，然后恢复会话或开放监听。`pendingBytes` 限制原生待提交记录和排队数据的内存。原生 broker 在网络 Worker 上调用 `submit`，不同 Worker 可以同时进入回调。`info()` 返回 MQTT 版本、是否为删除标记、以毫秒计的剩余有效期和提交时的 XRT 单调秒数。需要持有主题、发布者或完整 PUBLISH 时，调用相应的 `copy` 方法。

回调返回前可以选择以下方式。

- 已获得权威存储的确定结果时，调用请求的 `complete(result)`。
- 需要把 I/O 交给应用线程时，调用 `take()` 取得唯一的 `ServerRetainedTicket`。成功转交后不再访问请求。在票据完成前可读取它的记录，成功完成后调用 `close()` 释放包装对象。
- 确定此次请求没有产生持久化变更时，可以直接返回，拒绝提交。

`XMQTT_SERVER_RETAINED_COMMITTED` 表示已持久化，`XMQTT_SERVER_RETAINED_REJECTED` 表示确定无变更，`XMQTT_SERVER_RETAINED_UNKNOWN` 会封闭原生 broker 的接入并要求从权威存储恢复。主动关闭未完成的票据等同报告结果不确定。关闭 broker 后仍需完成已接收的票据，`waitFor()` 会等它们在原生 Worker 上退役，再关闭 broker 和 Engine。

```powershell
./xl.exe run extlibs/xmqtt/examples/commit_a_retained_mqtt_message.xl --native-linkage dynamic
```

Linux 使用 `./xl`。示例只允许一条待提交记录，将票据交给应用线程并原子写入文件，写入成功才确认。它随后用新 broker 和新订阅者验证恢复，输出 `acknowledged retained weather after file commit` 和 `restored retained weather for a fresh subscriber`。 [在线保留消息候选回执](../../../dev/release-materials/provenance/xrt-xmqtt-server-retained-candidate-20261205.json)

### 在线会话事务

创建 broker 后选择一种会话存储入口。`setSessionReset` 在新建会话前提交旧记录的删除。`setSessionCommit` 还覆盖已恢复的入站 QoS 2 标识符删除，完成后才发送 PUBCOMP。`setSessionTransactions` 提供带会话标识、协议字段及变更内容的事务入口。三者互斥，需要在恢复会话及开放监听前设置。

`request.info()` 返回操作和报文标识符。完整事务还可通过 `transactionInfo()` 读取会话标识、收发阶段、时限、遗嘱和可选的保留消息变更。使用 `visitSubscriptions()` 读取每个过滤器的最终变更，使用 `visitRecipients()` 读取实际持久接收方及其投递标识。每行仅在其访问回调中有效。返回 `false` 中止遍历，遍历时保持票据有效。字段和字节复制可在请求期读取，也可在 `take()` 后从应用线程读取。完成票据后释放包装对象。放弃未完成的票据会报告 `UNKNOWN`，broker 封闭接入，应用从权威存储恢复。

按存储后端支持的范围启用事务。先启用出站事务，再启用 QoS 1 事务。订阅和会话到期分别启用。保留消息与会话合并提交要求两个 hook 写入同一个权威存储。启用在线遗嘱前需配置出站及会话到期，开启保留消息的 broker 还需要开启合并提交。恢复完整事务会话时，每条 SESSION 记录需要非零会话标识。broker 关停后仍需完成已接收的票据，再等待退役及释放。

```powershell
./xl.exe run extlibs/xmqtt/examples/commit_a_mqtt_subscription_edit.xl --native-linkage dynamic
```

Linux 使用 `./xl`。示例先持久化一个会话，再校验同一会话标识并保存 `weather/+` 订阅。它使用两次真实 MQTT 操作验证文件提交前连接和订阅仍在等待，成功输出 `acknowledged weather/+ after the session file commit`。 [在线会话事务候选回执](../../../dev/release-materials/provenance/xrt-xmqtt-server-transactions-candidate-20261205.json)

## 移交已经升级的 WS 和 WSS 连接

[回环范例](hosted/examples/attach_after_upgrade.xl)先后连接同一个本机消息代理的 WS 和 WSS 端口，两次均等待 MQTT 的 CONNACK。需要配套的原生包和带有流移交接口的 SDK。此适配器按需编译。

1. 用 `WsUpgrade.client(host, WsClientOptions("mqtt"))` 发起握手。WSS 使用标准库建立并校验证书的受管 TLS 流。
2. 用 `Http1TcpTransport` 或 `Http1TlsTransport` 读取响应头，调用本次握手的 `checkResponse`，确认服务端接受了 `mqtt` 子协议。启用压缩、握手未完成或已到达文件尾时不能移交。
3. 保存 `transport.detach()` 的结果，让连接与响应头之后已经读取的字节一起转交。用 `Client.allocate()` 创建空客户端，准备 CONNECT 包。以 TCP 为例，调用 `WsHandoff.attachTcp(client, detached, verified, Client.defaults(), WsHandoff.defaults(), packet)`。TLS 对应 `attachTls`。还可传入会话、连接属性、遗嘱属性和事件回调。
4. 原生接收函数在连接所属的 Worker 上执行。成功后只能通过客户端继续操作，原流的所有别名均失效。接管成功和 MQTT 登录完成是两个步骤，后者需等待 `client.ready()`。拒绝接管时，分离出来的流和预读数据仍归调用方，可更正设置后重试。

[契约测试](test/ws_handoff_contract.xl)检查移交失败的回滚、重复移交和回调。[对照程序](bench/handoff_workload.xl)测量创建默认配置的成本，计时不含网络和握手。

## 迁移范围

旧 `mqtt` 运行包仍保留，迁移示例见[从 mqtt 迁移](#从-mqtt-迁移)。 [原生基线回执](../../../dev/release-materials/provenance/xrt-xmqtt-wire-native-baseline-20261204.json)
