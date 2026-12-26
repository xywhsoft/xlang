# flatbuffers 2.0.0

使用 FlatBuffers 25.12.19 的 C++ 解析器。给定自包含的 .fbs 文本，可以把 JSON 对象编码为二进制消息，按相同或兼容的 schema 检查并解码消息，也可导出 BFBS 二进制 schema。

```xl
import flatbuffers

string definition = `table Order { customer:string (required); counts:[uint]; } root_type Order; file_identifier "ORDR";`
auto schema = flatbuffers.Schema(definition)
bytes data = schema.encode(`{"customer":"小林","counts":[2,5]}`)
assert schema.verify(data)
println(schema.decode(data))
schema.close()
```

## 使用约定

- `Schema(definition, sizePrefixed = false, emitDefaults = false)` 要求声明根表。可用 `file.readText` 读取应用提供的可信 schema。禁用文件包含，需把类型定义放在同一份文本中。启用 `sizePrefixed` 时，每条消息前有四字节小端长度，长度不含前缀。收发端需约定相同的模式。
- `identifier()` 返回四字节文件标识，未声明时返回空字符串。`compiled()` 返回标准 BFBS 字节副本，无消息长度前缀。文件标识有助于区分消息类型，未设置标识的不同 schema 可能具有兼容布局。
- `encode(text)` 接收 JSON 对象文本。键名须加双引号。缺少必填字段、未知字段或整数越界会抛出 `ValueError`。编码失败后可以再次调用。
- `verify(data)` 按 schema 检查消息结构，包括长度前缀、标识、表、必填字段、间接偏移、向量和字符串终止符。检查不涉及应用层规则。`decode(data)` 先检查结构，再生成紧凑的 JSON 文本。默认省略未存储的标量，启用 `emitDefaults` 后输出其默认值。非 ASCII 和控制字符使用 JSON 转义，特别是内部零字节。浮点文本精度受上游生成器限制。
- 每个对象可复用，适合在同一线程处理同类消息。`close()` 可重复调用。返回的字节和文本在下一次调用及关闭后仍可使用。接口会分配副本，处理大消息时应限制输入和展开后的 JSON 规模。
- 支持普通表、嵌套表、标量、字符串、枚举、结构体及常用向量。本版拒绝联合类型、64 位偏移、内嵌 FlexBuffers 或嵌套 FlatBuffer 属性。检查深度上限为 64，表访问上限为 100 万。尚未验证 Linux。
- 1.0 的 `type`、`typeSize`、`align`、`vtableOffset`、`builderState` 继续使用原编号和含义。

## 验证

仓库根目录执行下列命令。需要 Python 3.12 和支持 C++17 的 g++，Windows 使用 MinGW-w64。

```text
python -B tools/check_flatbuffers_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

上游源码包按 SHA-256 固定。候选附带 LICENSE。脚本解包后运行静态检查、JIT 和 AOT，并使用上游 Python Builder 和 Table 做双向交换。覆盖普通及带前缀消息、含零字节的字符串、64 位整数、嵌套表、结构体、枚举、向量、缺省值、字段演进、异常输入和 BFBS 根表信息。

将 `XLANG_PACKAGE_PATH` 指向解包的 `extlibs` 可运行 `xl run lib/bindings/flatbuffers/examples/order.xl`。部署 AOT 程序时需要随附 native 目录下的动态库。
