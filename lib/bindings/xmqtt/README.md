# xmqtt 线协议源码候选

本包复用锁定的 `xmqtt_wire` 和宿主 XRT Unicode，实现 MQTT 5.0 与 3.1.1 的线协议基础。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 运行示例

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/measure_a_split_header.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/read_a_coalesced_frame.xl
release/win_x64/xl.exe run lib/bindings/xmqtt/examples/write_binary_into_buffer.xl
```

先从分片固定头计算应收长度，再从粘连的输入中定位首帧，最后向调用方缓冲区写入包含零字节的字段。三个示例分别打印两行 `more` 和 `131`、一行 `2 4 6`、一行 `0002ff00`。Linux 设置同一源码搜索目录并使用 `release/linux_x64/xl`。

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

## 当前范围

线协议层保留原生帧边界和版本差异。属性、完整报文编解码、会话、传输与服务端仍待接入。现在的 `mqtt` 运行包继续提供旧的报文构建、解析和 TCP 握手。 [原生基线回执](../../../dev/release-materials/provenance/xrt-xmqtt-wire-native-baseline-20261204.json)
