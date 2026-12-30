# flatbuffers 2.2.0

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
- 支持普通表、嵌套表、标量、字符串、枚举、结构体、联合字段和向量。本版拒绝 64 位偏移、内嵌 FlexBuffers 或嵌套 FlatBuffer 属性。检查深度上限为 64，表访问上限为 100 万。尚未验证 Linux。
- 1.0 的 `type`、`typeSize`、`align`、`vtableOffset`、`builderState` 继续使用原编号和含义。

## 发送不同类型的事件

[事件范例](examples/events.xl)用同一张表保存通知或测量结果。联合字段 `item` 有一个配套的 `item_type`，用于选择该条记录的内容类型。联合向量中的每个位置也有独立的标签。

```xl
import flatbuffers

auto schema = flatbuffers.Schema(`table Notice { text:string (required); }
table Reading { value:int; }
union Payload { Notice, Reading }
table Event { items:[Payload]; } root_type Event;`)
try
    string record = `{"items_type":["Reading","Notice"],"items":[{"value":24},{"text":"ok"}]}`
    auto packet = schema.encode(record)
    assert schema.verify(packet)
    println(schema.decode(packet))
finally
    schema.close()
end
```

- 支持表、结构体和有别名的字符串成员。使用连续的 8 位类型编号，0 留给 `NONE`，成员从 1 开始。当前上游反射验证器按编号直接索引成员表，因此会在加载时拒绝跳号的联合定义。
- JSON 中先给出类型标签，再给出内容。可选单值可以同时省略标签与内容。向量可为空，类型数组必须与内容数组等长，元素使用实际成员类型，不能使用 `NONE` 占位。
- 解码前检查类型标签、两列的配对关系、每个成员的偏移与所选表的必填字段。线上的标签决定解码方式，布局兼容的两种成员仍需通过业务规则区分。格式说明见 [FlatBuffers schema](https://flatbuffers.dev/schema/#unions)。

## 读取连续记录

[分段读取范例](examples/stream.xl)用同一个 schema 编写两条带长度前缀的消息，把第一条的前缀拆开，最后一起读出两条记录。发送端用 `Schema(definition, sizePrefixed=true)` 编码，将返回的字节串依次写入文件或连接即可。

```xl
auto reader = flatbuffers.StreamReader(definition)
try
    for chunk in chunks
        reader.append(chunk)
        while true
            auto text = reader.nextJson()
            if text == null then break end
            println(text)
        end
    end
    reader.finish()
finally
    reader.close()
end
```

- `StreamReader(definition, maxRecordBytes=16777216, maxBufferedBytes=67108864, emitDefaults=false)` 使用四字节小端前缀。前缀值不包含自身，单条限制包含前缀，范围为 12 至 2147483647 字节。缓冲上限不得小于单条限制，最大 2147483647。两者都不限制解码输出的内存用量。
- `append(bytes)` 追加任意片段。超过缓冲上限时抛出 `RangeError`，保留原有数据，可先取出已完成的记录或改用较小片段。用 `buffered()` 查看尚未读取的字节数。
- `next()` 取出校验通过的完整记录，含前缀。`nextJson()` 取出并解码下一条记录。两者都会消费一条，输入不足时均返回 null。每次追加后应反复读取直至返回 null。
- 读到文件末尾时调用 `finish()`。仍有完整记录时抛出 `RuntimeError`，可继续读取。剩余半条记录时抛出 `ValueError`。单条记录超限会抛出 `RangeError`，正文不符合 schema 会抛出 `ValueError`。遇到截断、非法记录或单条超限后，需用 `clear()` 丢弃余下数据并从已知边界重新开始。
- 正常结束后也可用 `clear()` 开始新流。`close()` 释放资源后无法继续使用。已经返回的记录独立保存，不受清空和关闭影响。

## 验证

仓库根目录执行下列命令。需要 Python 3.12 和支持 C++17 的 g++，Windows 使用 MinGW-w64。

```text
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check flatbuffers --fetch
```

上游源码包按 SHA-256 固定。候选附带 LICENSE。脚本解包后运行静态检查、JIT 和 AOT，并使用上游 Python Builder 和 Table 做双向交换。覆盖普通及带前缀消息、含零字节的字符串、64 位整数、嵌套表、结构体、枚举、向量、缺省值、字段演进、异常输入、BFBS 根表信息和跨语言分段读取。[联合类型测试](test/unions.xl)用 Python 构造表、结构体、字符串混合的普通消息和带前缀消息，检查 xlang 的解码结果，反向读取 xlang 输出的每个成员。每种布局再测试 13 份不符合声明的输入。验证结束后仅保留一份成品 ZIP 和记录，临时目录自动删除。

将 `XLANG_PACKAGE_PATH` 指向解包的 `extlibs` 可运行 `xl run lib/bindings/flatbuffers/examples/order.xl`。部署 AOT 程序时需要随附 native 目录下的动态库。
