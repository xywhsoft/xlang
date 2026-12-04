# xmqtt 报文编解码与连接协商源码候选

本包复用锁定的 `xmqtt_wire`、`xmqtt_properties`、`xmqtt_packet`、双版本 codec 和 `xmqtt_negotiation`。它实现 MQTT 5.0 与 3.1.1 的线协议、完整报文编解码和连接协商，以及 MQTT 5.0 的属性段。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 运行示例

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/measure_a_split_header.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/read_a_coalesced_frame.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/write_binary_into_buffer.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/read_repeated_properties.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/write_ordered_properties.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/encode_a_connect311.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/decode_a_publish5.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/check_negotiated_publish.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/read_connection_refusal.xl
```

先从分片固定头计算应收长度，再从粘连的输入中定位首帧，最后向调用方缓冲区写入包含零字节的字段。三个示例分别打印两行 `more` 和 `131`、一行 `2 4 6`、一行 `0002ff00`。Linux 设置同一源码搜索目录并使用 `release/linux_x64/xl`。

属性示例依次展示读取重复的 Subscription Identifier，以及按插入顺序编码 User Property。输出分别为三行 `5`、`1`、`1` 和一行 `0e2600016e0001612600016e000162`。

报文示例依次构建 MQTT 3.1.1 CONNECT 和解码带属性的 MQTT 5 PUBLISH。输出分别为 `100e00044d5154540402001e00026964`，以及两行 `9 8 1` 和 `1`。

协商示例依次检查 PUBLISH 的发包限制和读取 CONNACK 拒绝信息。输出分别为三行 `30 1`、`13`、`qos restricted`，以及两行 `156` 和 `other`。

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

## MQTT 3.1.1 和 MQTT 5 报文

`Packet.open(propertyCapacity, topicCapacity)` 创建本线程可反复使用的报文对象。两个容量分别限制解码时的属性和订阅项工作区，独立于 `CodecConfig` 的报文、载荷和项数限制。`Packet.defaults` 取原生默认配置，`start` 调用原生初始化器并设置对应的固定标志。构建时按报文类型设置头部、CONNECT 字段、PUBLISH 载荷、订阅项或应答原因。

`read311` 和 `read5` 各解码一个报文，须显式给出发送方向。只有 `DONE` 会替换当前报文，且 `Consumed` 不包含后续报文。`HasIssue` 表示原生本次写入了 `Issue`。`Status` 和 `Issue` 的分类以及偏移独立于诊断分配。`raiseReadError` 消费并抛出最近一次读取保存的诊断。

解码成功后，`Packet` 保留原始字节值和原生描述符。`connect`、`publish`、`topicAt`、`propertyAt` 和 `reasons` 使用输入中的字节范围。后续设置或追加的字段使用各自传入值中的范围。需要独立数据时，可用相应的 `copy` 方法。`copyWire` 返回最后一次成功读取的原始报文字节，后续修改通过重新编码产生新的字节。

`measure311`、`measure5`、`write311Into` 和 `write5Into` 分别执行原生预检。写入失败保持调用方 `Buffer` 的内容。MQTT 5 编码接受可选属性表和 Will 属性表，借用仅持续到本次调用结束。省略某个表时使用报文自身解码得到的属性，传入空表可显式清空。MQTT 3.1.1 会拒绝它无法编码的 MQTT 5 属性与形式。

## 连接协商与发包限制

`Negotiated.defaults` 返回原生 MQTT 5 配置。可显式选择 MQTT 3.1.1，并指明本地会话状态是否存在。`apply` 对 CONNECT 和 CONNACK 各做一次原生预检，然后给出协商状态。正常接受和正常拒绝都会提交结果。错误保留上一份已提交结果。`info` 可读到版本、原因码、收发限制、保活秒数和原生能力标记。

`check` 校验待发报文，只有 `DONE` 提供所需字节数。限制状态保留原生 `Issue` 与属性编号，诊断分配失败时仍可读取这些字段。`raiseError` 消费最近一次失败的诊断。调用 `check` 后，应用仍负责发送、QoS 流控和连接状态。

`apply` 可借用分别属于 CONNECT、CONNACK 和 Will 的属性表。`check` 可借用待发报文的属性表和 Will 表。属性表只在调用期间借用。协商对象按需持有客户端 ID、认证方法、服务器引用和响应信息所在的原始字节值，使结果可以跨报文和属性表的关闭继续使用。解码输入的完整字节缓冲区可能因此继续存活。`copy` 方法按需生成独立字节值，保留空文本与缺失字段的区别。

## 当前范围

会话、传输与服务端仍待接入。现在的 `mqtt` 运行包仍提供旧的接口和 TCP 握手。 [原生基线回执](../../../dev/release-materials/provenance/xrt-xmqtt-wire-native-baseline-20261204.json)
