# MongoDB

This package uses the official MongoDB C Driver and libbson 2.5.10. Run
`xl run examples/query.xl` with `XLANG_MONGODB_URI` set to a reachable server.
`examples/aggregate.xl` groups an orders collection by category.
`examples/bson.xl` works offline.

## 在指定操作内提供 OIDC 凭据

[发货台身份配置](examples/dispatch_identity.xl)在离线环境创建客户端，检查 TLS 配置并确认尚未请求凭据。它不连接身份服务，不能用来判断登录是否成功。

`Connection.withOidc(provider, work)` 和 `Pool.withOidc(provider, work)` 在当前线程执行 `work()`。
当驱动需要凭据时，它会同步调用 `provider(request)`。回调可返回 `OidcCredential(accessToken, expiresInMs)` 或 `null`。
例如已有提供方 `issue` 和查询操作 `readOrders` 时可这样处理。

```xlang
client.withOidc(func(mongodb.OidcRequest request) as mongodb.OidcCredential?
    if request.version != 1 then return null end
    int budget = request.remainingUs()
    if budget == 0 then
        request.cancelWithTimeout()
        return null
    end
    return issue(request.username, budget)
end, func()
    readOrders(client)
end)
```

- 只对使用 `MONGODB-OIDC` 的客户端或连接池安装。驱动已设置 `ENVIRONMENT` 时不能同时使用此回调。
  第一次调用要在取用池内客户端之前。后续可在同一池上再调用。池内客户端和会话不能单独安装。
- 回调参数是快照。用户名缺失时为 `null`。`deadlineUs` 是单调时钟上的绝对微秒值，
  `remainingUs()` 返回剩余微秒数。两者用 -1 表示未指定时限。超时可以调用 `cancelWithTimeout()`。
  进入回调前和返回驱动前会检查时限，超时优先。正在执行的提供方不会被强制打断，外部等待需自行使用剩余时间。
- `expiresInMs()` 表示有效期的毫秒数，-1 表示未设置，0 是明确的零时长。访问令牌不能为空或包含零字节。
  `accessToken()` 返回独立字符串，避免将其写入日志。驱动接收自己的凭据副本，原对象仍由调用者管理。
- 安装的原生回调随客户端或池销毁。操作结束即解除对 xlang 闭包的借用。此后或在其他线程上请求新凭据时返回失败。
  驱动可能缓存先前提供的令牌，离开作用域不清除缓存，也不一定会在下一次操作时重新请求。隔离不同身份时使用独立的客户端或池。
- 提供方不能重入同一客户端或池。作用域不能嵌套，不能在执行过程中关闭所属对象。退出后可正常关闭。
  取出的池内客户端仍应及时归还。调用者应在同一线程上完成操作和驱动回调。

## 按位置反复读取 BSON

[装箱复核](examples/reconcile_scans.xl)从离线扫描仪的原始 BSON 中读取多次扫描和冲销。
每个 `scan` 都有自己的位置。这里使用重复键演示旧格式的导入。向 MongoDB 写新数据时可用数组表示多次扫描。

```xlang
auto fields = mongodb.FieldIndex(record, 500)
record.close()
int first = fields.indexOf("scan")
if first >= 0 then
    println(fields.integerAt(first))
    int second = fields.indexOf("scan", first + 1)
    if second >= 0 then println(fields.integerAt(second)) end
end
fields.close()
```

- `FieldIndex(document, maxFields=1048576)` 复制一份 BSON，另用每个顶层字段 8 字节记录位置。
  创建时顺序读两遍。空文档可以设置上限为零。负上限、超过上限或无法解析顶层字段时抛出 `ValueError`。
  构造成功后可以修改或关闭原文档。
- `length()` 计入重复字段。`keyAt(i)` 和 `kindAt(i)` 按原顺序访问，位置从零开始。
  `indexOf(key, start=0)` 从指定位置开始逐个比较，区分大小写。找不到返回 -1。
  允许从末尾 `length()` 开始空查找。键中不能有零字节。
- `integerAt` 接受 Int32 和 Int64，返回 Int64。`boolAt`、`doubleAt`、`idAt`、`decimal128At`
  按对应类型读取。ObjectId 和十进制字符串是独立副本。`stringAt` 和 `utf8ByteLengthAt` 保留
  UTF-8 值中的零字节。`codeAt` 只读无作用域的代码文本。
- `dateTimeAt` 返回有符号毫秒。`timevalAt` 返回秒和微秒，按驱动向零截断。
  例如 -1234 毫秒返回 -1 秒和 -234000 微秒。跨过 Windows 的 32 位秒数范围时仍保留完整秒数。
- 类型不匹配和越界时抛出 `ValueError`。关闭后再读抛出 `RuntimeError`。嵌套文档和数组只在顶层
  列出键和类型，需要深入读取时使用 `Fields.children()`。索引不支持写入，也不提供并发访问保证。

## 一批 ObjectId 的位置和时间

[标签续打](examples/resume_labels.xl)从有序清单中的第一条待打印记录开始。一个包裹可以有多个
相同的标签，定位时要保留第一次匹配。清单在本地处理，无需连接服务。

```xlang
auto ids = mongodb.ObjectIdList("6553f1000011223344556601" + "6553f1000011223344556603")
auto key = mongodb.ObjectId("6553f1000011223344556602")
assert ids.indexOf(key) == -1
assert ids.lowerBound(key) == 1
auto saved = ids.at(1)
ids.close()
assert saved.unixSeconds() == 1700000000
```

- 传入 `bytes` 时每 12 字节一个编号，传入 `string` 时每 24 个十六进制字符一个编号，中间不加分隔符。
  两种输入均可为空。长度错误或含非法字符时抛出 `ValueError`，不会返回部分清单。
- `length()` 是编号个数。位置从零开始，`at(i)` 返回独立的 `ObjectId`。`toBytes()` 返回紧凑的二进制副本。
  关闭清单后这些副本仍可用。`unixSecondsAt(i)`、`hashAt(i)` 直接读取单项，越界时抛出 `ValueError`。
- `isSorted()` 按 ObjectId 的 12 字节顺序判断是否非递减。`indexOf(key)` 返回第一次匹配的位置，
  找不到时返回 -1。有序时二分查找，无序时顺序查找，始终保留原顺序。
- `lowerBound(key)` 只接受有序清单，返回第一个大于等于目标的位置，超过最后一项时返回 `length()`。
  无序输入会抛出 `ValueError`。调用方如需精确匹配，可直接使用 `indexOf`。

## 读取二进制载荷中的传感器数据

[冷链记录](examples/sensor_packet.xl)读取二进制字段 `sample`。设备将通道号、报文序号和温度
按大端序写入 10 个字节。范例关闭文档后仍能解码，识别出第 258 帧中需要复查的 12 号通道。

```xlang
auto sample = mongodb.BinaryView(reading.requireField("sample").asBinary(), true)
int channel = sample.uint16At()
int sequence = sample.uint32At(2)
auto degrees = sample.float32At(6)
```

- `BinaryView(data, bigEndian=false)` 保存字节串，默认按小端序读取。字节序仅适用于字段中的载荷。
  解析整个 BSON 文档请用 `Document.fromBytes`。
- `uint16At` 和 `uint32At` 返回非负的 `int`，`uint64At` 返回 `uint64`。
  `float32At` 和 `float64At` 分别返回 `c_float` 和 `c_double`。
- 每个方法接受从零开始的字节偏移，默认读起始位置。偏移无需对齐。
  `length()` 给出字节总数。偏移为负或余下字节不足时抛出 `ValueError`，可更正偏移后重新读取。

## 为定长标签准备 C 字符串

[货架标签](examples/shelf_code.xl)从 BSON 订单读取批次号。第一次写入的缓冲区放不下整张标签，
程序按返回的字节数加一个终止零重新分配，第二次才把 `A17-0042` 交给打印端。无需启动数据库。

- `cStringLength(data, limit=2147483647)` 在字节串中查找第一个零字节。最多读取可用的
  `limit` 个字节。没找到就返回检查过的字节数。不需要预先添加终止零。
- `cStringPrefix(text, maxBytes)` 复制前缀，返回独立字节串，不含终止零。
  `copyCString(destination, text)` 写入 `Buffer`，返回实际复制的字节数。
  只要容量非零，就会为终止零保留一字节。终止零以后的内容由所在平台的 libbson 决定。
- `compareCStringIgnoreCase(left, right)` 返回负数、零或正数。大小写比较沿用本机 C 运行库规则，
  不执行 Unicode 规范化。所有 C 字符串参数拒绝内嵌零字节。
- `BsonFormat(pattern, value)` 接受一个有类型的字段和任意数量的 `%%`。
  字符串使用 `%s`，整数使用有符号 32 位 `%d`、`%i` 或无符号 32 位 `%u`、`%o`、`%x`、`%X`，
  双精度值使用 `%f`、`%e`、`%g` 及大写形式。数值文本遵循进程的区域设置。
  支持适用的标志、固定宽度与精度，两者上限各为 4096。格式串最多 1 MiB，文本值最多 16 MiB。
  不支持位置参数、星号宽度、长度修饰符和任意原生可变参数。
- `render()` 返回完整字节串。对非空缓冲区，`writeTo(destination)` 保留终止零，
  返回完整结果所需的字节数，不包含终止零。结果大于等于容量就表示截断。
  容量为零时遵循 libbson 的约定返回 0，不能用它预测所需长度。
  字段与实参不匹配、越界或格式错误会在写入前抛出 `ValueError`。
  截断可能切开 UTF-8 字符，按文本使用前可调用 `utf8Valid`。

## 按字节预算组装 BSON

[手持终端包裹记录](examples/parcel_buffer.xl)在 24 字节的起始空间内写入路线。扫码后，扩容策略允许把
缓冲区增至 64 字节，以便加入件数和含零字节的标签。超出预算的备注被拒绝，已写入的字段仍可发送。

- `BsonBuffer(capacity)` 用 `bson_new_from_buffer` 创建一个 BSON 文档。容量单位是字节，范围为
  5 到 2147483647。空文档占 5 字节。`used()` 统计当前编码长度，`capacity()` 是保留空间，
  `required(fields)` 返回追加给定文档全部字段后需要的总字节数。
- `tryAppend(fields)` 保留字段顺序、类型和重复键。容量不足时返回假，原文档不变。传入可选的
  `grow(current, needed)` 回调，只在需要增加空间且最终长度可表示时调用。返回 0 拒绝本次操作，
  返回满足要求的容量允许扩容。无效容量抛出 `ValueError`。
- 回调期间不能重入同一缓冲区。此时字段已有独立快照，回调可以修改或关闭源文档。回调抛错后可重试。
  绑定层先申请新空间，成功复制后再替换旧空间。策略回调不直接充当 C 分配器。驱动内部的内存耗尽行为仍依照 libbson。
- `trim(minimum=5)` 尝试把容量缩至 `used()` 和 `minimum` 中的较大值，返回减少的容量（字节）。
  它不会扩容或截断文档。下限范围为 5 到 2147483647。申请替换空间失败会抛出
  `RuntimeError`，当前文档、容量和已导出的快照均保持原样。操作期间新旧缓冲区短暂共存。
- `reserve(capacity)` 只增不减。`clear()` 清空文档并保留空间。`snapshot()` 与 `toBytes()` 生成独立的
  文档和字节副本。`close()` 可重复调用，已导出的副本仍然有效。

[装车交班](examples/close_manifest.xl)先保存 D4 的发运快照，再调用 `clear()` 和 `trim(64)`，
把 4096 字节缓冲区缩至 64 字节后交给 D5 复用。若想保留已写入的内容，只需调用 `trim()`。
返回值反映缓冲区容量变化，操作系统报告的进程内存未必同步下降。

## 批量插入 BSON 文档

[扫描批次](examples/scan_batch.xl)在离线环境汇总三个装卸口的 42 件货。连接数据库后，可将同一个批次交给
`collection.insertBatch(scans)`，也可调用 `connection.insertBatch(database, collection, scans)`。
两者都直接使用 `mongoc_collection_insert_many`，保留二进制、时间戳和整型宽度。选项仍使用 JSON 字符串。

- `BsonBatch(limit=256)` 按追加顺序保存文档，按需增长。容量范围为 1 至 2147483647。
  `size()` 返回当前文档数，`at(index)` 按零起始下标返回独立副本。修改副本不影响批次。
- `append(doc)` 复制文档，原文档仍可读写。`take(doc)` 调用 `bson_steal` 转交所有权。
  成功后原文档及它的别名均已关闭。小文档会复制内联字节，大文档会转交驱动分配的缓冲区。
  借用中的子文档和正在写入子项的父文档不能转交。批次已满或已关闭时，原文档仍归调用者。
- 空批次不能提交。写入成功或返回失败的 `Reply` 后，批次都保留原内容。
  将写入错误交给调用者处理，批量写入可能已部分生效。重试前先核对已写入的记录。
  `clear()` 释放已保存的文档并复用容量，`close()` 释放整个批次。提交期间禁止重入和关闭。
- `collection.countMatching(filter, options)` 和 `connection.countMatching(database, collection, filter, options)`
  直接接收 BSON 查询。可用 `writeDocument` 写入 `$type` 等查询运算符，避开旧版 Extended JSON
  的类型标记歧义。过滤文档仍归调用者，计数放在返回值的 `count` 字段，出错时先检查 `ok()`。
- [数据库测试](test/insert_batch.xl)使用独立测试集合，覆盖两种提交入口、二进制类型、
  错误选项、重复主键及清空后再提交。不要在多个线程同时操作同一个批次。
  驱动内存分配器耗尽时仍遵循 libbson 的终止约定，容量限制只约束文档数量。

## 从嵌套单据生成出库标签

运行 `xl run examples/dispatch_label.xl`。[出库标签](examples/dispatch_label.xl)从订单取出货位、
目的区和装箱数量，跳过数量写成字符串的记录。输出保留数值类型，省去内部备注。无需启动数据库。

- `BsonProjection(source, maxBytes=16777216)` 保存输入文档的独立副本。构造后可修改或关闭原件。
  输入和输出各有一套独立的文档层级，默认位于根。每侧最多同时打开 99 层子文档。
- `enter(key)` 进入输入子文档，`leave()` 返回上一层。没有对应字段、字段是数组或其他类型时，
  `enter` 返回 false，读取位置不动。键名是区分大小写的字面文本。点号和括号没有特殊含义。
  重名字段取第一个。键名可以为空，不能包含零字节。
- `matches(key, kind)` 只检查当前层的字段类型。`copyField(key, name=null, kind=BSON_TYPE_EOD)`
  把字段复制到当前输出层。默认保留键名，接受任意 BSON 值类型。可指定新名字和确切的
  `BSON_TYPE_*` 常量。字段缺失或类型不符时返回 false，输出不变。数组和文档按整体复制。
- `beginDocument(key)` 和 `endDocument()` 在输出中建立子文档。
  `append(fields)` 追加一份文档的所有字段，保留顺序和重复键。输入层级不随输出改变。
- 两侧回到根以后，`snapshot()` 返回当前结果的独立副本。可继续追加和取快照。
  `close()` 可以在任一层丢弃未完成的结果，重复关闭无效。关闭后再操作会抛出 `RuntimeError`。
- 大小上限为 5 到 2147483647 字节，含 BSON 文档长度和结束字节。上限只约束输出，
  不包含源副本和工作区。超限、层级未配对或参数无效时抛出 `ValueError`，此前成功的字段仍可使用。
  仍需遵守 libbson 内存耗尽时的终止约定。
- 绑定用固定参数调用 libbson，读写上下文不保存 xlang 字符串指针。嵌套查找使用
  `bcon_extract_ctx_va`，退出已打开的子文档直接调用 `bcon_extract_ctx`。2.5.10 的
  `BCON_EXTRACT_CTX` 宏实际调用 `bcon_extract`，不能用来延续先前状态。
  数组可以整体复制，若要按位置提取数组的前缀请使用 `Document.extract`。

## 按类型提取交接单

运行 `xl run examples/handover.xl`。[交接单范例](examples/handover.xl)只取货位和第一批箱数。
一条记录把箱数写成字符串，另一条缺少货位，都不进入交接单。无需启动数据库。

- `source.extract(pattern, maxBytes=16777216)` 以 `Document` 为模板，按模板字段顺序返回一份独立文档。
  模板里的标量只指定 BSON 类型。例如整数 0 接受同为 int32 的 18，不接受 int64、浮点数或字符串。
  二进制值匹配 BSON binary 类型，保留源数据及子类型。BSON null 必须对应实际的 null 字段。
- 键名区分大小写，点号、括号都是普通字符。源中有重名键时取第一个，模板中重复列出会重复输出。
  子文档递归提取，数组按下标提取指定长度的前缀。空模板、空子文档和空数组都只提取空容器。
  未选中的字段不写入结果。缺少字段、类型不同或数组太短时返回 `null`，不会留下部分结果。
- `maxBytes` 包含 BSON 长度和末尾零字节，取值 5 到 2147483647。遇到容量不足或嵌套层数
  超过 100 层（含根）时抛出 `ValueError`。检查按模板顺序进行。已关闭的文档不能参与提取。
  长度上限只约束结果，检查输入所需的时间取决于查找次数和输入大小。
- 实现使用固定签名调用 libbson BCON，遇到以 `{}` 或 `[]` 中任一字符开头的键时改用字面查询，
  避免被解释为结构标记。没有开放任意 C 可变参数调用。

## 按设备下标导入 BSON 数组

运行 `xl run examples/scale_slots.xl`。离线[称重台范例](examples/scale_slots.xl)会拒绝缺少 1 号秤的记录，
等候完整重传，再计算三个工位合计 1,250 克。

- `Document.writeIndexedArray(key, write)` 和 `ArrayBuilder.writeIndexedArray(write)` 让回调按原始下标写入一个临时 `Document`。
  依次写入字符串键 `"0"`、`"1"` 等，不允许空洞、重复、前导零或乱序。空数组合法。
  如需自动编号可调用 `writeArray`。
- 回调返回后核对顺序，失败时抛出 `ValueError`，不占用父数组的下一个位置。
  回调抛出的异常原样返回，临时对象随即失效。回调执行期间不能修改或关闭父对象。
- 底层使用 libbson 2.5.10 的 `bson_append_array_unsafe_begin` 和 `bson_append_array_end`。
  旧版 `bson_append_array_begin` 在该 SDK 中转调前者。绑定会检查下标，只发布符合 BSON 数组约定的字段。

## 保留最后一份有效清单

[离线收货清单](examples/last_manifest.xl)先后收到两份完整数据和一条截断消息。
最后一次更新失败后，界面仍可读取上一份清单中的 17 箱货物，无需数据库服务。

- `doc.tryReplaceJson(text)` 按 libbson 的扩展 JSON 规则解析，
  `doc.tryReplaceBytes(wire)` 要求一个完整 BSON 文档并验证 UTF-8。
  读取 `result.valid` 判断是否替换成功。失败时可检查 `message` 以及驱动提供的
  `domain` 和 `code`。这两种操作不报告具体字节位置，`offset` 为 -1。
- `source.copyTo(target)` 将独立副本写入已有文档。复制给自身不会改变内容。
  三种写入都保留目标文档的原生句柄，内部字节地址可能变化。
  解析或验证失败时原内容不变，先前取得的 `Fields` 仍然读取自己的快照。
- 目标必须是未关闭的自有文档。不能覆盖回调借用的子文档或正在写入子项的父文档。
  状态错误、驱动返回的容量预留失败会抛出运行时错误。libbson 底层因耗尽内存而终止进程
  的情形不在可恢复错误范围内。

## 从扫码文本读取 64 位计数器

[计数器入库前检查](examples/scan_counter.xl)直接把十进制文本写为 BSON int64，
再从字段读回。输入 9007199254740993 不能用双精度数精确表示。范例离线运行，
无需连接数据库。

`scanAsciiInt64(text, base=10)` 返回状态、带符号的 64 位整数和已读字节数。
要读取完整字段，请同时检查状态为 `ASCII_INT_OK` 且已读字节数等于
`string.byteLen(text)`。空白和符号计入已读长度。状态含义如下。

| 状态 | 数值和位置 |
| --- | --- |
| `ASCII_INT_OK` | 读到了数字，位置指向第一个未转换字节。 |
| `ASCII_INT_NO_DIGITS` | 没有可转换数字，数值和位置均为零。 |
| `ASCII_INT_RANGE` | 数值为对应的最小值或最大值。位置停在导致溢出的那一位之前。 |

沿用当前 libbson 的规则。基数 0 自动识别十进制、前导零八进制和带 `0x`
的十六进制。显式基数可取 2 到 36。跳过空白后必须先出现符号或十进制数字，
因此基数 16 下的 `+ff` 和 `0xff` 都得到 255，`ff` 则没有匹配。非法基数、
非 ASCII 输入和内含零字节的文本会抛出 `ValueError`。

- `isSpace(code)` 按 libbson 的字符分类判断空白。不要用它切分 Unicode 文本。
- `objectIdHexDigit(code)` 将一个 ASCII 十六进制字符转换为数值。
  非法字符同样返回 0。检查完整 ObjectId 请用 `isObjectId(hex)`。
- `nextPowerOfTwo(count)` 返回能容纳指定字节数的最小二次幂，零输入返回零。
  x64 版本接受 0 到 2 的 62 次方。负数或结果会超出 int64 时抛出 `ValueError`。
  Windows x64 的 libbson 2.5.10 按 LP64 判断字长。对超过 32 位的输入，
  绑定先按 4 GiB 向上取整，再用 SDK 计算块数的二次幂。因此 4 GiB 加 1 字节
  对应的容量为 8 GiB。这里只计算大小，不分配内存。
  `isPowerOfTwo(count)` 与 SDK 一样接收 32 位无符号数，零返回 false。

## 扫码后从字节记录中取字段

[扫描批号](examples/scan_lot.xl)从扫码帧中取出字段名，查找批号 `0042`，再从
定宽价签中取出 `12.50` 和筛选表达式。价签后面的 `E2` 属于下一个字段，
不会成为价格的指数。这个范例可离线运行。

- `doc.findFieldBytes(buffer, offset=0, length=-1)` 在文档副本中查找完整键名。
  成功时返回已定位的 `Fields`，查不到返回空值。`fields.nextKeyBytes(...)`
  从下一个字段继续，可逐项处理重名字段。键中有点号时按字面值匹配。
  不区分大小写的字符串查找仍用 `doc.findField(key, true)`。
- `fields.copyUtf8()` 取得字符串字段的字节副本。长度包含内容中的零字节，
  不含末尾的 C 终止符。游标和原文档关闭后仍可使用。非字符串字段抛出
  `ValueError`。
- 文档支持 `appendDecimal128Bytes(key, data, offset=0, length=-1)` 和
  `appendRegexBytes(key, data, offset=0, length=-1, options="")`。
  在 `ArrayBuilder` 上省略第一个键名参数。数字交给驱动的 Decimal128 解析器，
  先拷贝选中范围并补终止符，避免解析器继续读后续的指数或其他内容。
  正则选项由驱动排序。失败的输入不占用数组位置。

偏移从零开始，长度以字节为单位，`-1` 代表读到末尾。选中的键、数字和正则
必须是完整 UTF-8，不允许内嵌零字节。范围外的内容可以是二进制数据。
越界、截断字符或无法解析的数字抛出 `ValueError`。无效范围不会移动游标。

## 按错误标签分流

[交接复核](examples/retry_review.xl)离线读取三份操作结果，区分需要核对提交、
重新执行事务和人工复核的记录。它只统计分类，不会重放写入。

- `Document.hasErrorLabel(label)` 调用驱动的 `mongoc_error_has_label`。
  只查顶层 `errorLabels` 容器中的字符串，区分大小写。错误消息中出现相同文字不算命中。
- `Reply.hasErrorLabel(label)` 每次从当前的 `errorDocument` 解析，不需要保持连接。
  没有错误文档时返回 false。自行写入的错误文档如果不能解析为 BSON，将抛出
  `ValueError`。查询多个标签时可自行创建一次 `Document`，用完后关闭。
- 查询标签含零字节时抛出 `ValueError`。驱动按 C 字符串比较，异常回复中标签的首个
  零字节会截断比较。驱动也会遍历文档形式的容器。应用应使用服务端产生的错误回复。
- 收到 `UnknownTransactionCommitResult` 时先核实提交结果，不要直接重复整笔业务。
  [双客户端写冲突](test/transaction_retry.xl)在真实冲突及后续事务成功后分别核对旧回复。

## 通过本机 TCP 中转 BSON 收货单

运行 [收货单中转](examples/scan_relay.xl) 时，扫码端和接收端在同一进程里用
`127.0.0.1` 的临时端口通信，无需数据库。接收端先读满 BSON 的四字节小端长度，
把单据限制在 4096 字节内，再按剩余长度循环接收，验证数量并分段回送确认消息。
预期输出为 `A17 received 18 units`。范例使用明文回环连接，不提供认证和 TLS。

- `Socket.tcp()` 创建 IPv4 套接字，`Socket.tcp(true)` 选择 IPv6。
  `bind(ip, port)` 和 `connect(ip, port, timeoutMs)` 接受数字地址，不能传主机名。
  端口为 0 时由系统分配本地端口。`localAddress()` 返回驱动格式的地址
  （如 `ipv4 127.0.0.1`）和端口。`peerName()` 可能阻塞于反查，失败返回 null。
- `listen(backlog)` 后用 `accept(timeoutMs)` 得到独立连接。连接、接受、收发的等待时间
  以毫秒计，0 表示立即尝试，-1 表示无限等待。受限等待使用单调时钟，每次调用单独计时。
- `Socket.poll(sockets, events, timeoutMs)` 按输入顺序返回事件掩码，超时返回全零。
  等待时间必须非负。输入可组合 `SOCKET_READ` 和 `SOCKET_WRITE`，输出还可能含
  `SOCKET_ERROR`、`SOCKET_HANGUP` 或 `SOCKET_INVALID`。Windows 使用 select，
  条目不能超过驱动的 FD_SETSIZE，同时就绪时驱动优先返回读事件。Linux 可以组合返回。
- `send(data, timeoutMs)` 和 `sendv(chunks, timeoutMs)` 返回实际写入的字节数，
  可能短写。空数据返回 0。`recv(capacity, timeoutMs, flags)` 只接收一次，
  容量必须为正，TCP 上返回空数据表示对端结束发送。单次最多 64 MiB，分段数为 1 到 1024。
  驱动返回失败时抛出 RuntimeError，`errorCode()` 读取驱动保存的原始错误码，
  仅在相关调用失败后参考。失败时不能假定对端没有收到部分数据。
- `setNoDelay(enabled)` 控制 TCP_NODELAY。`Socket.open(domain, socketType, protocol)`、
  `setOption(level, name, value)` 及接收标志使用平台原生常量，选项值使用本机字节布局。
  地址封装仅覆盖 IPv4 和 IPv6。`checkClosed()` 在本地关闭后返回 true，其他时候调用
  驱动探测对端状态。`close()` 可重复调用。不要跨线程并发操作同一套接字或在轮询中关闭它。

## 在创建客户端和连接池时要求 TLS

[发运配置](examples/secure_dispatch.xl)用同一个 `Uri` 配置客户端和最多四个工作连接，
将借用等待时间设为 750 毫秒。范例只构造配置，未向实际数据库发出请求。

- 将 `TlsOptions()` 作为 `tls` 参数传给 `settings.connect`、`settings.pool`
  或接受 `Uri` 的 `Connection`、`Pool` 构造函数。省略该参数时仍按原 URI 工作。
  新客户端或连接池取得独立快照。之后修改选项对象、关闭 URI 或释放 API 设置不影响快照。
- `client.usesTls()` 读取驱动的客户端配置，也适用于借出的客户端。它不能证明已经建立连接，
  也不能验证服务器身份。首次借出后无法替换连接池的 TLS 配置。
- 显式关闭 TLS、允许无效证书或主机名、关闭吊销检查、使用本地域套接字，或已经在 URI
  中指定证书文件时，新的配置入口会抛出 `ValueError`。已有 TLS 文件设置的 URI
  可以继续使用原来的 `connect()`、`pool()`。
- `TlsOptions.supportsFiles()` 反映当前 SDK 是否支持为单个上下文设置文件。
  Windows Schannel 使用系统信任配置，不接受这些文件选项。Linux OpenSSL 可传入
  `caFile`、`caDirectory`、`revocations`，分别指向 CA 文件、按证书哈希组织的 CA 目录、
  PEM 格式的证书吊销列表。非空路径必须绝对且可读。只预检文件类型和访问权限。
  驱动设置函数没有成功返回值，证书内容错误仍可能在建立连接时才报告。
  在所有相关连接释放前应保持这些文件可用。

## 先握手，再发运单

[发运网关](examples/dispatch_gate.xl)演示在直连套接字上启动客户端 TLS。范例的本机网关只返回
明文维护通知，不能完成握手。程序保留 D-17 运单，关闭连接，不向网关发送运单内容。
示例把握手失败和写入不完整都视为待核实。实际业务中写入可能只完成一部分，重试前应先核查接收方的状态。

- 对已连接的套接字调用 `intoStream()`，再用 `startTls(hostname)` 取得握手对象。
  参数是用于证书校验的 ASCII DNS 名称，不含端口、尾点和路径，最多 253 字节，
  每段 1 到 63 字节。使用驱动的默认证书配置。握手不负责解析域名。
- 不接受有预读缓冲的流和已经建立 TLS 的流。参数错误、握手对象分配失败或驱动拒绝创建时，
  原流仍由调用方负责关闭。创建握手对象后，原流及其别名立即失效。
- `finish(timeoutMs)` 执行阻塞握手。完成后返回可读写的 `SocketStream`，
  `isTls()` 返回 true。交接只能成功一次。握手失败后整个连接关闭，不能回退到明文。
- 事件循环可调用 `step(timeoutMs)`。返回 0 表示已完成，调用 `finish(0)` 接收结果。
  返回非零值时，驱动要求等待读、写或两者之一。调用 `wait(timeoutMs)` 等待对应事件，
  返回与 `Socket.poll` 相同的掩码。轮询超时返回 0，仍可继续等待。遇到连接错误应关闭握手。
- 握手每次调用的超时范围为 0 到 2147483 毫秒。轮询接受 0 到 2147483647 毫秒。
  分步模式的调用方需要自行控制总时长。未完成的握手也可以直接 `close()`。
  关闭带 TLS 的流时由驱动销毁完整的流链。轮询只观察套接字，不能反映已经解密的缓冲数据。

## 套接字流与预读

[分批接收称重记录](examples/batch_relay.xl)在本机临时端口上发送两个包裹的记录。
每条记录包含三字节站点号和两字节大端重量。接收端启用 256 字节的预读缓冲，
每次按两个字段读满一条记录，输出 `A17 2 parcels 550 grams`。不需要数据库服务。

- 在已连接的 TCP 套接字上调用 `intoStream()` 得到直接流，传入正数（最多 64 MiB）
  则增加一层预读缓冲。调用成功后原套接字及其别名均已失效，流独占连接。
  容量检查失败不会转交所有权。`close()` 可以重复调用，销毁流也会关闭连接。
- `writev(chunks, timeoutMs)` 返回实际发送的字节数。分段数为 1 到 1024，
  总量最多 64 MiB。`flush()` 调用驱动的流刷新操作，不保证对端应用已经收到消息。
- `readv(lengths, minimum, timeoutMs)` 按段返回数据副本，保留零长段。
  直接流可在读到至少 minimum 字节后返回，最后一段可能不满，后续段可为空。
  预读流遵循驱动 2.5.10 的行为，会尝试读满所有段，忽略较小的 minimum。
  超时单位和单次传输上限与套接字相同。传入 0 作为 minimum 时，
  直接流遇到超时或连接结束都可能返回空数据，请同时查看驱动状态。
- `SocketStream.poll(streams, events, timeoutMs)` 沿用套接字的事件掩码。
  轮询和 `checkClosed()` 探测底层连接，看不到预读缓冲中已收到的数据。
  `setNoDelay()` 和 `setOption()` 作用于底层连接。
- 操作失败后可立即读取 `errorCode()`、`timedOut()` 和 `shouldRetry()`。
  直接流在未达到 minimum 就失败时可能已经消耗部分输入。不要盲目重放整条消息。
  处理有边界的记录时，应在帧传输失败后丢弃该连接。此接口不启用 TLS。

## 分段读写本地 BSON 文件

运行 `xl run examples/merge_scans.xl`，把两个扫码点的 BSON 记录依次保存到一个新文件，
按各自的字节数读回并核对货号，输出 `A17 2 scans 18 units`。范例使用临时目录，无需数据库。

- `FileStream.createNew(path)` 以二进制模式独占创建。已存在的文件保持原样。
  `writev(chunks)` 接受多个 bytes，成功时返回总字节数。`flush()` 调用驱动刷盘。
  写入或刷盘失败时流会关闭，文件可能已写入一部分，请丢弃该输出。不能按原数据重试追加。
- `FileStream.openRead(path)` 打开普通文件。`readv(lengths)` 执行一次分段读取，
  为每个请求返回一份独立的 bytes。短读只保留实际读到的字节，后续段为空。
  需要完整记录时逐段核对长度。零长度段不会消耗输入。
- 每次传 1 到 1024 段，合计最多 64 MiB。传输期间会分配临时副本。
  `size()` 查询当前文件长度。`close()` 可以重复调用，首次关闭失败会抛出异常。
  参数校验失败时可以修正后继续使用。底层读写错误会关闭流。文件操作是同步的。
- Windows 从 UTF-8 路径转换到宽字符，非 ASCII 文件名使用与驱动匹配的 CRT 描述符。
  文件句柄归流所有。接口不暴露描述符，不支持任意设备、套接字和并发访问同一个流。

## 分块写入二进制字段

运行 `xl run examples/label_scan.xl`。扫码器按行提供数据，程序在 BSON 中保存一张
4 × 3 单色标签，再读回并统计 7 个标记点。这个范例使用内存中的扫描行，无需设备或数据库。

- `Document.writeBinary(key, size, fill, subtype=0)` 和
  `ArrayBuilder.writeBinary(size, fill, subtype=0)` 接受已知字节总数和同步回调。
  在回调中用 `BinarySink.write(bytes)` 顺序写入，`remaining()` 查询还需多少字节。
- 回调期间不能修改或关闭父对象。回调返回时必须恰好填满，零字节字段也会调用一次回调。
  写入越界、没有填满或回调抛错都不会发布字段，数组下标保持不变。
  即使在回调内捕获越界异常，本次写入仍会失败。离开回调后不能使用保留的输出对象。
- libbson 为临时字段分配连续空间。完整写入后再复制到目标，避免构建拼接后的 xlang
  字节串。峰值内存需要容纳临时字段和目标。请先根据输入来源限制大小。

## 嵌套写入装箱明细

运行 `xl run examples/pick_list.xl`，把两个库位的明细写进一个 BSON 数组。
范例读回序列化后的拣货单并合计件数，输出 `P24 2 bins 11 units`，无需数据库。

```xl
order.writeArray("lines", func(mongodb.ArrayBuilder lines)
    lines.writeDocument(func(mongodb.Document row)
        row.appendString("bin", "A17")
        row.appendInt32("count", 7)
    end)
end)
```

- `Document.appendFields(write)` 在同一层成组追加字段。回调接收一个空的临时文档。
  返回 `true` 时按写入顺序追加，返回 `false` 时丢弃整组并返回 `false`。回调抛错时保留原文档并传回异常。
  语义与 `concat` 一致，重复字段名不会覆盖旧值。业务需要唯一字段名时，在调用前检查。
  回调期间不要读写、关闭父文档或转移临时文档的缓冲区。回调结束后只可使用 `copy()` 等独立副本。
  这是本地 BSON 操作，不会向服务器发送写入。见[冷链复检](examples/inspection_fields.xl)。
- `Document.writeDocument(key, writer)` 和 `writeArray(key, writer)` 追加一个字段。
  `ArrayBuilder` 的同名方法省略键名，追加一个元素。调用顺序决定字段顺序，允许重复键。
- 回调里的子对象只在本次调用期间可用。要保留文档，用 `copy()` 取独立副本。
  可以提前 `close()` 结束对子对象的访问。子数组由外层结束，不能调用 `build()`。
- 回调运行时不能再读写、关闭或取走同一个父对象。对独立对象的操作不受影响。
  每层使用临时 BSON 存储，回调正常返回才提交。抛错时当前字段或数组元素不写入，
  数组索引也不前进。外层捕获错误后可以继续写其他字段。深层嵌套会有额外复制开销。

## 从订单复制装箱单

[装箱单](examples/packing_slip.xl)离线建立订单，保留货号和数量，排除成本和内部备注。
关闭原订单后，装箱单仍可读取，输出 `Pack A17 x 24`。

- `doc.copy()` 复制整个 BSON 文档。修改或关闭任一份不会影响另一份。
- `doc.copyExcluding(keys)` 按完整键名排除顶层字段，区分大小写。同名字段全部排除。
  其余字段保留原有顺序和类型，重复键不会合并。空列表等效于完整复制。
- `"box.id"` 只匹配包含点号的键，不会移除嵌套文档里的 `id`。键名包含零字节会抛出
  `ValueError`，输入文档保持原样。需要固定的输出字段时可以用 `appendField` 显式构建。

## 按字节预览货架标签

[货架预览](examples/shelf_preview.xl)把扫描结果按显示设备的字节预算截取，再为 JSON
转义。标签开头是 `B仓📦`，7 字节只够放下前两个字符，8 字节可保留整个包裹符号。
预算按转义前的 UTF-8 字节数计算。范例无需连接数据库。

- `utf8Valid(input, allowNull=false)` 使用 libbson 的规则校验字节串。默认拒绝内嵌
  空字符。允许空字符时，锁定版本还接受双字节编码 `C0 80`。
- `utf8At(input, offset=0)` 返回当前码点和下一字符的字节偏移。它只检查当前字符。
  偏移越界、指向续字节或遇到截断字符时抛出 `ValueError`。按完整字符截断仍可能拆开
  组合字符或多个码点构成的表情。
- `utf8FromCodePoint(code)` 编码单个 Unicode 标量并返回独立的字节串。代理区码点和
  超出范围的值会触发 `ValueError`。码点零编码为一个零字节。
- `escapeUtf8ForJson(input)` 接受字节串，返回 JSON 字符串引号之内的内容。它校验
  输入，并在复制结果后释放驱动分配的缓冲区。使用 `Document.appendString` 时直接
  传原始字符串，避免重复转义。

## 计算交接延误

[包裹交接](examples/handoff_delay.xl)把排班系统给出的 Unix 秒和扫码器返回的秒、微秒
保存为 BSON 日期，经二进制往返后计算出 B-17 延误 2375 毫秒。示例无需数据库。

- `Document.appendUnixSeconds(key, seconds)` 写入整秒。`appendTimeval(key, seconds, micros)`
  接受常规的 0 到 999999 微秒并截去不足一毫秒的部分。数组用 `ArrayBuilder` 的同名方法，
  去掉键名。两类对象均有 `appendNowUtc`，使用驱动的当前 UTC 时间，精度为秒。
- `Fields.asDateTime()` 保留有符号 64 位毫秒。`asUnixSeconds()` 向零截断。
  `asTimeval()` 按 libbson 的除法和余数规则拆分。例如纪元前 1 毫秒得到
  `(0, -1000)`。写回时允许秒数不大于零且微秒在 -999999 到 -1 之间。
  `BSON_TYPE_TIMESTAMP` 是独立的逻辑时钟类型，读取它请使用 `asTimestamp()`。
- 2.5.10 在 Windows 通过 32 位 `long` 传递 `timeval.tv_sec`。显式日期超出其范围或
  写回负微秒时，绑定直接使用毫秒，避免秒数回绕和微秒的无符号除法。超过 BSON 毫秒范围
  会抛出 `ValueError`，文档内容和数组下标保持不变。`appendNowUtc` 沿用当前 SDK 的系统时间
  转换限制，Windows 上处理 2038 年以后的日期请传显式值。

## 观察驱动重试等待

[重试预算](examples/retry_budget.xl)用临时本机监听套接字模拟一个接受连接但不回复握手的端点。驱动会在下一次扫描前等待。范例捕获选服失败，检查等待计数，再决定是否延后发货。无需启动数据库。

```xlang
client.watchDriverWaits()
try
    client.selectServer()
catch RuntimeError
    auto stats = client.driverWaits(true)
    println(stats.calls, stats.requestedUs, stats.elapsedUs)
finally
    client.watchDriverWaits(false)
end
```

只有独立客户端可安装观察器。用 `watchDriverWaits(false)` 恢复驱动默认休眠，不清除已收集的数据。反复启用或停用不会改变计数。`driverWaits()` 取得独立快照，`driverWaits(true)` 先取快照再清零，保留启用状态。读写同一客户端时应串行操作。

| DriverWaitStats 字段 | 含义 |
| --- | --- |
| `enabled`、`calls` | 当前启用状态和已完成的驱动休眠次数 |
| `requestedUs`、`elapsedUs`、`longestUs` | 请求总时长、单调时钟测得的总时长、最长一次实测时长，单位为微秒 |
| `lastRequestedUs`、`lastElapsedUs` | 最近一次请求和实测时长，单位为微秒 |
| `lastStartUnixUs` | 最近一次开始休眠时的 Unix 时间戳，单位为微秒。无记录为 0，读取时钟失败为 -1 |

计数和累计时长达到 64 位有符号整数上限后保持上限。观察器调用驱动原有休眠函数，进程调度会影响实测时长。指标只覆盖通过该钩子发起的等待，不包括 DNS、套接字收发或整条命令的耗时。锁定驱动还会向同一拓扑的 OIDC 缓存传递此钩子，启用相关功能时不能仅凭计数判断执行了几次选服。连接池借出的客户端、会话和已关闭的连接会拒绝设置和读取。

## 给发货检查和队列读取设置不同的网络超时

[发货前检查](examples/dispatch_probe.xl)先用 10 秒套接字超时执行 `ping`，再把超时调到 30 秒，
查找至多一条可发货记录。两项均成功说明服务可达、账号可读该集合。队列可以为空。

`Connection.setSocketTimeoutMs(milliseconds)` 接受 0 到 2147483647 之间的整数，原样交给驱动。
这里调节后续套接字读写的等待时间。服务器选择、建立连接和查询的服务端执行时限仍由各自的选项控制。
需要恢复原配置时请填原值。零会直接传给驱动，不能用来恢复原值。

修改须通过独立连接或从池中取出的连接。数据库、游标和会话与它共享底层客户端，后续操作也会受到影响。
通过会话设置会抛出 `RuntimeError`。越界值抛出 `ValueError`。关闭已借出的连接后，仍存活的子对象
会推迟归还。最后一个引用释放时，驱动在归还客户端的过程中恢复连接地址里的套接字超时。

## 按操作类型执行客户端命令

[探测选定的读取服务器](examples/server_probe.xl)从 `XLANG_MONGODB_URI` 创建连接，用
`selectServer()` 选出一个可读节点，再调用 `simpleCommandAt` 向该节点发送 `ping`。
运行 `xl run examples/server_probe.xl` 只检查所选节点能否响应，不会写入数据库，也不输出连接地址。

| Connection 方法 | 适用情况 |
| --- | --- |
| `command(database, document, options, policy)` | 保留驱动通用命令语义，不自动套用读写命令的默认关注级别。 |
| `readCommand(database, document, options, policy)` | 读命令，例如 `find`。可按次指定读偏好。 |
| `writeCommand(database, document, options)` | 写命令，例如 `insert`。 |
| `readWriteCommand(database, document, options)` | 读写命令，例如 `findAndModify`。 |
| `simpleCommand(database, document, policy)` | 无附加选项的单条命令。 |
| `simpleCommandAt(serverId, database, document, policy)` | 指定当前客户端的服务器 ID。有效范围为 1 至 4294967295，拓扑变化后需重新选取。 |

命令和选项均为 Extended JSON 字符串。选项默认 `{}`，`policy` 默认为 `null`，
传入 `ClientPolicy` 时只借用其中的读偏好。带选项的命令会附加当前会话。
两种简单命令无法携带会话，在会话连接上会返回失败的 `Reply`。
先检查 `reply.ok()`，再读取 `document` 或 `errorMessage` 和可选的 `errorDocument`。
空数据库名、内嵌 NUL 和越界的服务器 ID 会抛出 `ValueError`。
重复使用或关闭连接不会改变已返回的结果。

## 按来源筛选进程日志

[称重预警](examples/scale_alerts.xl) 可以离线执行。秤和打印机共用驱动日志，
只转发秤的警告，输出 `Scale warning A17 load 95%`。

1. 在启动连接池和其他驱动工作线程之前调用 `classicLogs(capacity=256, maxBytes=4194304)`。
   它返回一个 `Monitor`。驱动在整个进程只提供一个经典日志处理器，重复订阅抛出
   `RuntimeError`。首次订阅会替换原生处理器，SDK 无法取回原处理器。
   只在应用独占这个处理器时使用，之后也不要在别处调用原生的 `mongoc_log_set_handler`。
2. `writeClassicLog(level, domain, message)` 按字面量写入消息，保留百分号，拒绝内嵌 NUL。
   级别从 0 到 6 依次为 `CLASSIC_ERROR`、`CLASSIC_CRITICAL`、`CLASSIC_WARNING`、
   `CLASSIC_MESSAGE`、`CLASSIC_INFO`、`CLASSIC_DEBUG`、`CLASSIC_TRACE`。
   `classicLogLevelName` 对未知编号返回 `UNKNOWN`。它们与下节的结构化日志编号不同。
   只能在没有并发日志操作时调用 `setClassicTrace(bool)`，返回实际启用状态。
   未编入跟踪支持的驱动始终返回 `false`。跟踪内容可能包括通信数据，请勿公开。
3. 驱动线程仅复制事件。用 `next()` 或 `drain()` 读取 `kind="classicLog"`、
   `level`、`domain`、`message`。队列满、字节超限或文本不是有效 UTF-8 时计入
   `dropped()`，保留先到的事件。处理函数中新写入的日志留给下一批。
4. `stopClassicLogs()` 停止接收并保留尚未读取的事件。重复停止或对其他类型的监视器调用会返回
   `false`。`close()` 还会丢弃未读事件。关闭旧订阅不会影响新订阅。没有订阅时，
   分发器把日志交回 SDK 的默认处理器，可能输出到控制台。只在一个线程中读写和关闭同一监视器。

## 只记录需要的驱动日志

[命令日志范例](examples/command_logs.xl) 使用测试服务，发送一次 `ping` 后输出
`2 command events, 0 dropped`。它只统计事件数，不打印请求或回复内容。

1. 创建 `LogOptions()` 后，使用 `setAllLevels(LOG_LEVEL_EMERGENCY)` 降低各组件的日志量，
   再为 `LOG_COMPONENT_COMMAND` 设 `setMaxLevel` 到 `LOG_LEVEL_DEBUG`。
   同样可以选择拓扑、服务器选择和连接组件。`parseLogLevel` 和 `parseLogComponent`
   不区分大小写，未知名称返回 -1。`logLevelName` 和 `logComponentName` 对未知编号返回空串。
   级别 `off` 在锁定的驱动中是 `Emergency` 的别名。
2. `connection.logs(options)` 或 `pool.logs(options)` 返回独立的 `Monitor`。
   驱动复制设置后可以关闭或修改原选项。选项创建时会读取驱动环境变量，
   `setLevelsFromEnvironment()` 和 `setLengthFromEnvironment()` 可以重新读取。
   它们返回驱动的布尔结果，未设置变量也可能返回 `false`，已生效的单项不会自动回滚。
3. 使用 `next()` 或 `drain()` 取得 `level`、`component` 和 `message`。
   `documents=true` 会附加 `fields` 文档，可能含请求、响应和连接信息，避免将它们写入公开日志。
   `setMaxDocumentLength()` 只限制驱动生成的文档文本。队列默认最多 256 条、4 MiB，
   超出 `capacity` 或 `maxBytes` 的新记录会累加到 `dropped()`。
4. 命令监视和日志分别安装，互不替换。独立客户端可重新安装日志或调用 `disableLogs()`。
   池只能在第一次借出前安装一次。关闭读端可丢弃队列，驱动端释放后 `attached()` 为假，
   仍可读完已经入队的快照。后台线程只复制 BSON，业务回调在调用 `drain()` 的线程执行。

## 比较条码和合并不同宽度的整数

[合并扫码结果](examples/scan_labels.xl)离线比较含零字节的条码，接受 int32 和 int64 两种数量。两次扫码合计 15 件，第三次的二进制子类型不符，交给人工复核。

- `Fields.binaryEqual(other)` 同时比较二进制子类型、长度和内容，忽略键名。任一字段不是二进制时返回 `false`。游标未定位、已耗尽或已关闭时抛出 `RuntimeError`。
- `Document.compare(other)` 比较编码后的元素字节，忽略开头的四字节文档长度。只用结果的正负或零判断顺序。这个顺序受字段排列、数值类型和小端编码影响，不适用于数值大小比较或模拟服务器排序。
- `asBool`、`asInt64` 和 `asDouble` 仍严格要求字段类型匹配。`coerceInt64()`、`coerceDouble()` 按 libbson 规则接受布尔、int32、int64 和 double，其他类型返回零，包括 Decimal128 和数字文本。转整数时向零截断，非有限值或越界会抛出 `ValueError`。大整数转 double 可能损失精度。
- `coerceBool()` 对数值零、空值、未定义值和布尔假返回 `false`。空字符串也会返回 `true`。如需区分类型，请先读 `kind()`。

## 按录入顺序核对箱内数量

[检查装箱单](examples/inspect_carton.xl)离线处理重复货号。两条 A-17 共 7 件，
遇到 B-48 的负数就停止，输出 `Review B-48` 和 `Units before review 7`。

- [打包订单](examples/pack_orders.xl) 用 `ArrayBuilder` 收集三件包裹的明细，再从发货单读回数量并汇总。这个范例可离线运行。
- `ArrayBuilder` 从索引 0 开始追加值。整数、浮点数、字符串、二进制、日期、时间戳、Decimal128、ObjectId、正则表达式、文档和数组都有对应的方法。用 `appendField(field)` 复制当前字段的值，忽略原来的键名。
- `builder.build()` 返回独立的 `Document`，其键为连续的十进制索引。用 `doc.appendArray("lines", result)` 把结果嵌入父文档，或用 `result.toJsonWithOptions(arrayRoot=true)` 输出 JSON 数组。构建器随即从 0 开始下一批。调用 `close()` 后不能再追加或构建。
- `appendDocument` 和 `appendArray` 都复制内容，输入可立即关闭。后者会拒绝缺号、重复或乱序的索引。无效的 Decimal128、含零字节的正则表达式和超出一个字节的二进制子类型不会占用索引。
- `Document.visit(visitor)` 同步遍历一份独立快照的顶层字段。回调收到一个 `Fields`，
  返回 `true` 立即停止，返回 `false` 继续。`visit` 本身只在主动停止时返回 `true`。
  空文档返回 `false`。回调抛出的异常会传给调用方。
- 每个字段在上游 `visit_after` 阶段交给回调。重复键和字段顺序原样保留。
  读取嵌套数组或文档时调用 `children()`，需要编辑、移动或长期保存时调用 `fork()`。
  这两种操作都返回自有游标，使用后关闭。`snapshot()` 可复制整个当前文档。
- 回调收到的游标只在本次调用期间有效。可以提前关闭，不能移动或覆写。
  允许嵌套调用 `visit`，也可以在回调中修改或关闭源文档，外层仍按原快照继续访问。
  libbson 报告的访问错误会触发 `RuntimeError`。检查整份外部数据仍应先调用 `validateBson`。

## 离线按 ObjectId 筛选导入记录

[时间窗口范例](examples/import_window.xl)检查五条记录，保留生成时间落在起始秒至结束秒之前的两条，另有一条格式错误。无需连接数据库。ObjectId 的前四字节按大端记录秒数，客户端可以指定其值。这个时间不能证明实际入库时间，不能据此推断同一秒内不同客户端的事件顺序。

- `ObjectId()` 借用 libbson 的默认上下文生成值。`ObjectIdGenerator(flags)` 拥有独立上下文，可组合锁定 SDK 的 `BSON_CONTEXT_*` 标志。旧版兼容标志仍按 SDK 处理。调用 `next()` 生成，关闭生成器后已生成的值仍有效。
- `isObjectId(text)` 检查完整的 24 位十六进制字符串。`ObjectId(text)` 接受大小写，`ObjectId(data)` 接受 12 个原始字节。`toHex()` 输出小写，`toBytes()`、`copy()` 都产生独立副本。`unixSeconds()` 用 64 位整数返回秒数，`compare()` 返回比较结果的符号，`equals()` 比较整个值，`hash()` 返回 libbson 的 32 位哈希值。
- `Document.appendId`、`Fields.asId` 和 `Fields.overwriteId` 直接传递对象。原有的 `appendObjectId`、`asObjectId` 与 `overwriteObjectId` 继续使用字符串。覆盖只修改当前字段快照。关闭生成器、字段视图和文档不会释放其他对象持有的副本。

## 配置连接地址

[仓储连接配置](examples/warehouse_uri.xl)可以离线运行。它创建本机配置，设置数据库、应用名和读超时，再复制一份给日报任务使用，输出 `warehouse stock-check 1500`。不会连接服务器。

- 用 `Uri()` 取得驱动默认配置，或使用 `Uri(text)`、`Uri(host, port)`。单主机形式的端口范围为 1 至 65535。完整字符串解析失败时，异常保留驱动错误域和编号，避免把输入中的敏感信息写进错误文本。使用连接字符串中的特殊字符时按 URI 规则转义，`Uri.unescape` 只解码一个已经分离的字段。
- `hosts()` 按驱动顺序复制主机名、地址、端口和地址族。使用 SRV 时，解析阶段可读取 `srvHostname()` 和 `srvServiceName()`，主机列表可能仍为空。离线用例不执行 DNS 查询。
- `hasOption` 区分未配置和已配置。用 `Uri.isInt32Option`、`isInt64Option`、`isBoolOption`、`isTextOption` 查询类型。读取选项时沿用驱动的缺省值语义，例如部分数值选项的零值会触发回退。`optionalText(key)` 未找到时返回 `null`。设置函数返回布尔值，调用者需检查驱动是否接受。50 个 `MONGOC_URI_*` 选项名和默认端口取自锁定头文件。
- `copy()` 创建独立配置。`policy()` 返回可单独修改的策略副本，调用 `applyPolicy` 后生效。`options()`、`credentials()`、`compressors()` 和可空的 `mechanismProperties()` 返回独立 BSON 文档，用完后关闭。不要记录可能包含敏感信息的原始地址、密码或认证文档。
- `originalString()` 仅返回驱动保留的原始输入。修改配置后直接调用 `settings.connect(api)` 或 `settings.pool(api)`，也可省略 Stable API 参数。配置改动只影响之后创建的对象。客户端与池创建后即可关闭配置。详见[单连接池借还和策略恢复](test/uri_clients.xl)，需通过 `XLANG_MONGODB_URI` 提供测试实例。

## 为整个进程登记驱动信息

[扫码站启动检查](examples/scanner_startup.xl)先为进程登记扫码 SDK 名称和版本，
再用 `DriverOptions` 为西侧站点命名，通过一次只读的 `ping` 确认服务可用。
设置 `XLANG_MONGODB_URI` 指向测试实例，在新进程内运行范例。

`mongodb.appendHandshakeData(name="", version="", platform="")` 调用
`mongoc_handshake_data_append`。在启动任何服务监控之前调用一次，建议放在创建
第一个客户端或连接池之前。返回 `true` 表示驱动已经接受并冻结全局信息。
后续的直接连接和连接池都会使用它。关闭连接不会解除冻结，同进程再次设置或
开始监控后再设置返回 `false`。仅需区分单个连接或池时使用下节的 `DriverOptions`。

空字符串表示省略该字段，三个字段全省略也会冻结设置。内嵌 NUL 会在调用驱动前
抛出 `ValueError`。驱动复制字符串，可能按字节截断或省略较长的元数据。
建议使用简短的 ASCII 标识。握手会把这些信息发给服务端，请勿填入凭据或业务数据。
`test/process_handshake.xl` 使用测试库的 `$currentOp` 投影核对服务端收到的驱动名和版本。

## 识别应用和区分服务器错误

[扫码终端健康检查](examples/scanner_health.xl) 读取 `XLANG_MONGODB_URI`，在 URI 没有应用名时
指定 `warehouse-scanner`，再给驱动元数据加上组件名和版本。运行
`xl run examples/scanner_health.xl`，成功后输出 `Scanner pool ready`。
应用名和组件信息会出现在握手中，只填写可以公开的部署信息。

- 创建 `DriverOptions(applicationName="", errorApi=0)`。空应用名沿用 URI 配置。
  应用名最多 128 个 UTF-8 字节，不能包含 NUL。不要同时在 URI 和选项中设置应用名。
- 调用 `options.appendMetadata(name, version="", platform="")` 添加驱动层信息。
  名称不能为空。三项不能含 NUL 或分隔符 ` / `。版本、平台留空时省略。
  驱动在构造连接或池时去重并检查握手空间。锁定版 2.5.10 按字节截短超长字段，
  整段驱动名最多 64 字节，版本最多 32 字节，包含已有内容和分隔符。建议使用简短的 ASCII 标识。
  截短后若没有空间再追加一层，驱动会拒绝。设置失败会关闭新对象并抛出 `ValueError`。
- 将选项作为命名参数 `driver=options` 传给 `connect`、`Connection`、`Pool`
  或 `Uri.connect`、`Uri.pool`。构造顺序为错误 API、应用名、元数据，均在首次使用前完成。
  可复用选项创建多个对象。后续添加的元数据仅用于新建对象。
  池中借出的连接和会话继承父对象设置。
- 错误 API 的默认值 0 沿用驱动默认行为。选择 `ERROR_API_LEGACY` 或 `ERROR_API_V2`
  可切换服务端错误分类。例如未知命令的错误码都是 59，旧版返回
  `ERROR_QUERY`，新版返回 `ERROR_SERVER`。这项设置与 `ServerApi` 选择的命令版本相互独立。

## Stable API 与运行库版本

[服务健康检查](examples/stable_health.xl)读取环境变量 `XLANG_MONGODB_URI`，在支持 Stable API v1 的实例上发出严格模式的 `ping`。使用本仓库锁定的驱动时，成功输出为 `Stable API v1 ready 2.5.10 2.5.10`。该命令不写入数据。

- 创建 `ServerApi("1")`，按需调用 `setStrict(true)` 限制使用的命令及选项，调用 `setDeprecationErrors(true)` 要求服务端拒绝已弃用的用法。两个开关独立，`strict()` 和 `deprecationErrors()` 返回空值表示尚未设置，显式 `false` 会发送给服务器。重新创建配置可恢复未设置状态。驱动不支持的版本字符串会抛出 `ValueError`。
- `withDefaults(defaults)` 生成新的配置，只有当前未设置的选项才会继承默认值。显式的 `false` 会保留。两份配置的 API 版本必须相同。
- `withStrict(value)` 和 `withDeprecationErrors(value)` 各自生成一份副本，仅替换指定开关。传入 `null` 会移除该字段，传入 `false` 会要求驱动在命令中明确发送关闭值。原配置保持不变，可以单独关闭。调用前应确保所有输入仍处于打开状态。
- [导入任务配置](examples/api_profile.xl)让夜间导入任务关闭严格模式，继承团队的弃用检查。交互预览使用相同的严格模式，但移除弃用检查字段。可以离线运行。
- 传给 `connect(uri, api)` 或 `Pool(uri, api)`，驱动在第一次使用客户端之前复制选项。之后修改或关闭原配置不会改变现有连接。会话和借出的连接沿用父客户端或连接池配置，不能再传入一份。参见[命令事件验证](test/api_commands.xl)和[独立配置副本](test/server_api.xl)。
- `driverVersion()` 和 `bsonVersion()` 返回本地加载的 libmongoc 和 libbson 版本字符串。对应的 `driverVersionParts()` 和 `bsonVersionParts()` 返回主、次、修订版本。可调用 `checkDriverVersion(2, 5, 10)` 和 `checkBsonVersion(2, 5, 10)` 检查最低要求。服务端对 Stable API 的支持以实际命令结果为准。

## 为客户端提供已连接的套接字流

运行 [预留装车通道](examples/shipment_channel.xl) 可看到 `1 shipment queued for a reserved channel`。
范例模拟暂时没有可用通道的发货台。它在首次选服时明确拒绝连接，保留待处理的货单。
[本机副本集用例](test/stream_initiator.xl) 展示如何在进入回调前建立一条连接并交给驱动。

- `SocketStream.withInitiator(client, factory, work)` 只接受独立、单线程、未启用 TLS 的客户端。
  同步执行 `work(client)`，返回或抛错后恢复驱动默认的建连方式。驱动可以复用已建立的连接。
  每次新建连接都会请求一个流，也可能完全不调用工厂。需要强制指定路径时请使用全新客户端，
  在同一作用域中完成工作后关闭它。这个接口不适合作为长期的连接访问控制策略。
- 工厂接收目标 `UriHost` 副本和 `connectTimeoutMS` 毫秒值。请按目标准备连接并尽快返回，
  不要在工厂内重入该客户端或操作其会话、游标等派生对象。返回 `null` 会让驱动报告连接失败，
  可以从命令返回的 `Reply` 查看服务器选择错误。工厂抛出的异常会中止此次回调。
- 工厂返回一个新的 `SocketStream` 后，驱动接管该流。原对象及其别名都不能再次读写或移交。
  关闭旧别名不会关闭驱动接管的连接。请勿复用已关闭的流。工作期间无法关闭、重置该客户端或
  为它嵌套安装另一套工厂。驱动会生成经典调试日志，范例用 `classicLogs()` 单独接收这些日志。

## 子进程清理继承的客户端

如果宿主在创建独立客户端后执行了 `fork()`，在子进程清理旧资源之前调用
`client.resetAfterFork()`。成功时返回 `true`。驱动清空继承的会话登记和缓存，
后续释放旧游标和会话时不会在服务器上终止父进程仍在使用的游标和会话。

- 只对独立、单线程客户端调用。在连接池借出的客户端、会话或同一客户端的
  `withTransaction` 回调或 `withInitiator` 工作函数中调用会返回 `false`，不会触发重置。关闭后调用会抛出异常。
- 原有会话的 `isOpen()` 变为 `false`，会话派生的数据库、集合和批处理也停止接受操作。
  释放时仍要对它们调用 `close()`。普通客户端的数据库和集合不依赖旧会话。
- 继承的游标调用 `next()` 或 `readInto()` 返回失败的 `Reply`，不得再克隆或续读。
  已经复制出的文档仍然有效。新操作请创建新会话和新游标。
- 这个方法不创建子进程，不代替关闭资源，也不能用于修复断开的网络连接。
  [按已保存的订单打印标签](examples/worker_snapshot.xl)使用自包含的 `firstBatch`，
  离线演练子进程的处理顺序。运行 `xl run worker_snapshot.xl` 会输出
  `11 labels from saved order batch`，不实际执行进程分叉。

## 分页读取与游标

[出货单分页](examples/shipment_page.xl) 将命令回复的首批数据读入可复用的 BSON 文档。设置 `XLANG_MONGODB_URI` 后运行，预期输出含 `A-12 and B-34`。示例使用游标编号 0，只消费本地首批数据。

- `db.find(...)` 返回的游标在第一次读取时执行查询。此前可调用 `setLimit`，0 表示无限制，负值表示单批，最小有符号 64 位整数会被拒绝。`setBatchSize` 设置请求的批量大小，`setMaxAwaitTimeMs` 用于支持等待的游标。用 `limit()`、`batchSize()`、`maxAwaitTimeMs()` 查看配置。
- `more()` 表示游标可能还有数据。每次仍需检查 `next()` 的错误和空文档，或检查 `readInto()` 的错误和计数。`current()` 复制当前位置的扩展 JSON，保留副本不会阻止游标前进。`error()` 可再次读取错误码及错误文档。变更流也支持 `error()`，普通游标专用方法会拒绝变更流。
- `clone()` 复制查询，第一次读取时重新执行，不能用于续读原位置。服务端及数据可能变化。`host()` 返回已选服务器的地址副本，无地址时返回空值。`serverId()` 未指定时为 0，`setServerId` 只接受一次非零编号。`hint` 和 `setHint` 是这两个方法的兼容别名，与查询的索引提示不同。参见[批次、复制与生命周期](test/cursor_settings.xl)。
- `cloneAt(serverId)` 从头执行相同查询，指定服务器编号。和 `clone()` 一样，第一次读取才发送查询。
  MongoDB C Driver 2.5.10 的普通克隆不会继承已选的服务器编号。需要在同一服务器重跑时，
  先确认 `rows.serverId()` 非零，再用 `rows.cloneAt(int(rows.serverId()))`。
  服务器编号只在同一客户端的拓扑中有效，拓扑改变后要重新选择。指定相同服务器也不能保证读到相同快照。
- `cloneAt` 在复制前按 64 位整数检查 1 到 4294967295 的范围，越界抛出 `ValueError`。
  `setHint` 和 `setServerId` 接收 `c_uint`，传入零或重复指定时返回 false。
  两个名称控制同一个编号，与 MongoDB 的索引提示 `hint` 查询选项无关。
  在 `find`、`findDocuments` 和 `fromCommandReply` 的选项中给出超过 4294967295 的
  整数 `serverId` 会抛出 `RuntimeError`，避免驱动丢弃高 32 位。该检查不改变过滤文档中的同名字段。
- [拣货查询计划](examples/pick_routes.xl)从同一条查询生成两个计划，分别设置每批 12 项和 6 项。
  范例只核对本地配置，不发送查询。真实查询与读取位置的对照见[游标设置](test/cursor_settings.xl)。
- `Cursor.fromCommandReply(db, reply, options)` 复制 `Document`，随后驱动接管副本。输入文档可立即关闭。对带有非零游标编号的真实回复，请使用原客户端、原会话和匹配的 `serverId`，仅交给一个游标消费。不要把复制命令回复或克隆游标当作并行消费同一服务端游标的方法。参见[本地回复](test/cursor_reply.xl)和[错误检查](test/cursor_errors.xl)。

## 自动重试事务

[库存调拨](examples/restock.xl) 用一次事务从仓库扣除三件货并补到货架。运行 `xl run examples/restock.xl` 前将 `XLANG_MONGODB_URI` 指向可写的测试副本集，设置 `XLANG_MONGODB_TEST_DB` 和未占用的 `XLANG_MONGODB_TEST_COLLECTION`。范例会创建临时集合，在结束时删除它。

- 对 `client.startSession()` 的结果调用 `session.withTransaction(body, options)`。`options` 可以省略。驱动在调用回调前开启事务，传入同一会话。所有需要原子性的操作都要通过这个会话或由它创建的集合执行。
- `TransactionBody` 同步返回一份 `Reply`。每一步都要检查结果，立即返回失败的那一份。绑定会将其中的错误域、错误码、消息和扩展 JSON 错误文档传回驱动。提交成功后返回提交结果。主动提交或中止后驱动不再自动提交，此时以回调返回值为准。
- 驱动遇到 `TransientTransactionError` 可重新执行整个回调，遇到 `UnknownTransactionCommitResult` 可重试提交。锁定版本的重试时间预算为 120 秒，单次提交可另设 `maxCommitTimeMs`。回调中避免发送通知、扣款或执行其他无法回滚的外部操作。参见[双客户端写冲突](test/transaction_retry.xl)。
- 回调抛出的异常会在驱动退出后传回调用方。回调执行期间不能关闭当前会话或在它上面嵌套 `withTransaction`。事务选项按调用时的值复制。参见[回滚和会话复用](test/transaction_callback.xl)。

## 会话时钟和事务选项

[结账策略](examples/checkout_policy.xl) 在离线环境构造事务模板。读取使用 snapshot 级别，写入使用 majority，提交时间预算为 1500 毫秒。这里的事务读级别与只读快照会话是两种独立设置。

- `TransactionOptions` 可通过 `setPolicy` 复制一整份 `ClientPolicy`，或分别调用 `setReadConcern`、`setWriteConcern` 和 `setReadPreferences`。原策略关闭或修改后不会影响副本。用三个 `has…` 方法判断是否显式提供了对应策略。`policy()` 返回独立副本，未指定部分以客户端常规默认值填充。
- `setMaxCommitTimeMs` 只约束提交，0 表示使用默认值。调用 `SessionOptions.setDefaultTransactionOptions` 时，锁定版本的驱动只覆盖非空策略和非零超时。希望清空所有已有默认值时请新建选项。
- `client.startSession(options)` 继承客户端策略，`session.startTransaction(transaction)` 再覆盖单次事务设置。两种调用都可以省略参数。`session.sessionOptions()` 返回配置副本，`session.transactionOptions()` 只在事务内返回有效选项副本。用 `transactionState()` 区分未开始、刚开始、执行中、已提交和已回滚。例程见[事务验证](test/transaction_options.xl)。
- 普通会话默认使用因果一致性。开启快照模式后，未显式设置的因果一致性自动关闭。不能同时显式启用两者，快照会话也不能开启事务。`snapshotTime()` 返回是否已有快照、时间戳和增量。尚未选定快照时返回 `false, 0, 0`，在普通会话上调用会抛出异常。
- `operationTime()` 返回时间戳和增量。`clusterTime()` 返回可空的独立 BSON 文档。跨会话传递时分别使用 `advanceOperationTime` 和 `advanceClusterTime`，只使用同一集群真实操作产生的时间信息。旧时间不覆盖新时间。`sessionDirty()` 和 `sessionServerId()` 用于查看服务端会话状态和固定服务器编号，0 表示未固定。

会话持有客户端，关闭父句柄后仍可结束事务。选项和时钟副本可独立保留。不要并发使用同一会话。除手动提交及回滚外，也可使用上文的自动重试事务回调。

## 原子领取任务

将 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB` 指向可写测试库，运行
[领取任务](examples/claim_job.xl)。程序创建带随机 ObjectId 后缀的集合，插入两个任务，
按优先级和编号领取并写入工位，最后删除本次创建的集合。预期 A 领取 pack，B 领取 print，C 空闲。

`Collection.findAndModify` 直接接收 BSON 查询、可选排序、更新和投影，支持删除、upsert 和返回新值。
缺少更新又未选择删除时返回失败的 `Reply`。该入口不支持会话。
`findAndModifyWithOptions` 接受可重复使用的 `FindAndModifyOptions`。
`setSort`、`setUpdate`、`setFields` 复制输入，三个读取方法以及 `extra()` 返回独立文档。
`append` 合并额外选项，拒绝直接传入 `sessionId`。会话操作只在本次调用的副本上附加会话。
设置标志可组合 `MONGOC_FIND_AND_MODIFY_*` 常量。超时以毫秒计，验证开关和超时沿用驱动语义。

成功时检查响应中的 `value`。默认返回修改前的文档，没有匹配项时可能为 BSON null。
失败时查看 `errorCode`、`errorMessage` 和可能存在的 `errorDocument`。即使客户端未收到响应，
服务器也可能已经修改了文档，请勿直接重复领取。每次只原子地修改一个文档。

## 独立的数据库和集合

设置 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB`，运行
`xl run examples/stock_audit.xl`。范例只读已有的 `inventory` 集合。
它为审计查询复制集合对象，要求从主节点读取多数确认的数据，统计
`quantity < 5` 的商品，再按库存和 SKU 展示最多十项。计数和列表是两次查询，
并发写入会改变结果。需要一致快照时请使用合适的事务。

```xl
auto db = client.database("warehouse")
auto inventory = db.collection("inventory")
auto audit = inventory.copy()
auto settings = audit.policy()
settings.setReadLevel("majority")
audit.applyPolicy(settings)
settings.close()
```

- `database` 和 `collection` 获取本地句柄，`createCollection` 会向服务器发送创建请求。
  `name()` 读取当前名称。新对象复制来源的读偏好、读关注和写关注。
  `copy()` 之后修改策略或重命名不会改动其他句柄。旧句柄继续使用旧名称。
- [数据库清单](examples/database_inventory.xl) 对 `XLANG_MONGODB_URI` 指向的服务执行两次只读查询，分别统计可见名称、数据库详情和空库数量。两次查询之间数据库可能变化。设置了 `XLANG_MONGODB_TEST_DB` 时使用固定的测试输出。
- `client.visitDatabases(visit, options="{}")` 返回 `(Reply, bool)`。
  每次把独立的 `Document` 副本交给回调。可以保留、修改或关闭它。
  回调返回 `false` 时第二个结果为 `true`，`Reply.count` 包含请求停止的这一项。
  正常读完时第二个结果为 `false`。若游标读取出错，先检查 `Reply.ok()`，
  再按需读取错误详情和已交付的条数。选项解析失败和回调异常直接抛出，游标总会关闭。
  [数据库容量检查](examples/catalog_budget.xl)在可见数据库的占用超过 64 MiB 时停止，
  不记录数据库名。这里的预算只限制访问次数，不限制服务器返回的响应大小。
- 无选项的名称列表和游标使用 SDK 的空选项指针。过滤条件和会话附加字段继续
  原样传递。旧的 `mongoc_client_find_databases` 不写错误输出，须读取游标错误。
- `client.databaseNames(options)` 复制所有名称后释放原生列表。没有匹配项时返回空数组，查询出错会抛出异常。`client.listDatabases(options)` 返回可逐项读取的游标。可传入 `{"filter":{"name":"warehouse"}}` 限定范围。检查每次读取的 `Reply.ok()`，遍历结束后关闭游标。
- `client.defaultDatabase()` 按 URI 的数据库路径创建独立的数据库句柄，未指定时返回 null。数据库和游标会保留所需的连接，调用方可提前关闭原连接。
- `client.handshake(server.id)` 获取驱动连接到指定服务器时的握手快照。该操作可能建立连接，按需先用 `selectServer` 取服务器编号。若只读驱动缓存，可用 `serverById`。返回的快照可在关闭连接后继续读取。
- 数据库有 `collectionNames`、`hasCollection`、`listCollections`、`aggregate`
  和 `watch`。集合有 `find`、`findOne`、`findDocuments`、批量及单条增删改、
  计数、聚合和变更流。集合调用省略客户端方法中的数据库名与集合名。
  两类对象均支持 `command`、`simpleCommand`、`readCommand`、`writeCommand`
  和 `readWriteCommand`。请按命令类型选择接口，原始命令不会自动附加读写关注。
- 会话通过 `session.database(name)` 访问，作用域保留原会话。
  `simpleCommand` 和 `hasCollection` 的原生入口没有会话选项，因此会话中请用
  `command` 和 `listCollections`。前者失败时返回错误回复，后者的创建失败会抛出异常。
- 用 `createIndexes` 一次提交非空 JSON 数组。每项必须有一个非空的 `key` 文档，
  可同时指定 `name` 和 `unique` 等字段。所有模型通过本地结构检查后才发送。
  `mongodb.indexName(keys)` 生成默认名称，`listIndexes` 返回游标。
  `dropIndex` 删除服务端索引。批处理仍可能因服务端检查失败，请读取错误回复。
- `rename(database, name)` 默认保留同名目标，显式开启 `replace` 会覆盖目标。
  `drop()` 删除服务器上的数据库或集合。**释放本地对象请调用 `close()`**。
  游标持有所需对象，父对象可以先关闭。连接池要等最后一个使用者关闭后才能收回连接。
  同一客户端及其所有派生对象应在同一线程中使用。请在创建游标前设置策略。
  运行写入测试时应使用临时数据库和唯一的集合名称。

## 观察发货数据库的读写状态

[发货前检查](examples/dispatch_ready.xl)使用 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB`，
执行一次 ping 触发服务发现。只要有事件丢失，就显示状态未知。示例不更新订单或库存。

- 在订阅 `APM_TOPOLOGY` 或 `APM_ALL` 时，可给 `connection.monitor` 或
  `pool.monitor` 传 `topologyPolicy=policy`。安装时复制 `ClientPolicy` 的读取偏好，
  包括模式、标签和过期时间。之后修改或关闭原策略不会影响监视器。
  连接池应在第一次取出客户端之前订阅。
- `topologyChanged` 事件的 `previous` 和 `current` 子文档增加 `readMode`、
  `readable` 和 `writable`。前者是 32 位整数，后两者为布尔值。未指定策略时保留原格式。
  驱动在监控回调中查询独立的拓扑副本，销毁副本后只向队列提交 BSON。
- 两项布尔值遵循驱动当时的服务器选择规则。单节点直连收到握手答复后可以同时为真，
  即使指定了从节点读取。它们不能证明服务器角色、应用权限或下一次实际写入会成功。
  监控策略不修改连接自身的读写配置。执行发货操作时仍需检查该操作的结果。

## 命令耗时和驱动事件

设置 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB` 后，运行
`xl run examples/command_latency.xl`。它查询五次 inventory，报告驱动记录的
`find` 平均和最大耗时（微秒）。这项时间包含驱动与服务器之间的命令往返。
它与 xlang 函数耗时、服务器内部执行时间的计量范围不同。

通过 `connection.monitor()` 或 `pool.monitor()` 取得监视器。默认只订阅命令。
`events` 参数接受以下位标志，可用 `|` 合并，`APM_ALL` 订阅全部。
用 `next()` 依次读取独立的 BSON `Document`，空队列返回 null。
例如 `event.requireField("kind").asString()` 返回事件名称。
`requireField` 缺少字段时抛出 ValueError，可先用 `has` 检查可选字段。

| 组 | kind | 字段 |
| --- | --- | --- |
| APM_COMMANDS | commandStarted、commandSucceeded、commandFailed | commandName、database、requestId、operationId、serverId、serverConnectionId，可选 serviceId。结束事件有 durationUs |
| APM_TOPOLOGY | serverOpening、serverChanged、serverClosed、topologyOpening、topologyChanged、topologyClosed | topologyId。变化事件含 previous 和 current 快照，拓扑中含已知服务器数组 |
| APM_HEARTBEATS | heartbeatStarted、heartbeatSucceeded、heartbeatFailed | awaited，结束事件含 durationUs |

存在主机信息时附 host、port、family、address。失败事件附 errorDomain 和 errorCode。
默认不复制请求和回复。显式开启 `documents=true` 才会保留驱动提供的 command、reply、
hello 和 errorMessage，内容可能包含业务数据，避免直接写日志。
后台线程只复制原生事件。队列上限为 `capacity` 条和 `maxBytes` 字节 BSON，
默认 256 条、4 MiB，达到任一限制时丢弃新事件。用 `pending()`、`queuedBytes()` 和
`dropped()` 观察积压和损失。有丢失时请求与回复可能无法配对。

`drain(handler, limit=-1)` 在调用线程消费开始时已有的事件。处理函数可以执行新命令、
保存文档或关闭监视器。递归取事件会抛错，处理函数异常原样传播，当前事件已消费。
关闭监视器会丢弃积压事件并停止收集。关闭客户端后可以继续读取队列。
`attached()` 反映驱动是否还持有监视器，会话和游标可能延后客户端的释放。
独立连接可重新安装监视器，旧队列保留。连接池只能在首次借出前注册一次，所有借出的
客户端共用它。不要在借出的客户端或会话上另行注册。请将 xlang 端的读取及关闭操作串行化。

## 连续读取 Extended JSON

[入库单汇总](examples/receiving.xl) 在本机读取三条带有 `$numberLong` 的入库记录，按 BSON 的 64 位整数类型取出数量，得到 20 件。无需连接数据库。

- [汇总管道送货单](examples/receive_pipe.xl)从标准输入连续读取 JSON，统计到货单数、件数和拒收数。只接受 1 到 1000000 的 32 位或 64 位整数。空行可分隔记录，语法错误会停止读取。下列示例在范例目录下运行，无需数据库。输出为 `2 deliveries, 17 units, 2 rejected`。

  ```sh
  printf '%s\n' '{"units":5}' '{"units":0}' '{"units":{"$numberLong":"12"}}' '{"units":"4"}' | xl run receive_pipe.xl
  ```

  ```powershell
  '{"units":5}', '{"units":0}', '{"units":{"$numberLong":"12"}}', '{"units":"4"}' | xl run receive_pipe.xl
  ```

- `JsonReader.tryFromFile(path)` 和 `BsonReader.tryFromFile(path, maxDocumentBytes=16777216, startOffset=0)`
  返回读取器与 `ReaderDiagnostic`，成功时诊断为空，打开或定位失败时读取器为空。
  诊断包含错误域 `domain`、错误码 `code` 和独立复制的 `message`。文件打开失败使用
  libbson 的读取器错误域 2 和文件描述符错误码 1。BSON 起始位置超出文件时使用相同分类，
  消息说明定位失败。请勿根据系统错误文本分支。原来的 `fromFile` 仍抛出异常。
  两个 BSON 文件构造方法的 `tell()` 都返回文件中的绝对字节位置。首次读取前等于
  `startOffset`，到达文件末尾或下一条记录截断时仍指向最后一条完整记录之后。
- [订单备份回退](examples/import_fallback.xl)只在当天文件打不开时使用上一次导出。
  文件打开成功后由 `next()` 单独检查文档，解析失败时不回退。无效路径参数、
  负偏移或超出范围的长度上限会抛出 `ValueError`。分配读取器失败抛出 `RuntimeError`。
- `JsonReader.fromFd(fd)` 与 `BsonReader.fromFd(fd, maxDocumentBytes=16777216)` 从当前位置读取阻塞式文件或管道。传 0 读取标准输入。Windows 传同一 C 运行库的文件描述符，不可传系统句柄。绑定复制描述符，关闭时只释放副本。原描述符可先关闭。两者共享底层读位置，请勿交替使用其他缓冲流或多个读取器。Linux 拒绝非阻塞描述符，Windows 的副本启用二进制模式。
- `JsonReader.takeFd(fd)` 和 `BsonReader.takeFd(fd, maxDocumentBytes=16777216)` 接管原描述符。构造失败时仍由调用方负责关闭。成功后请勿再操作或关闭原描述符，即使读取报错也是如此。读取器关闭时会同时关闭原描述符和工作副本，即使尚未开始读取。需要保留标准输入时请用 `fromFd(0)`。
- [按发货单汇总重量](examples/scan_dispatches.xl)独占标准输入，逐条读 JSON。仅累加状态为 `ready` 的包裹，其余计入暂缓。待发货重量必须是正整数克，累计重量不能超过 64 位有符号整数上限。示例不连接数据库。在范例目录运行以下命令，输出为 `2 ready, 1250 grams, 1 held`。

  ```powershell
  '{"state":"ready","grams":750}', '{"state":"hold"}', '{"state":"ready","grams":500}' | xl run scan_dispatches.xl
  ```

- 这两种读取器都不支持 `reset()`。JSON 解析器可能预读后续记录，提前关闭会丢弃预读数据。BSON 先读取四字节长度，按单条记录限制读取，遇到超限或截断会停止。`tell()` 从本次打开时的 0 开始计数，只计入验证完成的记录。发生错误后不能把该计数当作描述符的实际偏移。
- `JsonReader(text)` 复制 UTF-8 输入。`JsonReader.fromFile(path)` 打开文件并在关闭时释放文件句柄。Windows 上，非 ASCII 文件名由适配层以宽字符打开，避免将一个 C 运行库的文件描述符传给另一个运行库。
- `JsonReader(null, input, bufferSize)` 通过同步回调按需取字节。容量为 1 字节到 16 MiB，默认 4096。允许短读、跨块的 UTF-8 字符和长于缓冲区的记录。空字节串表示输入结束，之后不会再次调用。输入源由调用者管理。缓冲区大小不限制单份文档的总长度。
- `next()` 依次返回独立的 `Document`，结束后返回 `null`。以连续的 JSON 对象为输入，例如每行一份对象。libbson 2.5.10 会预读到下一份对象的开头或流结束，因此最后一份对象可能等待后续输入。顶层数组不会自动拆成多份文档。驱动在这个版本中忽略 `allow_multiple` 参数。
- 解析失败时抛出 `ValueError`，`errorCodes()` 返回驱动的错误域与错误码，`errorMessage()` 返回诊断文本。回调异常原样传递。输入回调不能重入或关闭同一读取器。失败后应关闭读取器，字符串输入还可以用 `reset()` 重新读取。重置时重新构造解析器，丢弃已预读的字节和旧诊断。关闭读取器不影响已返回的文档。

## 从已完成的 BSON 导出文件核对签收单

运行 [签收对账](examples/count_receipts.xl)，预期输出 `Receipt audit 16 available 2 damaged`。
范例先核对派送清单上的记录数，数量不符就停止处理。通过预检后逐条计算可用件数和破损件数。
它使用本地临时文件，无需数据库服务。

```xlang
auto reader, count, size = mongodb.BsonReader.openArchive(name, 4096)
try
    println("Records", count, "bytes", size)
    for index in range(count)
        auto row = reader.next()
        if row == null then throw RuntimeError "Missing receipt" end
        println(row.requireField("status").asString())
        row.close()
    end
finally
    reader.close()
end
```

- `openArchive(path, maxDocumentBytes=16777216)` 只适用于可信、已写完的普通文件。从打开到关闭期间
  必须保证文件内容和路径不变，尤其在 Linux 上。预检不会创建快照。管道用 `fromFd`，
  持续写入的文件或需要断点续读时用 `fromFile`。
- 返回读取器、记录数和文件总字节数，初始 `tell()` 为零。空文件有效。
  预检会扫描所有记录边界，首条可用时间随记录数增加。单条上限可设为 5 至 1073741824 字节。
  非法长度、超限、截断或缺少末尾零字节都在打开时抛出 `ValueError`。
  打开失败、非普通文件和定位失败抛出 `RuntimeError`。
- 记录数仅反映外层边界。字段合法性在 `next()` 检查，遇错后 `tell()` 停在最后一条完整有效记录的末尾。
  请在 `finally` 中关闭读取器，即使没有读取任何记录。已返回的文档仍可独立使用。
  读取器不支持 `reset()` 或切换输入。

## BSON streams

Run `xl run examples/bson_batches.xl` offline to batch records. The example writes
five inventory records into three 64-byte buffers and reads them back. The wire
format is a sequence of BSON documents with no array or JSON envelope.

- `BsonWriter(maxBytes, prefix=b"")` reserves a fixed byte buffer. `length()`
  includes any prefix. `tryAppend(document)` returns false when a whole record
  does not fit. Previous records remain intact. Flush with `toBytes()`, reset
  and retry the same document. Handle records larger than an empty batch.
  `reset()` retains the prefix. Remove any application-specific prefix before
  passing a batch to the reader.
- `BsonReader.fromFile(path, maxDocumentBytes=16777216, startOffset=0)` owns
  a binary file opened for reading. Use a seekable local file. Windows paths
  are decoded as UTF-8 and opened with the wide API. `tell()` reports the
  absolute byte position after the last complete, validated document. Pass
  that position to a new reader to resume the same unchanged export. A
  position at EOF is valid. A negative offset or one beyond EOF fails.
  No scan is performed to find a record boundary. File readers cannot rewind.
  `close()` releases the handle even when no document was read.
- [Resume an import](examples/resume_import.xl) writes three records in a
  temporary directory, stops after two and resumes at the saved offset. It
  prints `A17 received 18 after resume` and removes its own files. No server
  is required. In a persistent import, save the checkpoint and the inventory
  change in one transaction. Replace the checkpoint if the source changes.
- Callback, descriptor and file inputs use `bson_reader_new_from_handle` so that
  the size limit applies before the driver grows its buffer. A failed read
  raises RuntimeError. A partial header or body at EOF raises ValueError.
- `BsonReader(data)` copies a byte sequence of up to 2,147,483,647 bytes.
  `reset()` rewinds it after success or failure. `BsonReader(null, input)`
  reads from a function receiving an upper bound and returning bytes.
  Return at most that many bytes, possibly fewer, and return empty bytes
  only at EOF. The reader asks for the four-byte length first. It never
  closes the caller's input. Callback readers cannot rewind.
- `next()` returns an independent document or null at a clean EOF. Malformed
  BSON, truncated records, excessive lengths and oversized chunks raise
  ValueError. Exceptions from the input function propagate. Do not call
  back into the same reader. After a failure reset it or close it.
  `tell()` gives the byte position following the last valid document.
  `maxDocumentBytes` defaults to 16 MiB and accepts 5 bytes through 1 GiB.
  The upper bound keeps the driver's power-of-two growth within a signed
  32-bit length. Close readers and writers when finished. Retained results
  and byte snapshots stay valid.

## 在两班之间切换 BSON 输入

[交班汇总](examples/shift_handoff.xl)逐块接收两台扫码器的数据。早班 7 件，
晚班 11 件，两份 BSON 文档共 32 字节。程序离线运行。每次读取最多返回
输入回调收到的字节数，空字节串表示该班次结束。

- 由 `BsonReader(null, input)` 创建的读取器可以用 `setInput(input)`
  更换输入回调。可在首次读取前、两份完整文档之间或正常读到末尾后切换。
  更换时不会继续读取旧来源，也不会提前调用新来源。已返回的文档仍然有效。
  `tell()` 累计各来源中已验证的文档字节数，单份文档上限保持不变。
- 用 `setCloseHandler(handler)` 登记一个不带参数的清理函数。传入 `null` 可取消。
  替换回调和更换输入时都不会调用旧清理函数。若两班各有独立的外部资源，
  调用方应在交接时释放上一个来源，或让最终的清理函数统一释放它们。
- `close()` 先将读取器标记为关闭并释放原生状态，再调用最后登记的清理函数，
  最多一次。即使还没读取任何文档也会清理。清理函数的异常从显式
  `close()` 传出。自动析构只尝试清理并忽略清理异常。需要观察错误时
  请显式关闭。回调若持有读取器本身，应在 `finally` 中关闭以解除引用。
- 文件、描述符和内存读取器不接受这两个设置。读回调不能重入同一个
  读取器、关闭它或替换回调。读取失败后必须关闭回调读取器，
  不能用切换来源跳过截断或长度错误。原生层只在同步读取期间借用回调状态，
  关闭文件或描述符时释放自身打开的文件或复制的描述符。

## BSON 向量

[一周库存预测](examples/demand_vector.xl)把 7 天的预测需求保存为浮点向量，读回后与到货量比较，用压缩位记录需要补货的日期。运行 `xl run examples/demand_vector.xl` 可离线验证，共有 3 天缺货。向量操作只使用本地 libbson。

- `BsonVector.zeros(kind, count)` 创建固定长度、初始值全零的向量。`binarySize(kind, count)` 返回含两字节头的二进制长度。实际存储还受 BSON 文档大小限制。
- `VECTOR_INT8` 支持 `readInt8` 和 `writeInt8`，数值范围为 −128 至 127。`int8Bytes()` 返回不带头的字节副本。`writeInt8Bytes(offset, data)` 批量写入原始字节。
- `VECTOR_FLOAT32` 支持 `readFloat32` 和 `writeFloat32`。写入时按单精度存储。
- `VECTOR_PACKED_BIT` 按高位在前排列。`readBit` 与 `writeBit` 用位下标，`packedByte` 与 `writePacked` 用字节偏移。`padding()` 给出末字节未使用的低位数。写入末字节会清零填充位。所有下标从零开始。
- `Document.appendVector(key, value)` 写入子类型 9 的 BSON 二进制字段。`Fields.asVector()` 复制字段并验证向量格式。`toBytes()` 和 `fromBytes(data)` 使用包含向量头的载荷，不含外层 BSON 字段长度或子类型。改变向量不会修改先前写入的文档，释放字段也不影响向量。可重复调用 `close()`。
- `BsonVector.fromArray(kind, document)` 接收键名从 `"0"` 连续递增的数组文档。整数向量接受 BSON int32 或 int64，浮点向量要求 BSON double，位向量接受布尔值或整数 0、1。`tryFromArray` 返回可空向量、原生错误码、消息。成功时错误码为 0。失败时可按 `BSON_ERROR_VECTOR` 域中的 `BSON_VECTOR_ERROR_*` 常量区分原因。
- `Document.appendVectorArray(key, vectorOrField)` 展开为普通 BSON 数组。整数和位按 int32 写入，浮点按 double 写入。`appendVectors(key, vectors, nested=true)` 默认保留各数组边界，传入 `false` 时平铺。`appendVectorFields(key, fields)` 直接平铺定位好的向量字段。先在临时对象中转换，失败时不会把半个数组写入目标。

## 在字段快照上修改固定长度的值

[报价调整](examples/reprice_order.xl)在内存中将第一行单价从 12.50 调为 10.75，保留原始订单。金额使用 Decimal128。整个过程无需连接数据库。

- `Fields` 定位后可用 `overwriteInt32`、`overwriteInt64`、`overwriteDouble`、`overwriteBool`、`overwriteDateTime`、`overwriteTimestamp`、`overwriteObjectId`、`overwriteDecimal128` 和 `overwriteBinary` 改写当前值。日期使用 Unix 毫秒，时间戳参数依次为秒和递增序号。
- 修改仅作用于当前游标拥有的副本。用 `snapshot()` 取出独立文档，游标到达末尾后仍可读取。通过 `findDescendant` 或 `descend` 进入子文档时，快照仍从原根开始。`fork()` 的根是复制时所在的容器，`children()` 的根是复制出的子容器。
- 类型必须一致，二进制值还必须保留子类型与字节长度。类型不符、非法 ObjectId、无法转换的十进制数或二进制长度不符会抛出 `ValueError` 并保留原值。未定位、遍历结束或关闭后不能改写。字段名、偏移、重复键的顺序都保持不变。
- 可变长度或类型变更可另建文档，使用 `appendField` 复制需要保留的字段。需要写回数据库时，调用方应显式提交更新。

## 嵌套字段、数组和重复键

用 `xl run examples/order_balance.xl` 汇总订单中的待拣数量。该例直接处理内存中的
BSON 文档，无需数据库服务。两条明细的字段顺序不同，程序检查已拣数量并输出
`R-17 remaining 8`。

- `doc.findField(key, ignoreCase=false)` 按字面查找，键名中的点号不分段。
  `doc.findDescendant("orders.0.id")` 按点号逐层查找，数组下标使用十进制键名。
  查找失败返回 `null`。`requireField` 仍在缺失时抛出异常。
- `fields.nextKey(key, ignoreCase=false)` 从下一个未读字段查找，可依次读取重复键。
  忽略大小写时沿用 SDK 的字符串比较规则，不做 Unicode 归一化。
  `fields.descend(path)` 从同一位置开始按路径查找。成功后 `next()` 继续读取目标所在容器。
  搜索失败后迭代结束。若要保留原位置，请先调用 `fork()`。
- `fields.fork()` 复制当前容器，停在同一个字段。`fields.children()` 复制当前文档或数组，
  停在首项之前。空容器可以遍历，标量调用 `children()` 会抛出异常。两种副本均可独立关闭，
  原文档和迭代器关闭后仍可使用。频繁复制大容器有额外开销，顺序处理用同一个迭代器即可。
- `offset()` 返回相对于当前容器起点的字节偏移，首字段为 4。
  `keyByteLength()` 返回 UTF-8 键的字节数，不含结尾零字节。两者都要求迭代器停在有效字段上。

## 导入前检查 BSON

[导入预检](examples/check_import.xl)在本地检查两条记录，无需数据库。示例约定键名不能包含点，
第二条的 `site.code` 在字节偏移 13 处被拒绝，第一条通过。

- 对原始字节使用 `validateBson(data, flags)`，对已打开的文档使用 `doc.validate(flags)`。
  默认 `BSON_VALIDATE_NONE` 只检查结构。可按位组合 `BSON_VALIDATE_UTF8`、
  `BSON_VALIDATE_DOT_KEYS`、`BSON_VALIDATE_DOLLAR_KEYS` 和 `BSON_VALIDATE_EMPTY_KEYS`。
  验证 UTF-8 且允许值中含 NUL 时，加上 `BSON_VALIDATE_UTF8_ALLOW_NULL`。
  驱动对 DBRef 等特殊键有自己的处理规则。
- `ValidationResult.valid` 表示通过。失败后可读 `message`、`domain`、`code` 和
  从零开始的字节偏移 `offset`。只检查到长度或终止字节无效时，驱动还未开始逐字段检查，
  `domain` 和 `code` 为 0，`offset` 为 -1。诊断是独立副本，关闭文档后仍可读。
- [发货报文](examples/dispatch_packet.xl)用 `doc.takeBytes()` 将 BSON 交给发送队列。
  仅限独立拥有的文档。操作后文档和全部别名都关闭，重复 `close()` 安全。
  已创建的字段迭代器仍能读取自己的副本。需要继续修改文档时用 `toBytes()`。
  写入子文档期间，父文档和借用的子文档都不可转移，拒绝后还能继续写入。
  libbson 2.5.10 对内联数据分配并复制，对独立堆缓冲区直接移交所有权。
  如果已进入驱动的销毁步骤，即使无法取得字节也不能重用原文档。
- `doc.toJsonWithOptions(mode, maxBytes, arrayRoot)` 使用驱动的 Extended JSON 输出选项。
  模式有 `BSON_JSON_MODE_CANONICAL`（默认）、`BSON_JSON_MODE_RELAXED` 和
  `BSON_JSON_MODE_LEGACY`。指定 `arrayRoot=true` 按字段顺序输出值数组，忽略最外层键名。
  默认 `BSON_MAX_LEN_UNLIMITED` 为 -1。非负数限制 UTF-8 输出字节数，结果可能只含前缀，
  适用于预览。导出完整 JSON 时请保留默认长度。

## Documents

`Document()` creates an empty BSON document. Pass Extended JSON to
`Document(json)` or validated wire bytes to `Document.fromBytes(data)`.
`toBytes()` returns an independent copy. `toJson()` returns canonical
Extended JSON and `toJson(true)` returns relaxed Extended JSON.

Use the typed append methods for the exact BSON representation. In particular,
`appendDecimal128` accepts decimal text and `appendInt64` preserves integers
above 2⁵³. Omit the ObjectId value to generate a new one. A BSON array uses
consecutive keys starting at "0". `Document("[1,2]")` creates those keys.
`appendArray` validates them before copying. Text values may contain NUL
bytes. Field names and C string arguments may not.

`fields()` takes a BSON snapshot. It works after the original is closed or
modified. Call `next()` before reading a key, kind or typed value. A mismatched
type raises `ValueError`. Nested values, strings and binary payloads returned to
xlang are independent copies. `appendField` copies the current value, retaining
its type, under the supplied key. See `test/bson.xl` for all BSON value types.

## Commands and collections

`connect(uri)` creates a synchronous client. Server selection starts at
the first operation. Use URI options such as `serverSelectionTimeoutMS` to
control selection. Use a connection and its child objects from one thread.
Raw handles are borrowed for native interoperation and must never be freed
by callers. Do not use a handle after closing its owner.

- `command`, `insertOne`, `insertMany`, `updateOne`, `updateMany`,
  `replaceOne`, `deleteOne`, `deleteMany`, `countDocuments` and
  `estimatedDocumentCount` accept optional Extended JSON options.
  `insertMany` validates a nonempty array before sending any writes.
- `findOne` returns a single `Reply`. `find` and `aggregate` return a cursor.
  Use options for projection, sort, skip, limit and batch size where supported.
  A returned cursor retains its client even after the parent is closed.
- `insertDocument`, `findDocuments` and `cursor.readInto(target)` pass BSON
  without JSON conversion. Reading copies one row into reusable storage.
  `Reply.count` is 1 for a document, 0 for an empty batch and -1 for an error.
  An empty batch leaves the target unchanged.
- Check `Reply.ok()` first. A successful read with no result has a null
  `document`. Counts are signed 64-bit values in `count`. Failures preserve
  the driver domain, code, message and any returned error document, including
  partial results for unordered writes. Replies outlive the client.
  Invalid object state and failed handle creation raise exceptions.
  Inspect each cursor result for errors since the driver can defer a query.

## Pool, sessions and streams

`Pool(uri).tryAcquire()` returns a client or null if the pool is exhausted.
Set `pool.maxSize(n)` before acquiring clients. The wrapper is single-threaded.
An acquired client returns to the driver pool after it and all dependent
sessions, buckets and cursors are released. Closing a pool prevents further
checkout and leaves active clients usable.

[包装台复核](examples/packing_lane.xl)演示只有一个连接时如何推迟复核任务。设置
`XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB` 后运行 `xl run examples/packing_lane.xl`。
范例只读取指定数据库的 `packing_lane` 集合，空集合也可运行，输出 `Packing lane deferred 1, resumed 1`。

- 在创建池前调用 `settings.setInt32(mongodb.MONGOC_URI_WAITQUEUETIMEOUTMS, 40)`，或在连接字符串中设置同名选项。`pool.waitQueueTimeoutMs()` 给出建池时保存的毫秒数。之后修改或关闭 `Uri` 不影响池。
- `pool.acquire()` 有可用连接就立即返回，否则同步等待驱动分配空位。等待超时返回 `null`。省略超时或设为零意味着驱动可以无限等待，单线程无法同时归还连接，因此本方法抛出 `ValueError`。此时仍可用 `tryAcquire()`。池已关闭或句柄分配失败会抛出 `RuntimeError`。
- 关闭客户端后，仍存活的游标或会话会继续占用名额。在当前线程需要先释放这些对象才能重试。超时仅约束等待空位的时间，不约束服务器选择和命令执行。不要从多个线程共用包装对象。

`client.startSession()` returns a session-bound connection. Issue operations on
that object, including `startTransaction()`, `commitTransaction()` and
`abortTransaction()`. A parent client does not implicitly join the session.
The driver aborts an unfinished transaction when the session is released.
Use a replica set or compatible cluster. Retry decisions belong to the caller.

`watch(database, collection, pipeline, options)` returns a change stream.
A successful null batch can be temporary. Set `maxAwaitTimeMS` to bound an
individual poll. `resumeToken()` returns the current token as Extended JSON.
See `test/changes.xl` for the `resumeAfter` option.

`Connection.watchCluster(pipeline="[]", options="{}")` calls
`mongoc_client_watch` for changes across databases. Pass an array or
`{"pipeline":[...]}`. For a narrower subscription use `Database.watch`
or `Collection.watch`. Run the [stock notification example](examples/stock_feed.xl)
with `XLANG_MONGODB_URI` on a replica set or sharded cluster where the
account can read and watch all relevant non-system collections. It polls
once for changes to collections named `stock`. An empty poll is normal.
The checker uses an isolated replica set without concurrent stock writers.

A client or session stays alive until the stream closes, including a pool
checkout. Close the cursor promptly. Malformed JSON and caller-supplied
`sessionId` fail at open. SDK and server failures may instead be attached
to the stream. Check `error()` or the reply from `next()`. Use the token only
after processing the event and keep the pipeline and options consistent on
resume. [The integration test](test/cluster_changes.xl) listens across two
databases, saves a token, closes its stream and resumes after a second write.
It also requires a fresh database named after `XLANG_MONGODB_TEST_COLLECTION`.
It drops only the two collections created by the test.

## 按位置读写 GridFS 文件

[补打票据](examples/reprint_ticket.xl)在一份批次中把 B21 的数量从 04 改为 24。
两位数字横跨两个存储块。程序重新打开文件核对记录，输出 `Reprint B21 x 24`。
使用专用测试服务的 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB`。
程序创建一对随机前缀的集合，需要建表、索引、读写和删除集合权限，结束时删除这对集合。

`GridStore(client, database, prefix)` 使用驱动的文件式接口，默认前缀为 `fs`。
打开时会确保文件和块集合的索引存在。指定不带会话的连接，前缀为 1 到 119 字节。
已有流式上传和下载代码可继续使用 `Bucket`。

- 用 `newFile(filename, chunkSize)` 创建文件。0 使用驱动默认块大小。打开后可用
  `setId(document)` 提供含 `_id` 的 BSON 文档，只能在第一次写入或保存之前设置一次。
  程序会检查同一存储中正在使用的标识、已有文件和孤立块，无法阻止其他客户端同时抢占。
  通过 `fromStream` 创建的文件采用驱动生成的标识，导入完成后定位到开头。
- 用 `setFilename`、`setContentType`、`setMetadata`、`setAliases` 和 `setMd5` 修改文件描述。
  最后一项只记录调用者提供的旧格式字段。用 `info()` 取得独立 BSON 副本，保留原始标识类型。
- `write`、`save`、`remove`、`seek` 和 `copyTo` 等操作返回 `Reply`，检查 `ok()` 后再使用结果。
  `seek` 支持 `GRID_SEEK_SET`、`GRID_SEEK_CUR`、`GRID_SEEK_END`。偏移按字节计算。
  定位到文件尾之后再写入会补零。用 `tell()` 查看当前位置，用 `length()` 查看逻辑长度。
- 修改后先 `save()` 再读取或导出。`read(maximum, minimum)` 默认尽量读满，读到末尾时返回空字节串。
  指定较小的最少字节数可以在块边界提前返回。设为 0 时可能在边界得到空串，应结合位置判断。
  `copyTo` 从当前位置读到文件尾，输出回调必须接受完整数据块。短写会报错，已读取的位置不回退。
  `Reply.count` 只统计完整交付的字节。传输期间不能在同一个对象上重入或关闭，回调抛出的异常会传回调用方。
- `byName` 取首个匹配。需要按版本排序时使用 `findOne(filter, options)` 或 `find(filter, options)`。
  缺失文件或列表结束返回 `null`，查询错误抛出异常。保留文件标识、长度、块大小和日期等必要字段。
  `GridMatches.next()` 每次返回独立文件句柄。文件可以在列表、存储和连接关闭后继续使用。
  `files()` 和 `chunks()` 返回可单独关闭的集合副本。
- `close()` 只释放资源。跨块写入、移动位置和流式导入可能在主动保存前写入数据库。
  写入、保存或驱动定位失败后应关闭并重新打开，核对实际写入的数据。文件操作没有回滚保证。
  `remove()` 按标识删除当前文件并在成功时关闭句柄。`removeByName` 会删除该名称的所有版本，
  `drop` 删除两张集合。批量删除前须先释放该存储打开的所有列表和文件，两个集合的操作可能分别成功或失败。

## GridFS

Use `Bucket(client, database, options)` with an ordinary client. An upload
accepts byte chunks through `write`. Check both the status and byte count.
Call `finish()` explicitly to save the file and obtain a document containing
its assigned `_id`. Closing an unfinished upload attempts to abort it.
Call `abort()` explicitly to check cancellation errors. Server errors during
a final write can leave orphaned chunks under the upstream GridFS rules.

`bucket.find()` returns a metadata cursor. Pass a document containing `_id`
to `download` or `deleteFile`. Downloads return up to the requested size as
bytes. Empty bytes indicate end of file. Streams retain their bucket.
See `test/gridfs.xl` for chunk boundaries, cancellation and cleanup.

`bucket.uploadWithId(document, filename, options)` copies the BSON `_id`.
The input document may close immediately. `finish()` returns that ID as
canonical Extended JSON. `examples/shipping_labels.xl` uses a shipment
number and verifies the stored bytes in a disposable bucket. Set the test
variables documented below and choose a fresh collection prefix. The
example creates and removes its own `.files` and `.chunks` collections.

Choose a fresh ID and give a single writer exclusive use until the stream
closes. Opening a custom upload requires read access to both collections.
It checks for an identical active BSON key on this bucket, existing files
and orphan chunks. These reads cannot reserve a key across writers, detect
all server-equivalent BSON representations, or guarantee freshness on a
lagging secondary. An abort removes all chunks with that ID. After a failed
custom write the binding preserves the error and skips deletion to avoid
removing chunks from a competing writer. Inspect possible orphans before
retrying. See `test/gridfs_ids.xl` and `test/gridfs_conflicts.xl`.

### GridFS 流式归档

在可写测试库上设置 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB`，运行
`xl run examples/dispatch_archive.xl`。范例逐行产生出库记录，下载时逐块计数，预期输出
`Dispatch archive 120 rows 1440 bytes`。它使用随机桶名并清理本次创建的集合。

- `uploadFromStream(filename, input, options)` 生成 ObjectId。
  `uploadFromStreamWithId(document, filename, input, options)` 复制文档中的 `_id`。
  `input(limit)` 返回不超过 `limit` 的 `bytes`，空字节串表示结束。超长抛出 `ValueError`。
- `downloadToStream(document, output)` 把每块数据复制为可保留的 `bytes`。
  `output(block)` 必须返回实际写入字节数。短写、负值和超出块长都会终止下载，
  返回失败的 `Reply`。已经写出的内容留给调用者处理。空文件不会调用输出函数。
- 成功时 `Reply.count` 为传输字节数，上传的 `Reply.document` 包含 `_id`。
  失败时 `count` 保持为 -1。检查 `ok()` 和 `errorMessage`。
  回调异常向调用者传播。回调同步执行，其间禁止关闭或再次操作同一个桶。
  文件编号会在第一次回调前复制，关闭原始文档或原连接不影响本次传输。

自定义编号必须由调用者保证独占。整段上传调用驱动的原生流接口，输入或分块写入失败时，
驱动会尝试删除该编号下的所有分块。这个行为与上面逐次 `write` 失败后的保护不同。
最终保存失败时可能仍有孤立分块。多写者场景优先使用自动生成的编号。

## 数据库用户与角色

[角色统计](examples/role_audit.xl) 使用 `XLANG_MONGODB_URI` 和 `XLANG_MONGODB_TEST_DB`，仅读取指定库的用户总数及直接拥有该库 `read` 角色的人数。需要查询用户的权限。统计不展开继承角色或其他读权限，不输出用户名和自定义数据。

- `Database.addUser(name, password, roles, customData)` 的后两个参数可省略。角色以从 0 开始连续编号的 BSON 数组表示，例如 `mongodb.Document("{\"0\":\"read\"}")`。省略角色时创建不带角色的用户。`customData` 为可选文档。
- 2.5.10 直接对密码参数取字符串长度，因此必须传入字符串。不要把密码写进范例、命令行参数或日志。用户名和密码都拒绝内嵌零。
- `removeUser(name)` 删除指定用户，`removeAllUsers()` **删除这个数据库定义的全部用户**。三种操作都返回 `Reply`，只提供状态与错误，不能使用会话。
- 默认测试只做本地输入检查。仅在专用、可销毁的 MongoDB 测试实例上可设置 `XLANG_MONGODB_DISPOSABLE_USERS=1` 再运行 `tools/check_native_extlib.py mongodb`。测试器为 JIT 和 AOT 各生成单独的随机库名和临时测试值，验证用户新增、角色、附加信息、重复及删除操作。不要在共享或生产实例上启用这项测试。

## 按标志位写入集合

[清退旧标签](examples/retire_labels.xl) 用临时集合把旧版货架标签标为停用，核对数量后只移除停用记录。

- `Collection.insertWithFlags(document, flags, policy)`、`updateWithFlags(selector, update, flags, policy)` 和 `removeWithFlags(selector, flags, policy)` 使用 BSON `Document`。默认标志为 0，可传入 `ClientPolicy` 单次指定写关注。结果提供 `ok()` 和错误信息，驱动这三个入口不返回计数文档。写关注要求确认时才能据此判断服务器是否接受写入。
- 默认更新一条。可组合 `MONGOC_UPDATE_UPSERT` 和 `MONGOC_UPDATE_MULTI_UPDATE`。默认删除**所有匹配项**，仅删一条请传 `MONGOC_REMOVE_SINGLE_REMOVE`。传入 `MONGOC_INSERT_CONTINUE_ON_ERROR` 仍只会插入一份文档。
- `MONGOC_INSERT_NO_VALIDATE` 和 `MONGOC_UPDATE_NO_VALIDATE` 对应驱动的本地校验开关，保留无符号最高位。服务端仍会校验写入。标志超出 32 位无符号整数范围时抛出 `ValueError`。未知标志、无效写关注或会话上的调用返回失败，且不会发出写入。事务中请使用 `insertOne`、`updateMany` 等支持会话的方法。

## 单集合批量写入

[盘点补货](examples/reconcile_stock.xl) 在新建的临时集合中修正茶叶数量，补录牛奶。该范例使用 `XLANG_MONGODB_URI`、`XLANG_MONGODB_TEST_DB` 和 `XLANG_MONGODB_TEST_COLLECTION`，要求使用全新的测试集合，最后删除该集合。

- `collection.bulk(options)` 使用当前集合、会话及写关注设置。`CollectionBulk(client, db, name, ordered)` 用客户端或会话指定单个目标。跨库、跨集合的请求可使用下节的 `BulkWrite`。
- 加入请求前可以设置 `setServerId`、`setBypassValidation`、`setWriteConcern`、`setLet` 和 `setComment`。注释接受一个已定位的 BSON 字段，读取时返回包含 `comment` 字段的独立文档。`variables()` 和 `writeConcern()` 同样返回快照。事务内不能覆盖写关注。
- `insertOne`、`updateOne`、`updateMany`、`replaceOne`、`deleteOne` 和 `deleteMany` 接受 BSON 文档及可选的 JSON 参数，参数错误会抛出 `ValueError`。带 `queue` 前缀的六个方法保留旧版入口的延迟报错行为。例如 `queueUpdateOne` 的无效更新可使整批在执行时失败，驱动也可能记录警告。
- `execute()` 只能调用一次。成功时从 `Reply.document` 读取计数，失败时检查 `errorCode`、`errorMessage` 和可选的 `errorDocument`。重复键错误可能伴随成功的写入。检查 `writeErrors` 中从零开始的 `index` 和 `nInserted`，避免直接重放整批。有序模式遇错停止，无序模式下其他请求仍可能成功。
- 每个批次保留原生连接和会话至 `close()`，加入的文档和设置会被驱动复制。应在事务结束前执行该事务内创建的批次。通过 `serverId()` 可查看选择的服务器。关闭批次后仍可读取已保存的回复和快照。

## Client bulk writes

MongoDB Server 8.0 or later supports a client bulk write across multiple
collections and databases. See [the inventory example](examples/bulk_inventory.xl).
Create a batch with `client.bulkWrite()` or start with `mongodb.BulkWrite()`
and call `bind(client)` once. A bound batch retains its client and any session
even if the corresponding xlang wrapper closes. Call `close()` to discard an
unused batch. An ordered batch stops on the first write error. Use a session
and a transaction if changes must commit atomically.

Each method takes a database and collection, then Extended JSON arguments.
The driver copies each accepted model into the batch.

| Method | Required data | Optional model fields |
| --- | --- | --- |
| `insertOne` | Document | None |
| `updateOne` | Filter, update document or pipeline | `upsert`, `arrayFilters`, `collation`, `hint`, `sort` |
| `updateMany` | Filter, update document or pipeline | `upsert`, `arrayFilters`, `collation`, `hint` |
| `replaceOne` | Filter and replacement | `upsert`, `collation`, `hint`, `sort` |
| `deleteOne`, `deleteMany` | Filter | `collation`, `hint` |

`execute(options)` accepts `ordered`, `verboseResults`, `bypassDocumentValidation`,
`let`, `comment`, `writeConcern` (`w`, `j`, `wtimeout` in milliseconds),
`serverId` and `extra`. Supply model and execution options as Extended JSON
documents. Omitted options retain the driver defaults. Validation errors
before submission leave the batch usable. Execution consumes the batch,
even on a server error. A batch cannot be rebound or reused after execution.

Check `BulkResult.ok()` and `hasResult` separately. The driver can return
both aggregate counts and an exception for partial success. `errorCode`,
`errorDomain` and `errorMessage` describe a top-level failure only.
`writeErrors`, `writeConcernErrors` and `errorReply` hold separate canonical
Extended JSON snapshots. Per-operation `insertResults`, `updateResults`
and `deleteResults` require verbose output. For an unacknowledged write
the client does not know the counts. Check `acknowledgementKnown` before
reading `acknowledged`. `serverId` is zero when unavailable. See
[test/bulk.xl](test/bulk.xl) and [test/bulk_sessions.xl](test/bulk_sessions.xl).

## Read and write policies

`db.policy()` copies a client's read preferences, read concern and write concern.
`mongodb.ClientPolicy()` starts with driver defaults. Edit the snapshot, call
`valid()` to check the driver constraints and use `db.applyPolicy(settings)`
to install copies. Call this before creating a database, cursor, transaction session,
GridFS bucket or attached bulk writer. A session cannot change the shared
client's policy. Returning a client to its pool restores its original settings
after the last dependent object closes.

The [replica report](examples/replica_report.xl) chooses a preferred reader
and performs a majority read. `selectServer()` uses the client's read
preferences, or an explicit policy. `selectServer(true)` selects a writer.
`servers()` reports discovered nodes and `serverById(id)` returns null for an
unknown node. All results own their strings. `lastUpdateUs` is monotonic time
in microseconds, `roundTripMs` is the driver's measured latency in milliseconds.

- Use `setReadMode`, `addTag`, `clearTags`, `setMaxStalenessSeconds` and
  `setReadLevel`. An empty level removes the read concern level. Use -1 for
  unlimited staleness. Primary mode cannot use tags, a staleness bound or
  hedged reads. `setHedge` supports older servers. MongoDB 8 deprecates it.
- Use `setWriteCount`, `setWriteTag` or `setMajority`. `journal()` distinguishes
  an unset preference from false. `resetWriteConcern()` restores defaults.
  `writeTimeoutMs()` preserves the 64-bit timeout. The compatibility getter
  `writeTimeoutMs32()` truncates to the signed 32-bit value used by the SDK.
- Use `appendReadConcern` or `appendWriteConcern` for explicit BSON options.
  Collection operations inherit the client settings. Generic commands follow
  the driver's command-specific rules. Supply explicit concerns where needed.

The [write concern test](test/write_concern.xl) requires an isolated replica
set without a custom mode named `xlangUnconfiguredReplicaPolicy`. It demonstrates
a write accepted by the server with failed acknowledgement. Inspect both
`errorCode` and `errorDocument` and reconcile the document before retrying.

## Verification

Use a fresh writable database for integration testing. Set
`XLANG_MONGODB_URI`, `XLANG_MONGODB_TEST_DB` and, for manually run tests,
`XLANG_MONGODB_TEST_COLLECTION` to a new alphanumeric collection name.
Tests create and drop their own collections. The repository checker assigns
a unique collection. Set `XLANG_MONGODB_REPLICA_SET=1` to include the session
and change stream tests on a replica set. The complete suite includes bulk
writes and requires a MongoDB 8.0 or newer test server.

The bridge stays resident to preserve libmongoc's process-wide lifetime.
The shipped driver uses Schannel on Windows and system OpenSSL on Linux.
SASL, client-side encryption and Snappy, Zstandard and zlib compression
are disabled in the pinned build.
