# YAML 文档

`yaml` 使用 [libfyaml 0.9.6](https://github.com/pantoniou/libfyaml/releases/tag/v0.9.6) 的 YAML 1.2 文档解析器和输出器。`tools/stage_yaml_extlib.py` 固定源码归档的 SHA-256，并保留上游 MIT 许可。

## 固定记录偏移

运行 `xl run examples/slot_manifest.xl`。范例把两条月台记录和各自的长度写入同一批数据，
读回长度并核对内容，输出 `Dock A offset 64 Dock B offset 128`。

- `ByteArena.aligned(capacity, alignment=64)` 为数据提供恰好 capacity 个可用字节。
  capacity 至少为 1。控制信息和起点前的填充不占用这部分空间。
  起点对齐值必须是至少为 8 的二次幂，默认使用上游的 `FY_CACHELINE_SIZE`。
- 用 `alignedSize(size, alignment=64)` 将非负长度向上取整到指定边界。
  对齐值可以是任意正二次幂。结果超出有符号整数范围时抛出 `ValueError`。
- `store`、`storePair` 和 `reserve` 仍按每次传入的对齐值放置数据。
  若该值不超过起点对齐值，非空记录在快照中的偏移也按该值对齐。
  快照只复制已用部分和记录间的零填充，复制后不保证新内存的地址对齐。
  `reset()` 后可以重复生成相同布局。原有 `ByteArena(capacity, inPlace)` 的容量仍包含控制信息。

## 按路径读取带单位的字段

[卸货清单](examples/dock_manifest.xl) 从 `03 west`、`6 pallets` 和 `12 boxes`
分别取出月台号、托盘数和每托箱数。执行 `xl run examples/dock_manifest.xl` 输出
`Dock 3 unload 72 boxes`。

```xl
auto doc = yaml.parse("line: {name: 'A17 bulk', count: 42pk, rate: 2.75}")
auto values = doc.requireNode("/line").scan("/name %s /count %d /rate %lf")
if values.length == 3 then
    assert values[0].bytesValue == b"A17"
    assert values[1].signedValue == 42 and values[2].realValue == 2.75
end
```

`Document.scan(format)` 从文档根开始，`Node.scan(format)` 相对当前节点查找。
每组由路径、空格及一项有返回值的转换组成，组之间用空白分开。省略路径时读取当前标量。
每组都从目标标量开头匹配。默认不跟随别名。遇到缺少路径、集合、空值或转换
不匹配，返回此前成功的结果，后续组不再检查。用数组长度判断是否读齐。
`scan` 接受数字前缀。校验整个标量时使用 `scanExact`。

| 转换 | `ScannedValue.kind` | 字段及规则 |
| --- | --- | --- |
| `%d`、`%i` | `SCAN_SIGNED` | `signedValue`，十进制或自动识别十进制、前导零八进制与 `0x` 十六进制。 |
| `%u`、`%o`、`%x`、`%X` | `SCAN_UNSIGNED` | `unsignedValue`，按十进制、八进制或十六进制读取。负号对可表示的绝对值按目标位宽取负。 |
| `%f`、`%e`、`%g`、`%a` 和大写形式 | `SCAN_REAL` | `realValue`，默认按单精度转换，加 `l` 读取双精度。遵循当前 C 运行库的 `strtof` 和 `strtod` 前缀与区域规则。 |
| `%s`、`%c`、`%[...]` | `SCAN_BYTES` | `bytesValue`，非空白词、定长字节或连续的指定字节。集合支持升序范围、开头的 `^` 取反及首位的 `]`。 |

宽度按字节计，写在百分号之后，如 `%8s`、`%3[0-9]`。`%c` 默认取一个字节，
不足指定宽度时不匹配。`%c` 与集合保留开头的空白，其余转换跳过 ASCII 空白。
零字节终止标量扫描，返回的字节串可在原文档修改或关闭后继续使用。
整数默认采用 C 的 `int` 位宽。支持 `hh`、`h`、`l`、`ll`、`j`、`z` 和 `t`。
Windows x64 与 Linux x64 的 `long` 位宽不同，跨平台读取 64 位整数建议使用 `ll`。

[按批次分拣](examples/sort_lots.xl)用 `%*3[A-Z]-%u` 从 `LOT-2048/A` 读取批次号，
再用 `%*3[A-Z]-%*u/%c` 读取分拣道。每个 `%*` 转换必须匹配输入，结果不加入数组。
跳过的整数只检查语法，不会因目标整数位宽不足而失败。跳过的转换之间或其后可写
固定分隔符，`%%` 匹配一个百分号。例如 `%*u%%off:%lf` 从 `15%off:7.5` 读取 `7.5`。
同一组必须有且仅有一项赋值，不接受单独的 `%*d`。赋值前不匹配时停止扫描。
赋值后还可继续匹配固定文本、`%%` 或跳过的转换。普通 `scan` 与上游一样，
赋值后的部分不匹配时仍保留已取得的值，继续处理下一组。

[托盘称重](examples/pallet_weights.xl)用 `scanExact("%dkg/%*1[A-Z]")` 验证重量和月台标记。
`48kg/A` 得到 48，`750g/A`、`9kg/AB` 和 `7kg` 都不能通过。
`Document.scanExact` 和 `Node.scanExact` 要求每一组都匹配到标量末尾，
失败时只返回此前完成的组。数值转换依然跳过前导空白，尾随空白也必须被格式覆盖。
含内嵌零字节的标量不能完整匹配。格式错误和越界仍抛出异常。

这个接口提供 libfyaml 按路径扫描的受限格式，不向可变参数函数传入应用格式或指针。
路径含百分号时先用 `requireNode` 取节点，再以无路径格式扫描。
不支持 `%n`、指针、宽字符、动态分配及长双精度转换。非法格式、整数越界和
浮点转换的范围错误抛出 `ValueError`。原生测试针对一组合法格式和上游文档、节点
扫描的结果逐值比较。特殊浮点拼写及不完整的数字前缀可能与系统 `scanf` 不同。

## 扫码去重后再构造值

[收货扫码](examples/first_scan.xl)按第一次扫描登记数量和库位。扫描器重复发送 A17 时，
构建器放弃第二个键，调用方跳过整段明细，继续写下一个货号。

- 在 `TreeBuilder.startMapping()` 之后写入完整的键，再调用 `acceptKey()`。可以用
  `scalar` 写文本键，也可以在 `endSequence()` 或 `endMapping()` 之后检查复合键。
- 默认遇到重复键返回 `false`，该键已释放，接下来写入新的键或结束映射。
  返回 `true` 表示保留了键，需要继续写一个值。传入 `PARSE_ALLOW_DUPLICATE_KEYS`
  时允许重复键，每个已接受的键都要提供值。原有的键、值交替写入方式仍然可用。
- 没有完整的待检查键时抛出 `ValueError`，可继续使用构建器。接受后缺少值就结束映射会
  抛出 `ValueError` 并关闭构建器。生成原生键值对失败时抛出 `RuntimeError` 并释放待写入的树。
- 键值对由构建器保管，值写完才属于映射。绑定按锁定的 libfyaml 0.9.6 补齐键和值的
  父节点关系，关闭未完成的构建器时一并释放已经接受的键。

## 检测配置文件内容变化

[按内容更新线路](examples/config_changes.xl)依次接收三份配置，其中前两份相同。比较
`yaml.blake3(string.bytes(source))` 后只解析两次，输出 `north 2` 和 `west 3`。
摘要针对原始字节，注释、空格和换行改变也会产生不同输入。

- `yaml.blake3(data)` 接受字节串，`yaml.blake3File(path)` 按二进制读取文件，
  结果都是 32 字节的独立副本。文件名使用 UTF-8。文件接口以 16 KiB 分块读取，
  检查读取和关闭结果。它不使用上游的文件映射，文件名 `-` 按普通路径处理。
- `yaml.Blake3Hasher()` 适合分段处理。反复 `update(data)` 追加数据，`digest()`
  取得当前结果后可继续追加。`reset()` 清空输入并保留模式。`hash(data)` 和
  `hashFile(path)` 替换整个输入。打开、读取或关闭失败时抛出 `RuntimeError`，
  此时状态已重置。路径为空或含零字节时抛出 `ValueError`，不改变原有输入。
- `Blake3Hasher.keyed(key)` 接受 32 字节的密钥，`Blake3Hasher.forContext(context)`
  接受非空上下文字节。三种构造方式都可以指定 `backend` 和 `threads`。
  `yaml.blake3Backends()` 列出可用后端，空名称自动选择。线程数默认为 -1，关闭内部并行。
  0 由 SDK 选择，1 至 64 指定工作线程数。同一实例应由同一调用方顺序使用。
- 用完调用 `close()`。关闭后仍可使用先前的结果。测试使用
  [BLAKE3 公开测试向量](https://github.com/BLAKE3-team/BLAKE3/blob/master/test_vectors/test_vectors.json)
  的空输入和单字节输入，另测 128 KiB 分段读取、无效参数、文件出错与重试。

## 修改锚点前检查引用

[检查重试策略的影响](examples/anchor_impact.xl)里有两份同名的 `&retry` 策略。第一份影响
`/build` 和 `/test`。`/deploy` 使用第二份，因此没有列入结果。

- `doc.findAnchorByToken(node)` 用节点的标量令牌查询锚点。别名和同名普通文本都能查询。
  集合、没有标量令牌或找不到定义时返回 `null`。同一份输入有多个定义时，libfyaml 0.9.6
  选择令牌之前最近的一处。如果前面没有匹配定义，它可以回退到同名的最后一处。
  查询成功不能证明源文件里的先后顺序合法。
- `doc.aliasReferences(definition)` 按文档遍历顺序列出直接引用该定义的别名节点，
  包括用作映射键的别名。没有锚点或引用时返回空数组。比较依据是锚点身份，
  同名、内容相同的其他定义以及普通文本都不会混入。遍历时不展开别名，循环引用也会终止。
  路径形式的 `*retry/attempts` 需要另用 `resolveAlias()` 解析。
- 两个方法都要求节点来自当前文档。返回的节点借用原文档，结构编辑后或关闭文档后失效。
  若要保留结果，请提前保存 `path()` 等文本。改名或移除锚点后应重新查询。

## 在编辑器中定位校验错误

[校验订货数量](examples/check_quantity.xl)读取订单，在数量为零时生成一条 `Diagnostic`。
该例显示 `2,11 Quantity must be positive`，即第二行第十一列。`doc.diagnostic(node, message)`
以节点为定位依据，默认级别是 `FYET_ERROR`。返回值可在编辑或关闭文档后继续使用。

- 显示用的 `line` 和 `column` 从 1 开始。`startMark`、`endMark` 的行列和字节偏移从 0 开始。
  新建或修改过的节点可能只有上游重新生成的文本位置，请在编辑前采集原始范围。
- 可指定严重程度，或同时给出文件名与正数行列来重定位显示信息，比如
  `doc.diagnostic(field, "库位已满", yaml.FYET_WARNING, "orders.yaml", 40, 6)`。
  位置覆盖不改变节点标记。内存输入默认使用上游生成的名字，面向读者的文件名应显式指定。
- 消息长度为 1 到 4096 字节，文件名最多 1024 字节，都不能含零字节。百分号按字面保留，
  上游会去除消息末尾的换行。该方法不会向 `doc.diagnostics()` 的原始解析结果追加条目。
  如需带原文和指示符的格式化输出，可调用 `doc.report(...)`。

## 从文本开头读取内嵌 YAML

[调度记录](examples/dispatch_record.xl)读取记录开头的 `{dock: 东区, pallets: 6}`。
运行 `xl run examples/dispatch_record.xl` 得到 `东区 6 LOAD 09:30`，末尾指令里的时间保持原样。

`Document.flowPrefix(source, parserFlags)` 解析开头的流式值。若后面紧跟其他字段，
建议用 `{}`、`[]` 或引号明确边界，普通标量可能读到行尾。
`Document.blockPrefix(source, parserFlags)` 用于缩进块，读取至缩进回退的位置。
块末尾的换行计入已读字节。两者默认使用 YAML 1.2，返回文档和已消费的 UTF-8 字节数。

```xl
string source = "{city: 北京} DONE"
auto fields, used = yaml.Document.flowPrefix(source)
try
    if fields.valid() then
        string rest = string.slice(source, unicode.scalarIndex(source, used))
        assert rest == " DONE"
    else
        assert used == 0
        println(fields.errorMessage())
    end
finally
    fields.close()
end
```

`string.slice` 按字符截取，需先用 `unicode.scalarIndex` 转换字节偏移。
整段输入限 16 MiB，不接受内嵌零字节。语法出错时不要推进游标，可读取 `diagnostics()`。
文档独立持有输入副本，处理后调用 `close()`。
普通 `Document(source)` 仍要求输入恰好包含一份完整文档。

这里使用 libfyaml 0.9.6 解析器自带的读取器和流式、块式开关，关闭解析器前读取偏移。
两个模式开关依赖该版本的私有头文件。升级 SDK 时须重测截断输入、错误诊断和字节位置。

## 在一份文档里组合多棵子树

[装运清单](examples/shipment_manifest.xl) 在两份订单中分别选取 `/shipping`，
放到同一份清单的 `stops` 序列中。运行 `xl run examples/shipment_manifest.xl`，
读回清单得到 `B17 East West 10`。同级的内部备注留在原订单中。

- 在 `Writer.startDocument()` 和 `endDocument()` 之间，调用
  `writer.writeNode(document)` 写入根节点，或传入同一份文档的子节点。
  用 `document.requireNode(path)` 检查路径，避免把找不到的节点当成根。
  一次调用占用一个节点的位置，不会额外写入文档边界。返回后即可关闭源文档。
- 按目标文档的 YAML 选项写出。别名引用的锚点必须在所选子树里，
  且不能移除锚点。使用自定义标签时，在 `startDocument` 传入同名、同前缀的
  `TagDirective`，或明确用 `EMIT_STRIP_TAGS` 去掉标签。不同子树共享目标文档的
  锚点作用域，避免重名。无法满足这些条件时可以单独用 `TreeWriter` 输出各份记录。
- 预检遇到外部别名、错误的标签前缀或来源不符时，可更换节点再写。
  已开始写出后发生短写、回调抛错或遍历失败时关闭写入器并丢弃不完整的输出。
  回调不能重入写入器、编辑或关闭正在遍历的文档。
- 使用 0.9.6 的文档迭代器逐个发射正文事件，额外检查遍历错误和每次输出。
  上游 `fy_emit_body_node` 会将迭代失败和正常结束都视作没有下一事件。

## 连续输出文档和子树

[分发托盘记录](examples/split_load.xl)从两份货车清单各取一条托盘记录，去掉同级的内部字段。
两家承运人都用 `!c!`，但前缀不同。范例关闭每份源文档后，再逐条读回核对完整标签。

- `TreeWriter().write(doc)` 写出整份文档。要导出子树，先确认 `node` 非空，再调用
  `writer.write(doc, node)`。每次写入都使用独立的标签和版本指令，带有 `---`、`...` 及换行。
  默认使用块式 YAML，包括源文档为 JSON 的情况。可指定流式和注释选项，
  不能使用 JSON 输出模式、删除文档标记或省略结尾换行。
- 使用 `writer.finish()` 取回缓冲的文本。没有记录时得到空串。
  需要边写边发送时用 `TreeWriter(output=write)` 和 `finishOutput()`。
  回调必须返回实际收到的完整字节数。短写或抛出异常后只能关闭写入器，
  接收方可能已收到部分数据。回调中不能重入写入器，也不能关闭或编辑正在读取的文档。
- `node.emitDocument()` 单独导出一份含原文档指令的 YAML，分隔标记遵循输出选项。
  `node.emit()` 适合输出片段。导出独立文档时，引用的锚点必须在选中范围内。
  选择范围有误时不会向回调写入数据，可重新选取包含锚点的父节点。
  写入器不会从其他范围复制或展开别名。

## 沿用入库单的标签指令

[生成发货单](examples/dispatch_tags.xl)从入库单取得版本和标签指令，关闭原单据后构造
带 `!wh!dispatch` 和 `!wh!item` 标签的新树。导出后再读回，核对完整标签并输出 `A-17 to East`。

- `TreeBuilder(version=v, tags=[TagDirective("!wh!", "tag:example.org,2026:stock/")])`
  显式设置 YAML 版本和标签前缀。两项都可以省略。每份新树独立保存这些值，
  后续修改传入的版本、句柄或前缀不会改变已创建的树。
- `TreeBuilder.fromDirectives(state)` 接受 `doc.state()` 或文档开始事件上的非空状态。
  它沿用显式版本及非默认标签。新树有自己的文档边界、解析选项、锚点和源位置。
- 使用合法的 YAML 标签前缀。句柄可以是 `!`、`!!` 或两端带 `!` 的字母、数字及连字符组合。
  同一份配置中不允许重复。标签可用于集合和标量。未声明的命名句柄会使构建器关闭。

## 从业务数据直接构建文档树

[拣货清单](examples/pick_list.xl)把三条扫码记录写入同一个序列，生成文档后再补充装货口。货号里有冒号、井号和前导零。按双引号标量构建后，示例重新解析导出的 YAML 并逐项核对原文。

- `TreeBuilder()` 的 `startMapping`、`startSequence`、`scalar`、`alias` 和两个结束方法按事件顺序构造单棵树。集合使用块式或流式，`STYLE_ANY` 默认取块式。可指定锚点和默认标签句柄，例如 `!!str`。需要多文档流或输出回调时请用 `Writer`。
- 映射按键、值交替输入，复合键完整后再检查重复。默认拒绝重复键。需要保留重复项时传入 `PARSE_ALLOW_DUPLICATE_KEYS`。构建器直接连接节点，解析文本时的替换和自动解析别名等步骤不会自动运行。
- `finish()` 或 `Document(builder)` 结束构建并取走可编辑文档。文档不依赖构建器，也不保留应用传入的字符串指针。空文档、未闭合的集合、额外根节点、缺值或原生构建错误会使构建器关闭。可随时用 `close()` 放弃未完成的树。

## 按标签指令分拣记录

运行 [route_schema.xl](examples/route_schema.xl)，两份 YAML 文档都用 `!r!item` 标注记录。第一份的 `%TAG` 指向库存，第二份指向退货。程序只读事件，分别输出 `Stock R-02` 和 `Return T-17`。

- 在每个文档开始时保存 `event.documentState`。调用 `state.directiveFor(token)`，同时核对句柄和前缀，返回匹配指令的副本。可以传入标签或标签指令令牌。无句柄的完整标签、非标签令牌和没有匹配的指令返回 `null`。两份文档如声明了相同的绑定，都会匹配。
- 对标签令牌，`tagPrefix` 是展开后的前缀，`tagSuffix` 保留解码后的字节。完整标签如 `!<tag:shop.example,2026:item>` 前缀为空串。libfyaml 0.9.6 的 `fy_tag_token_tag` 将后缀存入 `prefix` 字段。绑定用展开文本减去后缀的字节长度，避免把后缀当作指令前缀，或在 `%00` 处截断。
- `event.documentImplicit` 只会在隐式文档起止处为真。原有的 `event.implicit` 也会标记块集合。开启 `yaml.PARSE_COMMENTS` 后，`event.comments` 返回主令牌的合并注释，保留行尾换行。锚点和标签的注释仍在各自令牌中。快照在关闭读取器后仍可读取。

## 导出配送计划

将 `XLANG_YAML_OUTPUT` 设为新文件路径，运行 `xl run examples/dispatch_plan.xl`。
[配送计划](examples/dispatch_plan.xl)把路线写入订单，导出后重新打开文件，确认三处站点并输出 `Dispatch D-17 via west`。

- `doc.emitFile(path, flags=EMIT_DEFAULT, overwrite=false)` 直接写出文档，默认以独占创建方式打开文件。若文件已存在，打开失败，原文件保持不变。
- 路径必须非空且不能包含 NUL。Windows 使用 UTF-8 路径和宽字符文件接口。两端均使用二进制写入。可以传入和 `emit` 相同的普通格式选项，例如 `EMIT_DEFAULT | EMIT_MODE_JSON_COMPACT`。
- 指定 `overwrite=true` 会在打开已有文件时截断它。打开失败、写入失败、刷新或关闭失败会抛出 `RuntimeError`。写入中断可能留下部分内容，需要原子替换时应先写到新文件。
- 输出不会接管文档或使已借用的节点失效。文档关闭后无法继续写出。需要自己管理输出位置时可用 `emitTo` 接收字节块。

## 在终端复核拣货差额

[拣货复核](examples/review_picks.xl)对照计划数与实际拣货数，只列出需要复核的货位。
A17 已拣齐，B03 还差两件。将输出重定向到文件时会得到一行 `B03: 2`。

- `doc.display(fd=1, flags=0, extraFlags=EXTRA_COLOR_AUTO)` 使用 libfyaml 默认展示方式。
  标准输出的编号为 1，标准错误为 2。调用时复制阻塞描述符，完成后刷新并关闭副本。
  别和未刷新的文本输出混用。
- `flags` 接受普通发射选项，例如 `EMIT_MODE_BLOCK`。默认 0 按 SDK 展示规则处理。
  自动配色检查实际目标是否为终端。也可用 `EXTRA_COLOR_NONE` 始终禁用颜色，
  或用 `EXTRA_COLOR_FORCE` 强制写出 ANSI 序列，后者适用于支持 ANSI 的查看器。
- `EXTRA_VISIBLE_WS` 仅在配色开启时生效。它用 ␣ 显示缩进，用 · 显示间隔，
  用 ↓ 标出换行。此时输出只供查看。机器读取的文件和管道仍请使用 `emitFile`
  或 `emitFd`。展示时不允许通过额外标志更换目标描述符。

## 用管道转换清单

[清单转换器](examples/manifest_pipe.xl)从标准输入逐份读取发货单，把每份含有
`dock` 和 `units` 的清单按单行 JSON 写到标准输出。下面的命令在包目录运行。

```powershell
@('dock: A17', 'units: 24', '---', 'dock: B03', 'units: 8') | xl run examples/manifest_pipe.xl
```

```jsonl
{"dock": "A17", "units": 24}
{"dock": "B03", "units": 8}
```

- `Reader.fromFd(fd, parserFlags=0)` 和 `reader.resetFd(fd)` 从当前偏移开始读。
  切换失败时旧输入仍可读取。文件名自动判断不适用于描述符，需强制 JSON 时传
  `PARSE_JSON_FORCE`。读取器可能预读后面的数据。读到管道结尾需要发送方关闭写端。
- `doc.emitFd(fd, flags=EMIT_DEFAULT)` 从当前位置写出并刷新，不截断文件。
  追加位置由文件的打开模式决定。部分写入、刷新和关闭错误可能留下不完整的输出。
- 传入有效的阻塞描述符。两端都复制描述符，关闭副本时原描述符仍由调用方管理。
  副本与原描述符共享文件位置，切换前先刷新已有写缓冲区，避免并发读写或混用缓冲区。
  Windows 使用绑定所链接的 C 运行库的文件描述符，如 0 和 1。不要传 Win32 HANDLE
  或另一个运行库的私有编号。Linux 拒绝非阻塞描述符，写已断开的管道需由宿主处理 SIGPIPE。
- 绑定使用二进制流适配 `fy_parser_set_input_fd` 和 `fy_emit_document_to_fd` 的场景。
  0.9.6 的描述符输入可能从文件起点映射并接管关闭，原生测试禁用映射和缓冲，
  对照相同偏移上的事件、标量字节和写出结果。文件描述符出错时可捕获 `RuntimeError`。
  负数和超出 C int 的编号会抛出 `ValueError`。

## 从文件读取多份文档

[路线清单](examples/route_files.xl)逐份读取[两条路线](examples/route_files.yaml)。把 `XLANG_YAML_ROUTES` 设为该 YAML 文件的路径，运行范例会输出每个分区的停靠点数和总计 `Routes 2 stops 5`。不需要把完整文件读入 xlang 字符串。

[验收送货文件](examples/incoming_files.xl)在临时目录创建两份正确的清单和一份后缀为
`.json`、实际内容为 YAML 的清单。读取器拒收格式不符的清单，然后继续处理下一份，
输出 `24 accepted, review return.json`。

- 从 2.50.0 起，默认的 `PARSE_JSON_AUTO` 遵循 libfyaml 0.9.6 的文件名规则。
  最后一个后缀恰好是小写 `.json` 时使用 JSON 解析器。`.JSON` 和 `.json.yaml` 使用 YAML。
  旧版若借用 `.json` 文件名保存 YAML，可显式传入 `PARSE_JSON_NONE` 继续按 YAML 读取。
- `resetFile` 每次根据新文件名重新判断。切换到字符串或输入回调后，自动模式按 YAML 读取。
  `PARSE_JSON_FORCE` 和 `PARSE_JSON_NONE` 在切换输入时始终保留。
  诊断文本由 SDK 产生，某些 JSON 扫描错误只提供原因。批量处理时请另存对应的文件名。
- `Reader.fromFile(path, parserFlags=0)` 按二进制只读方式打开文件，Windows 路径按 UTF-8 转为宽字符。路径必须非空且不能包含 NUL。短横线是普通文件名。
- `reader.resetFile(path)` 沿用解析选项及诊断日志。文件无法打开时抛出 `RuntimeError`，原输入和读取进度不变。文件中的格式错误在实际读取时通过 `ValueError` 报告。令牌游标仍在使用时请先关闭游标。
- 文件由读取器持有，切换到另一份输入或关闭读取器时释放。已返回的文档可以继续使用。请逐份关闭不再需要的文档，最后关闭读取器。请勿在读取期间改写源文件。

## 并行检查多份清单

[清单分拣](examples/inspect_manifests.xl)一次读入三份清单，按输入位置找出格式错误的西区清单，并合计其余两份的 19 件货物。

[收货进度](examples/manifest_progress.xl)把加急清单交给后台线程，同时解析三份普通清单。
每处理一份就查看加急件是否可以提前入账，最后汇总两次进度采样。
四份清单中一份格式有误，三份合计 24 件。输出 `4 checked, 1 rejected, 24 units`。

- `job.ready(spins=0)` 只查看结果是否已准备好。默认立即返回，指定 1 到 4096
  时最多执行相应次数的 CPU 暂停提示后再检查。次数没有时间单位。持续等待时请用
  `finish()`，避免反复空转。结果就绪后仍占用线程，取走或关闭后再查询会抛出异常。
- `pool.takeCompleted()` 返回自上次采样以来完成的解析次数，初次从建池时计数。
  包含同步批次、异步任务、无效文档和已丢弃的任务，未获得线程的提交不计入。
  这是工作进度，业务统计还应检查返回文档的 `valid()`。
- 进度只供一个控制线程采集。SDK 先读取再扣除该数，期间新增的计数留在下次采样。
  在最后一个任务结束后再读一次可计入尾批。关闭池后仍能查询和取走已提交的任务，
  不能再向原池取数。

- `ParserPool(threads)` 创建 1 到 64 个 libfyaml 工作线程。请在同一调用线程管理池和任务。工作线程只使用独立的解析器、诊断对象和输入副本。
- `parseAll(sources, parserFlags)` 每批至多处理 64 份，调用线程也参加。返回文档数组的长度和顺序与输入一致。格式错误只影响相应的文档，先用 `valid()` 判断，再读 `errorMessage()` 或 `diagnostics()`。单份超过 16 MiB 会抛出 `ValueError`。
- `trySubmit(source, parserFlags)` 可提交一份后台任务。每个任务直到 `finish()` 或 `close()` 才归还线程。没有可用线程时返回 `null`。用 `full()` 和 `hasReservations()` 查询占用情况。所有线程都被占用时，`parseAll` 仍可由调用线程完成。
- `finish()` 等待并取回一次结果，`close()` 等待并丢弃结果。关闭池会拒绝新任务，已提交的任务仍可取回。返回的每份文档独立拥有输入和诊断，请在处理后分别关闭。

### 在同一批中检查 YAML 和严格 JSON

[混合收货](examples/intake_formats.xl)同时读取手工填写的 YAML 和扫码设备产生的 JSON。
运行 `xl run examples/intake_formats.xl` 可看到 `30 units, review terminal.json`。
终端发送的 `units: 17` 是合法的 YAML，但未满足该文件的 JSON 要求。

`parseMixed(sources, flags, policy, minWorkerBytes)` 接受同样长度的字符串数组和 `array<c_uint>`。
每个位置单独指定规则，例如 `PARSE_DEFAULT_VERSION_1_2` 或 `PARSE_JSON_FORCE`。
每批最多 64 份，返回顺序与输入一致。无可用线程时调用线程仍可完成这批工作。

| 调度选项 | 行为 |
| --- | --- |
| `POOL_SHARED`（默认） | 调用线程与工作线程共同从队列领取下一份输入。 |
| `POOL_LARGEST_FIRST` | 同批优先提交较长的输入，等长时保持原次序。 |
| `POOL_THRESHOLD` | 小于 `minWorkerBytes` 的输入留给调用线程，其余允许交给工作线程。 |

阈值按 UTF-8 字节计算，默认 0，上限为 16 MiB。仅 `POOL_THRESHOLD` 接受非零阈值。
调度选项不保证各项的完成顺序。逐项检查 `valid()` 并在使用后关闭每份文档和线程池。

## 在多份输入之间共用诊断日志

[检查出货单](examples/inspect_shipments.xl)逐份读取三份 YAML，关闭每个读取器后仍可获取出错的行。第二份的箱数列表格式有误，最后报告一份退回。范例不需要外部文件。

- [路线容量检查](examples/route_limits.xl) 用 `reader.logEvent(message, part=FYEP_VALUE, severity=FYET_WARNING)` 标注容量为零的项，默认从 `reader.diagnostics()` 取回行列。还可以选 `FYEP_TAG` 或 `FYEP_ANCHOR`。锚点位置从 & 后的名称起算。事件报告保留之前的错误状态，可继续检查后续项。
- `reader.logToken(message, severity=FYET_WARNING)` 在当前扫描令牌上报告，可重复使用同一令牌。与单独输出的 `reportToken` 使用不同的上游入口。报告错误级别时，解析器会进入失败状态。继续处理新输入前请重置读取器，使用共享日志时还应重置日志的错误状态。
- 绑定日志后，以上两种报告改为通过 `log.takeOutput()` 读取带原文的文本。另可用 `reader.logMessage(message, severity=FYET_INFO)` 写普通消息，这个入口需要绑定日志并遵循日志级别。消息按字面量处理，须为 1 到 4096 个 UTF-8 字节且不含 NUL。没有当前位置、令牌游标仍打开或读取器已失败时不能标注。日志缓存分配失败会在 `takeOutput()` 时报告。
- `reader.setDiagnosticLog(log)` 将解析器的诊断发到 `DiagnosticLog`。这是 libfyaml 的格式化输出模式。位置、错误消息和原文可能分多次到达。需要 `reader.diagnostics()` 的结构化记录时请保留默认设置，或先调用 `reader.setDiagnosticLog(null)` 再重置输入。读入错误仍会抛出 `ValueError`。
- `writer.setDiagnosticLog(log)` 让发射器使用相同设置。两个对象的 `diagnosticLog()` 在未绑定时返回空值，绑定后返回共享同一日志的独立句柄。当前句柄关闭、替换或解绑后，其他持有者仍可使用日志。读取器重置输入时保留绑定。
- `log.takeOutput()` 取出并清空格式化文本。缓冲分配失败时丢弃不完整的文本并报告错误，下一批仍可继续。手动调用 `log.write()` 和 `log.raw()` 的返回值独立。处理下一份输入前调用 `log.reset()` 清除错误状态，尚未取出的文本仍保留。
- 共享句柄使用相同的级别、模块过滤、错误标志和缓冲区。请顺序使用，不要从回调中重入同一个读取器或写入器。参见[读取器切换](test/parser_log.xl)和[写入器移交](test/emitter_log.xl)。

## 清单里的标签和行号

[清单检查](examples/manifest_audit.xl) 检查显式文档边界和任务列表的完整标签，再用起止令牌定位任务所在的行。输出 `!ci!steps lines 3 through 7`。令牌记录的行、列从零开始，向读者展示时加一。

- `Document.hasExplicitStart()` 和 `hasExplicitEnd()` 分别检查 `---` 和 `...`。`hasDirectives()` 保留上游语义，参与解析的内置指令也计入。要判断源文件是否显式声明版本或标签，请读取 `state()` 的 `versionExplicit`、`tagsExplicit`。
- `tagDirectives()` 返回按上游顺序复制的句柄、前缀和默认标记。`directiveTokens()` 返回令牌快照，可查源位置和注释。默认指令可以没有实际源位置。快照在修改或关闭文档后仍能读取。
- `Node.startToken()` 和 `endToken()` 用于定位集合的边界。标量的两端对应同一个源令牌，没有对应令牌时返回 `null`。`scalarStyle()` 读取标量令牌风格，可通过 `yaml.nodeStyleFromScalar` 转为节点风格。
- `tagByteLength()` 给出展开后标签的字节数，无标签时为零。需要区分解码后的零字节时，请使用 `tagToken()` 的 `text`、`tagSuffix`、`tagShort`。例如 `!p!part%00key` 的后缀共八字节，包含中间的零字节。参见[标签测试](test/tag_spans.xl)和[边界测试](test/document_bounds.xl)。

## 从应用数据生成配置

[任务配置](examples/job_manifest.xl) 把参数和环境变量写入新文档，再解析生成结果。运行 `xl run examples/job_manifest.xl` 可以看到 `BATCH` 的前导零、`DRY_RUN` 的文本类型和带方括号的单个参数都保留下来。

```xl
auto doc = yaml.Document()
doc.replaceRootValue(yaml.Value.mapping())
doc.addEntry("", "args", yaml.Value.sequence())
doc.appendValue("/args", yaml.Value.text("[blue, green]"))
doc.insertValue("/args", 0, yaml.Value.text("--label"))
doc.addEntry("", "name", yaml.Value.text("nightly: west"), true)
println(doc.emit())
doc.close()
```

`Value.text`、`Value.mapping` 和 `Value.sequence` 是可重复使用的构造参数。每次写入都创建独立节点。文本键和值按字节复制，使用双引号样式，单项上限为 16 MiB，拒绝内嵌 NUL。`addEntry` 默认添加到映射末尾，末参 `true` 表示插到开头。重名键抛出 `ValueError`。序列位置从 0 起，可以插到当前长度处。写入成功后需重新获取节点引用，失败时原引用仍然有效。

需要解析 YAML 片段或替换已有键时，使用 `replaceRoot`、`append`、`insert` 和 `setEntry`。例如把 `[a, b]` 作为片段传给 `append` 会得到子序列，把同样的内容传给 `Value.text` 会得到一项字符串。

## 节点元数据

[路由评审](examples/route_owners.xl) 给两个路由节点分别标注负责团队，在遍历时列出路径和团队。标注只保存在内存中，输出的 YAML 保持原样。

- `Node.setMetadata(text)` 保存一段不超过 16 MiB 的文本，允许空字符串与内嵌零字节。重复调用替换原值，分配失败时保留旧值。`Node.metadata()` 返回独立快照，没有标注时返回 `null`。
- `Node.clearMetadata()` 清除当前节点的标注，`Document.clearMetadata()` 清除整棵树上包括映射键在内的所有标注。之后仍可再次写入。遍历或排序回调中只允许读取。
- 元数据跟随原生节点，删除节点、替换标注或关闭文档都会释放对应内存。复制文档和子树不会复制标注。追加序列项保留已有节点的标注，重新查询节点即可读取。通过副本提交的操作会替换整棵树，例如用 `setValue` 覆盖已有键，此时未修改的兄弟节点也会失去标注。需要跨编辑保存的信息请另存。

## 共用配置和别名

[共用重试策略](examples/share_retry.xl) 在策略上设置锚点，给 API 和后台任务各加一个别名。修改策略后，范例重新解析输出，确认两个服务都读到了新次数。

- `Value.alias("retry")` 接受不带星号的名称。要引用外部配置，优先使用已命名的锚点。使用 `Value.text("*retry")` 则会写入一段普通文本。
- `node.referenceValue()` 优先使用节点自己的锚点，没有锚点时使用绝对路径。`node.referenceValue(base)` 可以从同一文档中带锚的祖先生成相对引用。例中若策略带有锚点 `retry`，从策略引用其 `attempts` 会生成 `*retry/attempts`。路径引用依赖 libfyaml 的扩展，其他 YAML 工具可能只把路径当成锚点名。
- 返回的 `Value` 仅保存别名文本，关闭源文档后仍可使用。每次写入在目标文档重新解析名称，所以跨文档使用时应先定义对应的锚点。后续移动节点、移除锚点、改变序列索引都可能改变引用的含义。建议使用唯一锚点，完成编辑后检查 `resolveAlias()`。
- `addEntry`、`setValue`、`insertValue` 和 `appendValue` 写入别名时要求目标已经出现。找不到目标、目标包含插入位置、目标在该位置之后或即将被替换、名称含空白或流式分隔符、尝试用别名替换根都会抛出 `ValueError`，原来的节点引用仍可用。检查顺序可能遍历整棵树，不会分析已有别名构成的整张引用图。

## 更新映射与父节点

[迁移配置](examples/migrate_config.xl) 用 `renameEntry(path, oldKey, newKey)` 把 `port` 改成 `listenPort`，保留原位置和值。两个键按文本处理，空格、冒号和井号会保留。旧键不存在或新旧名称相同时返回 false，原来的节点仍可读取。

`replaceKeyAt(path, index, source)` 按从零开始的位置替换映射键，`source` 是 YAML 片段，可用 `[east, 42]` 等复合键。两种操作均拒绝重复键以及键内含有锚或别名的替换，失败时抛出 `ValueError`。替换键时旧键上的标签、样式和注释不会转移到新键。libfyaml 0.9.6 的 `fy_node_pair_set_key` 不设置新键的父节点，因此成功时会复制整棵树以重建父子关系。请重新查询节点。原生节点的元数据不会复制。

[更新部署目标](examples/deploy_override.xl) 使用 `setValue(path, key, value)` 保存版本标签，标签中的 `#` 按原文保留。使用 `setEntry(path, key, source)` 解析部署区域列表，读取第二个区域的路径 `/deploy/targets/1`。

`setValue` 把键当作文本。键存在时替换原位置的值，键缺失时追加。`setEntry` 接受 YAML 片段，也支持复合键。成功后请重新获取节点，旧引用将失效。两种方式都可以用来替换已有值。

在 libfyaml 0.9.6 中，`fy_node_pair_set_value` 不会为替换节点设置父节点。绑定先修改副本，再复制一次来恢复各级父节点，两个步骤都成功后才切换文档。这使替换已有值所需的时间和临时内存随整棵树增大。批量构造新配置时，可用 `addEntry` 添加新键，或使用 `Writer` 依次输出事件。

## 预读与回退

[分配工位](examples/workers.xl) 用 `itemCount()` 计算一层任务的个数。映射按键值对计数。
计数需要提前扫描，再恢复原位置，耗时随子树规模增加。遇到驱动不能计数的别名返回
`-1`，可以继续逐个读取。语法错误会抛出异常，需要重置输入。

- `peekEvent()` 复制下一个事件，重复预读不推进位置。`skipNext()` 直接跳过下一个标量或集合，
  遇到别名、边界或流末尾返回 false。若已用 `nextEvent()` 取出开始事件，应调用 `skipSubtree()`。
- 读到映射或序列的开始事件后，可以调用 `checkpoint()` 保留一个回退点。
  `rollback()` 恢复当时的开始事件并释放回退点，可再取子树或继续读取子项。
  `releaseCheckpoint()` 只释放回退点，读取位置不变。读到文档结束、重置或关闭也会清理它。
- 回调输入和流式别名解析不支持回退，`checkpoint()` 返回 false，`itemCount()` 抛出异常。
  预读可能调用输入函数补充数据。输入函数内不能重入读取器。
- `parserMode()`、`isYaml()` 和 `isJson()` 返回 SDK 当前识别的模式。用 `modeIsYaml(mode)` 判断
  保存的模式值。不同文档的 YAML 版本可能不同。

## 只读取指定分支

运行 `xl run examples/region.xl`，从多个地区的部署配置中选出西区，依次打印 `west api`、`west cache` 和 `west mail`。程序只为西区构建文档，在关闭读取器后访问其中的服务列表。找到目标就返回的场景会留下未校验的后续内容。需要校验整条流时，应继续读到流结束。

用 `Reader.nextEvent()` 读到标量、别名、映射开始或序列开始后，可选择以下操作。

- `takeSubtree()` 消耗当前节点和它的所有子节点，返回一个独立持有输入的 `Document`。保留标签声明和子树内部的锚点。外部锚点不会一并复制，指向它们的别名仍是别名。
- `skipSubtree()` 跳过同样的范围，检查流的语法，不建树，也不检查重复键或解析别名。两种操作都停在下一个事件之前，原事件快照仍可使用。
- 字符串输入按整份源文本保活。只取一个小分支也可能延长原字符串副本的生命周期。处理大输入时可以提供 `Input` 回调，每次返回的字节数应小于等于传入的容量。

同一事件只能消费一次。在集合结束或文档边界等位置调用会抛出 `RuntimeError`，不会推进读取器。输入或构建失败后用 `reset` 切换到新输入。逐事件读取不能和 `stepDocument`、`nextDocument`、`compose` 等模式交替使用。

## 按路径读取事件

运行 `xl run examples/replicas.xl`，检查两份部署清单中低于最少副本数的服务。示例按文档序号和路径定位，
会输出第 1 份的 `/services/1/replicas` 和第 2 份的 `/services/0/replicas`。输入中的副本数应为整数字符串。

`Reader.compose(visit)` 同步调用 `func(PathEvent, PathContext) as bool`。返回 `true` 继续，返回 `false` 立即停止并使
`compose` 返回 `false`。读完返回 `true`。语法错误或不能表示路径时抛出 `ValueError`，回调异常传回调用者。
结束、停止或失败后，再读前须 `reset()`。禁止在回调中关闭、重置或递归读取同一个读取器，可使用另一个读取器。

[在界面刷新间隙统计箱数](examples/manifest_slices.xl)用 `reader.composeBatch(4, visit)`
分批处理清单，忽略历史记录，合计当前两份清单的 12 箱。每次调用可以换一个访问函数。

- 每批消费至多 `maxEvents` 个底层解析事件，取值 1 到 2147483647。集合中被跳过的事件也计入预算，
  因此某一批可能没有回调。事件数不限制单个标量的字节数或读取耗时。
- 返回 `COMPOSE_MORE` 时继续调用，路径状态和跳过深度会保留。回调返回 `PATH_STOP` 时得到
  `COMPOSE_STOPPED`，正常结束得到 `COMPOSE_FINISHED`。停止、出错或读完后用 `reset` 更换输入。
- 每个 `PathContext` 只在当前回调有效。暂停后可以重置或关闭读取器，回调内不能重入。
  默认按原始解析事件分批。启用 `PARSE_RESOLVE_DOCUMENT` 后，预算按展开别名后的事件计算。
  读取器在返回文档开始事件之前会完整读取并解析该文档，暂停期间持有当前文档。
  因此即使预算为 1，也不能限制单次读取的输入字节数、耗时或内存。

[按装箱模板合计件数](examples/load_templates.xl)跳过模板定义的子节点，并在装货清单中
读取两份模板引用和一份临时箱单。每次最多推进 3 个事件，最终合计 3 箱 29 件。
一份文档回放结束后，读取器释放该文档，再开始读取下一份。回调内的 `PathContext`
不能跨批次保留。提前停止、回调抛错、重置或关闭都会清理回放状态。

[选择配送路线](examples/dispatch_route.xl)使用 `Reader.composeControlled(visit)` 跳过历史记录，读取后面的当前订单。
访问器签名为 `func(PathEvent, PathContext) as int`。

| 返回值 | 后续行为 |
|---|---|
| `PATH_CONTINUE` | 接收下一个事件 |
| `PATH_STOP` | 提前停止，方法返回 `false` |
| `PATH_SKIP_CHILDREN` | 仅用于映射或序列的开始事件。跳过内部回调，下一次收到匹配的结束事件 |

其他返回值、在标量或结束事件上请求跳过都会抛出 `ValueError`。跳过只减少传给访问器的事件和快照。
被跳过的内容仍需通过解析，语法错误照常报告。启用 `PARSE_RESOLVE_DOCUMENT` 后，后续别名仍能引用跳过部分的锚点。
libfyaml 0.9.6 的 `fy_composer_return_is_ok` 只接受继续或停止，因此绑定层记录嵌套深度，并在结束事件恢复回调。

- `PathEvent` 是可保存的快照。`event` 是当前事件，`key` 和 `keyTag` 保存映射键及其标签令牌。`text` 是 SDK 路径文本，
  `component` 是当前值的键文本或下标，`index` 从零开始，非序列成员为 -1。`depth` 包括集合本身。
- `inKey`、`inValue`、`inMapping`、`inSequence`、`atRoot`、`collectionRoot` 分别判断键、值、映射、序列、根和集合边界。
  例如 `/.key(name)` 是读键，`/name` 是读值。集合边界可能以斜杠结尾。复杂键内部的 `outerPath` 指向外层路径，
  该键对应的值会标记 `complexKey`，`component` 保存流式 YAML 表示。路径供显示，含斜杠或空键时不可用作唯一 ID。
  SDK 文本接口无法表达转义的零字节键，这时请用 `nextEvent()` 获取完整令牌。
- `PathContext` 只在这一次回调中有效。`rootData()` 对应整个流，`lastData()` 对应最内层集合，`ownerData()` 对应
  包含当前成员的集合，`parentData()` 在根处回退到流数据，`keyData()` 对应映射键值对。用 `setRootData()`、
  `setLastData()`、`setOwnerData()`、`setParentData()` 和 `setKeyData()` 存入有符号 32 位整数。
  无对应槽时读取为 0、写入无效。新集合与新键从 0 开始，可用整数索引回调自己持有的数据。
- 默认使用流式事件，保留别名，只为复杂键构造临时文档。设置 `PARSE_RESOLVE_DOCUMENT` 时，SDK 逐份建树，
  解析别名并回放文档，内存开销和发现错误的时机相应变化。锁定版本没有实现跳过子树的返回码，适配层仅开放继续和停止。

## 读取途中预览订单

[按仓库选单](examples/route_preview.xl)处理多文档订单流。每份订单先写仓库，再列货物。读到仓库后就能跳过其他仓库的订单，东仓的订单继续读到末尾。跳过期间仍检查输入语法。

- `stepDocument()` 后可用 `previewDocument()` 获取独立副本。根尚未读到、跳过或取走文档之后返回 `null`。序列只包含已经结束的元素，映射只包含键和值都已读完的条目。尚未闭合的嵌套集合不会提前出现在父节点中。
- 预览不推进读取器。完整文档也可预览，再用 `takeDocument()` 取得原件。副本可以单独修改、关闭，读取器重置或关闭之后仍可用。每次都要复制已有的树，宜在需要作出筛选决定时调用。
- 如果只需要一次读完一份文档，可以用 `nextBuiltDocument()` 强制使用解析器的内建构建器，即使指定 `PARSE_PREFER_RECURSIVE` 也走这条路径。到末尾返回 `null`。不同读取模式之间需要先 `reset`。
- 原生预览适配只在编译时使用锁定的 libfyaml 0.9.6 内部头文件。上游在预览时临时把未完成的根挂在文档上，适配层复制后会恢复原有归属，包括复制失败的情况。升级 SDK 需重新核对这项行为。

## 逐事件筛选文档

`examples/select_manifest.xl` 读取约定首键为 `stage` 的部署清单，遇到非生产环境就跳过余下内容，只为生产环境服务读取完整文档。输入结构没有固定首键时，可用 `nextDocument()` 逐份查询。

- `Reader.stepDocument()` 消费一个原生事件，同时构造当前文档，返回可独立保存的事件快照。流结束事件之后再读返回 `null`。每个输入只使用一种读取模式，切换前请 `reset()`。
- `buildingDocument()` 表示已经开始但尚未结束。`documentReady()` 在文档结束事件之后变为真。此时必须取走或跳过文档才能继续逐步读取。`takeDocument()` 只接收完整的树，不能重复领取。
- `finishDocument()` 可以从头读、接着当前进度读完或取走已完成的文档。到达流末尾返回 `null`。所得树可在读取器重置或关闭后继续使用，使用完请关闭。
- `skipDocument()` 丢弃已构建部分并扫描到文档结束。尾部仍检查语法和输入错误，但不再建树或检查重复键等依赖树的约束。无当前文档时抛出 `RuntimeError`。解析失败后可用 `diagnostics()` 检查原因，重置输入后再读。

## 多文档清单与遍历

`examples/manifests.xl` 逐份读取服务配置，输出各服务使用的镜像，并统计服务和镜像数量。输入既可以是字符串，也可以是按需返回字节的回调。

- `Reader.nextDocument()` 在流结束时返回 `null`。当前文档格式错误时抛出 `ValueError`，可查看 `diagnostics()`。读取文档、读取事件、扫描令牌和直接格式化各自使用独立模式，调用 `reset` 后可以切换。读取器重置或关闭后，已返回的文档仍可修改、复制和发射。字符串输入会保留到最后一个共享其内容的文档或副本关闭。对大文件应及时关闭处理完的文档。
- `Document.walkNodes(visit)` 和 `Node.walkNodes(visit)` 按前序访问根、集合、键和值。别名节点只访问一次。回调返回 `true` 继续，返回 `false` 提前停止，外层调用相应返回是否遍历完成。保留的节点遵循普通节点的失效规则。
- `walkEvents(visit, scope)` 从当前树回放事件快照。文档默认使用 `REPLAY_STREAM`，含流和文档边界。子树默认使用 `REPLAY_BODY`，只含节点事件。也可指定 `REPLAY_DOCUMENT`，包含文档起止。树上重新生成的事件不保证保留读入时的全部位置和排版。要获取原始标记请用 `Reader.nextEvent()`。
- `yaml.walkStream([first, second], visit)` 为多份文档生成一组流边界。进入回调前固定文档列表。遍历期间可以递归只读访问，编辑或关闭参与遍历的文档会抛出 `RuntimeError`。回调异常向上传递，并释放当前事件及迭代器。
- `Node.emitFragmentTo(output, emitterFlags=EMIT_DEFAULT, extraFlags=0)` 用 `fy_emit_node` 直接分块写出节点片段。可在 [装箱备注](examples/packing_note.xl) 中看到如何组合两段配置。输出不添加文档边界或指令，片段中的别名或缩写标签仍可能需要外围文档提供锚点或指令。需要独立文档时用 `emitDocument()`。
- 回调只在调用期间借用 `OutputChunk`，返回实际写入的字节数。短写或负值会停止转发并抛出 `ValueError`，回调抛出的异常原样传出。失败前已交给接收方的字节不会撤回。回调期间可以读取源文档，不能修改或关闭它。持续输出的 `Writer` 在原生发射器销毁时释放回调引用，缓冲模式仍由 SDK 回收内部缓冲区。
- `Document.emitTo(output)` 和 `Node.emitTo(output)` 将回放事件交给解析器和输出器，按块调用下方的 `Output` 回调。输出失败前的已写字节可能留在接收方。

## 逐个令牌读取与复用

`Reader.nextTokenCursor()` 在扫描模式下读取一个令牌。与 `nextToken()` 可交替使用。游标有 `kind`、`startMark` 和 `endMark`。`snapshot()` 按需复制完整令牌。扫描下一项或重置前先 `close()` 当前游标。提前关闭读取器时，当前游标继续有效，最后一个游标关闭后释放输入和原生解析器。

- `peekChunk()` 查看当前解码片段，`nextChunk()` 读取并前进，到末尾返回 `null`。`read(n)` 最多读取 n 个字节，结束时返回空字节串。`advance(n)` 返回实际跳过的字节数。这些长度按解码后的内容计算，可能跨过转义、折行及多个 UTF-8 字节。`examples/lengths.xl` 只用固定大小的缓冲区统计最长标量。
- `getByte()`、`peekByte()` 和 `ungetByte()` 操作字节。上游只允许回推一个 ASCII 字节。先读出回推或预读的字节，再用分块接口。`getCodePoint()`、`peekCodePoint()` 和 `ungetCodePoint()` 操作 Unicode 码点。末尾返回 `-1`，已有回推值时再次回推返回 `false`。在字节与码点间切换前调用 `rewind()`。
- `Reader.reset(source)` 或 `reset(input)` 保留解析选项，清除上一次输入、诊断和读模式。完整流结束后复用原生解析器，中断或出错后重新建立解析器，避免未闭合的流式集合影响下一份输入。`diagnostics()` 复制 libfyaml 收集的级别、模块、消息、文件名、行列和可选令牌位置。读取回调抛出的异常仍由调用者捕获。

## 随排班表一起关闭线路文件

[排班交接](examples/shift_routes.xl)把两份线路文件交给同一张排班表管理。
西线增加一趟后，两线合计 9 趟。关闭排班表时两份原文件一起关闭，
另存的西线副本仍能读出 4 趟。

- `parent.adopt(child)` 管理独立的文档。两棵树仍然分别编辑、查询和输出。
  需要把内容合到一份文件时，使用 `mergeAt` 或 `appendNode`。
- 同一份文档只能有一个父文档。重复接管、自身接管、循环和无效文档抛出
  `ValueError`。保留子文档的引用也会保留父文档。可以提前关闭某个子文档。
- 显式调用 `close()` 会关闭该文档和所有后代。任意后代正在遍历或排序时，
  此次关闭会在释放任何文档之前抛出 `RuntimeError`。回调结束后可以重试。
  需要独立保存的内容请先用 `copy()` 或 `copyDocument()` 复制。
- 编辑可能替换底层树。适配层在关闭时才将各棵最终的树交给 libfyaml，
  释放所有节点后再释放各自的输入缓冲区和诊断信息。

## 文档操作

- `yaml.parse(source)` 解析一个文档。解析失败抛出 `ValueError`。
- `yaml.Document(source)` 保留解析结果。`valid()` 为假时可读取 `errorMessage()`、`errorLine()` 和 `errorColumn()`。
- `kind(path)`、`count(path)` 和 `scalar(path)` 按上游路径语法读取节点。空路径表示根节点。`scalar` 返回长度明确的 UTF-8 文本，路径不存在或节点类型不匹配时返回 `null`。
- `emit(flags)` 输出文档。默认保留别名。单文档输入限 16 MiB，语法深度由上游解析器校验。

`Document()` 创建空文档。使用 `replaceRoot`、`insert`、`append` 和
`setEntry` 写入 YAML 片段。映射键也用 YAML 表达，因而支持序列等复合键。
`removeAt` 和 `removeEntry` 删除已有项，项不存在时返回 `false`。
`style`、`tag`、`anchor` 和 `aliasPath` 读取节点元数据。
`setTag` 和 `setAnchor` 设置元数据，`resolve` 展开别名和合并键。

## 读取复合键和文本键

[冷链分拣](examples/dispatch_zone.xl) 用订单中的地区和温层组成查询键。通过
`valueFor` 选中路线，再用 `simpleScalar("lane/name")` 读取含斜线的字段。预期输出
`East cold orders use dock 3`。

- `valueFor` 和 `keyFor` 接受 YAML 表达式或另一个文档中的节点，分别返回目标映射中的值和键。
  查询文档可以随后关闭，返回节点仍依赖目标文档。目标树结构发生变化后需要重新查询。
- `simpleValue` 按字面文本匹配键。`simpleScalar` 复制标量并保留零字节，返回值可在关闭文档后使用。
  没有匹配或值为集合时返回 null，空字符串保留原值。需要索引和完整键值对时可用 `lookupSimple`。
- `nullValue()` 查询 YAML 的空键。`collectionEmpty()` 只检查当前映射或序列是否有元素，
  包含空字符串的单项序列仍有一个元素。对标量调用会抛出 `ValueError`。

## 自定义配置比较

运行 [请求头配置核对](examples/check_headers.xl)。这个例子只比较两项事先约定忽略大小写的
HTTP 配置。键的顺序和大小写不同仍可匹配，把连接策略改为 `close` 后就能发现差异。
其他配置值可能区分大小写，请按业务规则选择比较范围。

- `node.compareWith(other, scalars)` 按顺序比较序列，映射先按键排序再逐项比较键和值。
  `scalars(a, b)` 对两个节点返回负数、零或正数，分别表示小于、等于和大于。
  该回调也用于标量键排序。请提供一致的顺序。相等的键按原次序配对。
- `node.compareBy(other, scalars, keys)` 还可用 `keys(a, b)` 单独指定两个
  `MappingEntry` 的排序规则。回调得到原文档中的键、值和索引。配对后仍由
  `scalars` 判断标量相等。默认排序让映射键和序列键排在标量之前，
  同类集合键维持原次序，别名排在普通标量之前。
- `node.compareScalarToken(source)` 用 SDK 的原始令牌比较当前标量与另一个节点。
  来源必须有普通标量令牌，集合和别名令牌不匹配。令牌只在调用期间借用。

比较保留两棵树和节点顺序。相同节点、空标量和别名类型不一致等情况由 SDK 直接判断，
可能不调用标量回调。比较回调可嵌套读取或比较，期间不能编辑或关闭任一文档。
抛出的异常会传回调用者，随后可正常编辑。libfyaml 0.9.6 在部分平台用全局变量
保存排序上下文，适配层在独立的临时索引上做稳定排序，避免在 SDK 排序过程中重入。
此功能不提供跨线程共享文档的同步机制。

## 按位置删除映射项

[保留最新库位](examples/keep_latest.xl)读取有重复货号的旧清单。从后向前扫描映射，
只保留每个货号最后一次分配的库位，输出后用默认规则重新解析。运行
`xl run examples/keep_latest.xl` 可看到 `Kept B21 B02, A17 B03`。

- `doc.removeEntryAt(path, index)` 按从零开始的顺序删除一个键值对，不需要重写复合键或搜索同名键。
  根映射使用空路径。位置超出映射末尾时返回 `false`，不会使当前节点失效。
  负数、超出有符号 32 位范围的下标、无效路径或非映射节点会抛出 `ValueError`。
- 删除成功时返回 `true`。需要重新获取节点视图，其他键值对的相对顺序和节点标注保留。
  使用 `PARSE_ALLOW_DUPLICATE_KEYS` 读取含同名键的输入。此时被编辑的映射改用顺序查找，
  避免按相等的键误选其他项。处理大型清单时要计入逐项查找和删除的开销。
- 需要按键匹配时使用 `removeEntry(path, key)`。删除带锚点的节点前应检查仍在使用它的别名。

## 复制、合并与排序

[overlay.xl](examples/overlay.xl) 用一份部署配置覆盖默认配置，保留原始文档。
[sort.xl](examples/sort.xl) 将首选服务移到前面，按原顺序保留备选服务。

```xl
auto defaults = yaml.parse("{server: {port: 80}, modules: [http]}")
auto changes = yaml.parse("{server: {port: 8080}, modules: [metrics]}")
auto result = defaults.copy()
result.mergeAt("", changes.requireNode())
changes.close()
assert result.requireNode("/server/port").compareText("8080")
assert result.count("/modules") == 2
```

- `Document.copy()` 建立独立的可编辑副本，`Node.copyDocument()` 将子树作为新文档的根。关闭原文档后仍可读取副本。子树外的锚点不会被带入副本，复制前可调用 `resolve()` 展开别名。
- `mergeAt(path, node)` 在目标路径递归合并映射，拼接序列，替换标量或类型不同的节点。空路径可以初始化空文档。`replaceRootNode(node)` 总是替换根节点。`insertNode(path, index, node)` 和 `appendNode(path, node)` 将整个节点作为一个序列项插入。`deleteAt(path)` 删除目标节点，空路径清空根。
- 路径使用 libfyaml 语法。源节点可以来自同一文档。找不到路径、索引越界或标签指令冲突时抛出 `ValueError`，原树及其已有节点仍然可用。成功的结构修改或排序会使目标文档之前借出的节点失效，请重新查询。
- `sortMappings(path="", recursive=true)` 使用上游的默认映射顺序。传 `false` 只排列当前映射。`sortMapping(path, compare)` 的回调接收两个 `MappingEntry`，`sortSequence(path, compare)` 的回调接收两个 `Node`。返回负数表示左侧优先，零表示保留相对顺序，正数表示右侧优先。
- 比较期间可以读取文档。尝试修改、再次排序或关闭同一文档会抛出 `RuntimeError`。不同文档可以嵌套排序。比较回调抛出异常时不会改变原顺序。跨线程访问文档或相关副本时由调用者串行化。
- 复制与合并使用临时树，额外内存与树大小相关。令牌引用的输入和片段按需共享，在最后一份关联文档释放时回收。反复合并长寿命文档时需考虑被保留的输入量。

## 节点和路径查询

`yaml.parse(source, parserFlags)`、`yaml.Document(source, parserFlags)` 和
`validate(source, parserFlags)` 接受解析选项。需要读取注释时传入 `yaml.PARSE_COMMENTS`。
`doc.node(path, flags)` 返回借用节点，找不到时返回 `null`。`doc.requireNode()`
取得根节点，也可传入路径，查找失败会抛出 `ValueError`。

```xl
auto doc = yaml.parse("servers: [{host: alpha}, {host: beta}]")
auto hosts = doc.query("/servers/*/host")
assert hosts.length == 2
assert hosts[1].path() == "/servers/1/host"
assert hosts[1].compareText("beta")
doc.close()
```

可运行的 [query.xl](examples/query.xl) 演示了跨文档复用查询。
`PathExpression(source)` 和 `PathParser.compile(source)` 都支持预编译。
表达式持有源文本的副本，可以在解析器重置或关闭后使用。`dump()` 返回诊断文本，
`toDocument()` 返回表达式树。`expression.execute(node)` 和
`executor.execute(expression, node)` 返回全部匹配节点，未命中时返回空数组。
执行器在收集完结果后自动重置。也可以用 `node.query("*/host")` 从当前节点开始查询。
解析失败会抛出 `ValueError`，可继续使用原解析器。

| 用途 | 接口 |
| --- | --- |
| 父节点与路径 | `parent()`、`documentParent()`、`parentAddress()`、`path()`、`shortPath()`、`pathRelativeTo(base)`、`nearestChildOf(base)` |
| 引用和别名 | `reference()`、`relativeReference(base)`、`dereference()`、`resolveAlias()`、`nearestAnchor()` |
| 序列与映射 | `item(index)`、`pairAt(index)` 接受负数索引。`items(reverse)`、`entries(reverse)` 支持正序和逆序，映射项保留原始索引 |
| 查找键值对 | `lookup(keyYaml)` 按 YAML 解析键，`lookupSimple(text)` 按标量文本查询，`lookupKey(node)` 接受节点，`lookupNull()` 查询空键 |
| 标量和注释 | `isNull()`、`byteLength()`、`utf8Length()`、`scalar()`、`scalarToken()`、`tagToken()`、`comment(placement)`、`comments()`、`setComment(placement, text)` |
| 内容与格式 | `compare(other)`、`compareText(text)`、`compareYaml(source)`、`setStyle(style)`、`emit(flags)`。设置样式后返回实际生效的样式 |
| 标记与元数据 | `marked(i)`、`setMarker(i)`、`clearMarker(i)` 使用 0 至 24 的用户标记，后两者返回原状态。`removeTag()`、`removeAnchor()` 移除标签、锚 |
| 文档元数据 | `state()`、`directive(handle)`、`addDirective(tag)`、`removeDirective(handle)`、`findAnchor(name)`、`anchors()` |

`node.find(path, flags)` 调用原生路径查找，默认使用 YAML 路径。指定
`WALK_FOLLOW` 可沿别名查找，`WALK_PTR_YPATH` 仅返回第一个匹配。
原生 0.9.6 的 JSON 指针在数组索引后继续查找子字段时可能丢失分隔符。
对于 `/servers/1/host` 这类路径，用 `doc.jsonPointer(path)` 或
`node.jsonPointer(path)` 逐段读取。相对形式如 `node.jsonPointer("2/1/host", true)`
会先向上两级。可选 `uriEncoded=true` 启用上游映射键的 URI 解码。

[交班空档](examples/shift_gap.xl)从当前班次的开始时间出发，读取前一班的结束时间，
并报告相差的分钟数。相对路径采用 [Relative JSON Pointer 草案第 3、4 节](https://www.ietf.org/archive/id/draft-hha-relative-json-pointer-00.html#section-3)
中的层数、数组偏移和 `#` 语法。这里扩展了 xlang 便捷接口，`find` 仍按原生库的规则查找。

- `start.jsonPointer("1-1/end", true)` 先向上一级到班次，再移到前一个数组项，最后读出 `end`。
  偏移只适用于数组项。符号后的数字必须为正数，不能有前导零，也不能从头部回绕到尾部。
- `start.relativeLocation("1#")` 得到班次在数组中的位置。`index` 从 0 开始，`key` 为 `null`。
  `start.relativeLocation("1+1#")` 得到后一班的位置。`relativeLocation()` 默认使用 `"0#"`。
- 对于映射的值，`key` 是标量键的实际文本，`index` 为 -1。数字形式的键仍是文本。
  返回值是快照，编辑或关闭文档后仍可读取。已失效的节点不能再发起查询。
- 根节点没有位置。复杂键、别名键和省略的键不转换成 JSON 成员名。未命中、越界或语法非法时返回 `null`。
  `jsonPointer` 只返回节点，因此用它查询以 `#` 表示位置的相对指针时仍返回 `null`。
  `relativeLocation` 只接受以 `#` 结束的位置查询，不接受后续路径。

节点保留所属文档。关闭文档或成功增删、替换树节点、展开别名后，之前取得的
全部节点都会失效，访问时抛出 `RuntimeError`，需要重新查询。仅修改样式、标记、
标签或锚不会使节点失效。已取得的标量、路径、令牌和文档状态快照仍可独立使用。

## 事件和令牌

`Reader.nextEvent()` 和 `Reader.nextToken()` 分别读取事件和词法令牌。每个
reader 使用一种读取模式，支持多文档流。返回的快照可以在 reader 关闭后继续
读取。标记使用从 0 开始的行列号和字节偏移。标量文本保留明确的长度。
`formatStream` 使用上游事件发射器格式化整个流。`Writer` 可直接发射事件，
按文档写入版本、标签指令、映射、序列、标量与别名，再用 `finish()` 取得文本。

`Event.token`、`anchorToken`、`tagToken` 给出主令牌、锚和标签的快照。
简写字段 `text`、`anchor`、`tag` 仍然可用。两类快照都有 `styleStartMark` 和
`styleEndMark`，可用来定位引号等语法字符。`Token.scalarNull` 区分省略的标量和
带引号的空串。集合令牌的 `collectionStyle` 用 `COLLECTION_STYLE_*` 对照，
标量令牌的 `scalarStyle` 用 `SCALAR_STYLE_*` 对照，事件的 `style` 用 `STYLE_*` 对照。
指定 `yaml.PARSE_COMMENTS` 后，令牌的 `comments`、`topComment`、`rightComment`
和 `bottomComment` 提供合并或分位置的注释。没有相应注释时返回 `null`。

通过 `tagHandle`、`tagSuffix`、`tagShort` 读取标签组成部分，标签及标签指令都有
`tagPrefix`。文档开始事件的 `documentState` 记录当时的版本、JSON 模式、
指令和隐式标记。用 `directives` 中的 `isDefault` 区分默认与显式指令。
文档结束时的实际隐式标记请读结束事件的 `implicit`，开始快照不会回填。
`defaultVersion()` 返回默认版本，`supportedVersions()` 枚举可用版本。
`Version.supported()` 和 `compare(other)` 使用上游的版本判断，每个分量范围为 0 至 255。

## 同一批次扫码去重

[到货复核](examples/arrival_index.xl)给每辆车分配相同大小的去重索引。北线重复扫码一次，
切换到南线时重置。两个车次的同号货物分别计数，重复扫描不消耗额外存储。

- `ByteSet.indexed(capacity, bucketBits, bloomBits)` 在同一块存储中放置固定索引和键。
  桶数量为 2 的 `bucketBits` 次方，允许 7 到 24。布隆过滤器位数为 2 的 `bloomBits` 次方，
  指数至少为 `bucketBits`，最多 30。索引不增长，仍按完整键区分碰撞。
- `ByteSet.minimumCapacity(bucketBits, bloomBits)` 给出该构造方法要求的最小字节数。
  在 x64 上，7 和 10 分别指定 128 个桶和 1024 位过滤器。加上 16 字节占用图和 4096 字节
  控制及对齐预留，最少需要 5264 字节。参数越界或空间不足时，构造方法抛出 `ValueError`。
- 固定或自动索引都能查询 `unusedBytes()`。它表示分配区中尚未使用的字节数。
  新键还需要记录和对齐空间，不能把返回值直接作为最大键长。重复添加、查询和失败的重置
  均保留原计数和数据。成功重置会沿用创建时的索引配置。
- 固定索引沿用 libfyaml 0.9.6 原位构造所用的内部入口，构建时校验相关实现和头文件。
  为保证每次重置后的可用空间相同，底层申请另含 63 字节对齐余量。
  私有入口单独检查，不计入公开接口数。

[仓库扫码](examples/scan_batch.xl)从 YAML 的各仓库列表读取货号，用 `ByteSet` 保存本批已见的键。东仓和西仓可以分别接收 A71，同一仓库再次扫描只计一次。五次扫码得到三条有效记录和两条重复记录。

- `ByteSet(capacity=65536)` 持有一个原位去重分配器。容量单位为字节，至少 4096，包含索引和键的开销。可用 `capabilities()` 读取上游能力位。实例仅供单线程操作。
- `add(key)` 首次接收返回 true，重复返回 false，容量不足抛出 `RuntimeError`。已保存的键仍可查询。`contains(key)` 只查询，`count()` 返回不同键的数量。空串、内嵌零字节和 UTF-8 按字节比较。
- `addPair(first, second)` 和 `containsPair(first, second)` 使用两段字节连续拼接后的键。分段位置不属于键。范例用固定仓库名加斜杠区分来源。两段内容任意时应使用长度前缀。
- `reset()` 先创建同容量的新区，成功后释放旧区。失败时原记录仍然有效。重置期间需为两块区域预留空间。`close()` 可重复调用。

## 为不同批次保留独立的分配标签

[分批打印](examples/label_batches.xl)用两个分组分别处理东区和西区标签。关闭西区分组后，排队中的 B03 仍可打印。确认打印并释放最后一块后，退件批次可以复用空出来的分组。

- `ByteAllocator(maxGroups=31)` 创建第一个分组。锁定版的 malloc 分配器保留标签 0，其余 31 个标签可用于分组。传入 1 到 31 以外的数会抛出 `ValueError`。
- `group()` 从同一个分配器取得新的独立分组。`maxGroups()` 返回容量，`activeGroups()` 包括已关闭但仍被数据块占用的分组。分组耗尽或分配失败抛出 `RuntimeError`。`liveBlocks()` 只统计当前分组。
- `setMaxGroups(limit)` 在 1 到 31 之间调整整个分配器的分组上限。所有分组都能看到新的上限。
  成功返回 `true`。若新上限小于 `activeGroups()`，返回 `false` 并保留原设置。
  超出范围抛出 `ValueError`，通过已关闭的分组操作会抛出 `RuntimeError`。
  等待确认的零长度数据块也会占用分组。释放最后一个数据块后可以重试。
  [换班装箱](examples/shift_capacity.xl)从 YAML 读取两个班次的上限，待票据确认后再减少分组。
- libfyaml 0.9.6 的 malloc 后端缩小标签表时会清理高编号的标签。这里保留原生表，
  只调整分配新分组的上限，已有块不会搬迁。该操作不会释放标签表内存。
- 关闭一个分组不会关闭其他分组。每个分组在关闭且最后一个块释放后才归还标签，最后一个标签归还时销毁底层分配器。请在同一线程管理这些对象。

## 核对批次内存用量

[批次预算](examples/batch_budget.xl) 把已经确认的出库标签放在独立分组。
暂存组的三个标签都已关闭，分段分配器仍保留 9 字节的内容。
程序检查暂存组的总占用，超出 4096 字节时重置这一组，已确认的两张标签仍可读取。

- `allocator.usage()` 返回当前组的 `AllocationUsage` 快照。
  `allocator.usage(allGroups=true)` 汇总同一分配器的所有组。已关闭的组如果还有
  存活块，也计入汇总。返回值在重置、关闭及标签复用后保持不变。
- `groups` 为分组数，`liveBlocks` 为有效数据块数，`payloadBytes` 为调用者为这些块
  请求的字节数。零长度块也计数，但不增加请求字节数。
- `storageUnits` 统计 malloc 分配条目或分段模式的段数。`usedBytes` 包含零长度块
  占用的最小空间、分段模式的对齐预留量和段内尚未回收的内容。
  `freeBytes` 是段内空闲空间，malloc 模式下为零。
  `totalBytes` 还包含上游按标签统计的管理开销。它不含分配器本身、xlang 句柄和
  原生运行库的额外开销，不能据此推算进程驻留内存。
- `allocator.dump()` 将整个分配器的分组情况写到标准错误。malloc 使用上游输出。
  上游分段转储在空组上会用零作分母，绑定直接打印各组的段数和字节数。
  需要程序处理的数据请用 `usage()`。查询会遍历底层分配条目，建议在批次边界采集。

## 交接前归还暂时用不到的内存页

[封存线路标签](examples/seal_routes.xl) 为出货高峰预留一段内存。封单后先调用
`trim()` 归还末尾没有使用的整页，扫码台仍可读取每一张标签。交接结束后再用
`reset()` 清空整组。运行 `xl run examples/seal_routes.xl`，输出
`3 labels sealed, sample B02`。

- `ByteAllocator.mapped(minimum=65536, maxGroups=31)` 使用 libfyaml 的
  `FYMRAT_MMAP` 匿名映射，不读写磁盘文件。最小段大小按字节计，范围为 1 到
  2147483647。它只约束新段，已收缩的段可以更小。组数限制与分段分配器相同。
- `trim()` 只处理当前组各段已用位置之后的整页。它不搬移数据，也不会回收中间
  已关闭的块。可重复调用。收缩取决于系统页大小和操作系统的处理结果，可比较
  `segmentUsage()` 的第三个返回值来检查实际变化。若剩余空间不足，后续分配会开新段。
- Linux 通过上游标签收缩接口释放尾页。锁定版的 Windows 兼容层只能释放整块映射，
  绑定使用 `MEM_DECOMMIT` 归还末尾页面，保留地址区间至分组重置或销毁。
  第三个返回值统计段头和当前可用的映射区，不含已退回的尾页，也不代表进程驻留内存。
- 每个池及其分组供单线程使用。`reset()` 会使组内所有未关闭块失效。
  保留的 `snapshot()` 副本不受影响。只需要每批整组清空时可以继续使用 `segmented()`。

## 按批次分段分配

[包裹分拣](examples/sort_parcels.xl)把车运单和自提单放在不同分组。发车时保存最后一张回执，
重置车运组，释放这批单据占用的内存。自提单仍能读取。

- `ByteAllocator.segmented(minimum=4096, maxGroups=31)` 使用锁定版 mremap 分配器的
  `FYMRAT_MALLOC` 模式。每组按需新增内存段。最小尺寸以字节计，取值 1 到 2147483647，
  超出范围抛出 `ValueError`。分组计数和上限规则与默认分配器相同。
- 已有段放不下时，按请求大小与最小尺寸中的较大值分配，另计段头并向上取整到系统页。
  设置 `big_alloc_threshold=1`，避免跨批次沿用不断增大的扩容目标。该模式不用文件映射。
- `capabilities()` 返回当前后端的能力位。默认分配器有 `FYACF_CAN_FREE_INDIVIDUAL`。
  分段分配器支持 `FYACF_CAN_FREE_TAG`，单独关闭块仅使该句柄失效。即使 `liveBlocks()`
  已是 0，也要调用 `reset()` 或关闭分组并释放最后一块才能归还整段。`segmented()` 的段由 malloc 支持，`trim()` 不回收其内存。
- `auto count, used, reserved = truck.segmentUsage()` 读取当前组的段数、已使用字节数和
  段总字节数。已用量含每次分配的对齐预留（对齐值减一）和已关闭块的空间，空块按 1 字节计。
  总量另含段头及空闲区。统计不含其他组、句柄开销或系统分配器的额外开销。
  在默认分配器上调用抛出 `ValueError`。统计分配失败或分组已关闭时抛出 `RuntimeError`。

## 撤销整批标签

[撤销草稿](examples/batch_reset.xl)把待审标签和已确认订单放在同一个分配器的两个分组。
撤销两个草稿后，B03 仍可打印，原分组可立即为 A18 分配新块。

- `allocator.reset()` 释放当前分组中仍有效的所有数据块，返回释放数量，零长度块也计入。
  再次重置空组返回 0。分组仍占用一个标签，其他分组、分组上限和已取得的快照不变。
- `block.valid()` 对已重置或已关闭的块返回 `false`。此时读写会抛出 `RuntimeError`，
  仍可安全调用 `close()`。仅关闭分配器会让已有块继续有效，便于将尚待确认的标签交给下游。
- `allocator.trim()` 将收缩请求转发给当前标签，0.9.6 的 malloc 后端不执行收缩。
  在已关闭的分组上调用 `reset()` 或 `trim()` 会抛出 `RuntimeError`。
- 锁定版本的 `fy_malloc_reset_tag` 将位于数据尾部的跟踪记录传给释放函数。
  这里遍历当前组，逐块按原始数据地址释放，耗时随该组有效块数线性增长。失效句柄本身在关闭或析构时回收。
  请在同一线程使用，不要与读写或关闭并发执行。

## 按打印确认逐张释放标签

[待补打标签](examples/reprint_queue.xl)在 `ByteAllocator` 中为三份标签分别分配缓冲区。
先确认最后一张和第一张并立即关闭，剩下的 B03 标签仍可送到补打队列。

- `allocator.allocate(length, alignment=1)` 新建一块清零的 `ByteBlock`。容量按字节计算，
  可以为零。对齐值须为正的二次幂。分配失败时抛出 `RuntimeError`，不增加 `liveBlocks()`。
- `block.write(offset, data)` 在块内写入，偏移从零开始。越界时整次写入失败。
  `snapshot()` 返回独立的字节副本。关闭该块不影响其他块、已取得的副本或已关闭的块。
- 默认模式下，`block.close()` 立即释放该块。关闭分配器后不能再分配或查询数量，已有块仍可读写，
  底层分配器一直保留到最后一个块关闭。请在同一线程管理分配器和块。
- 默认模式使用 0.9.6 的 malloc 后端。它把跟踪信息放在数据之后，释放时按该记录的
  mem 字段定位对象。构建时校验相关源码和私有头文件，分配时校验指针、长度和对齐。
  升级 libfyaml 前需重新核对该实现及其释放方式。

## 批量打包拣货单

[拣货批次](examples/pick_batch.xl)用 `ByteArena(4096)` 预留一个字节保存本批数量，用 `storePair` 一次写入单张拣货单的长度和 UTF-8 正文，最后回填数量。示例固定两条记录。超过 127 条时要为数量使用更宽的编码。

- `allocatorNames()` 和 `allocatorAvailable(name)` 查询当前构建注册的上游分配器。`ByteArena` 只使用线性分配器。默认用原位构造，传入 `inPlace=false` 则用注册名称创建。两种路径都由绑定持有整块内存，至少需要 256 字节，包含分配器自己的控制信息。
- `available()` 返回未使用字节数，未扣除下一次写入可能用到的对齐填充。`capabilities()` 返回上游 `FYACF_*` 位。`store(data)`、`storePair(first, second)` 和 `reserve(size)` 返回本批从 0 开始的偏移，容量不足返回 -1，之前的记录仍保留。末项可选参数指定地址对齐字节数，默认 1，只接受正的 2 的幂。
- `reserve` 要求正长度，内容初始化为零。`write(offset, data)` 只可修改已使用区间。`snapshot()` 复制全部已使用字节，包括对齐填充。`reset()` 清零已使用区域并从头开始，旧偏移随之失效，先前的快照仍可用。
- `trim()` 将收缩请求传给上游，固定线性区不会缩小。`dump()` 将容量和用量写入标准错误。线性区按批次重置，不能单独释放记录。不应在多个线程间并发修改同一个实例。

## 带长度前缀的记录

[订单日志](examples/record_log.xl)把两条 YAML 文档分别编码为 UTF-8，在每条记录前写入字节数。读取时先跳过第一个正文，只解析第二个订单。长度前缀是 libfyaml 的二进制格式，解析正文前需要移除它。

| 编码宽度 | 计算字节数 | 写出前缀 | 读取数值和下一偏移 | 跳过前缀 |
| --- | --- | --- | --- | --- |
| 本机 `size_t` | `encodedSizeBytes` | `encodeSize` | `decodeSize` | `skipSize` |
| 32 位无符号数 | `encodedSize32Bytes` | `encodeSize32` | `decodeSize32` | `skipSize32` |
| 64 位无符号数 | `encodedSize64Bytes` | `encodeSize64` | `decodeSize64` | `skipSize64` |

编码函数返回独立的 `bytes`。读取和跳过函数接受字节串与从 0 开始的可选偏移，返回的偏移指向前缀后的第一个字节。跳过前缀不会跳过正文。解码后先用剩余长度校验记录大小，再转换为有符号下标。跨平台存储时双方应约定相同宽度。

32 位和 64 位前缀最长分别为 5 和 9 字节，最长形式的最后一个字节全部属于数值。负偏移、越界和截断会抛出 `ValueError`。只有缓冲区剩余空间足以容纳最长前缀时，绑定才调用 SDK 的 `_nocheck` 函数。其余情况按实际长度解码。解码沿用 SDK 对非最短编码的处理，未校验编码是否唯一。

## 限制输出字节数

[工单标签](examples/ticket_buffer.xl)只提取配置中的 `ticket` 节点，以紧凑 JSON 写入标签。标签最多装下 64 字节的 UTF-8 内容。程序另外分配一个字节给结尾的零字节，写出后按实际长度缩短缓冲区，再读回产线和数量。

- `Document.emitInto(target, flags)` 和 `Node.emitInto(target, flags)` 写入调用方的 `Buffer`。先用 `resize` 指定总容量。返回字节数不含结尾的零字节，成功时缓冲区长度保持不变。返回 -1 代表容量不足或发射失败，可能已写入部分内容，不能把它当作完整文档。总容量必须在 1 到 2147483647 字节之间。
- `Reader.formatLimited(maxBytes, emitterFlags)` 限制整个事件流的内容字节数，额外保留一个零字节。允许 0 到 2147483646，按指定上限一次分配输出区，空流可用 0。返回的字符串独立于读取器。输入不合法或超限时抛出 `ValueError`，输出区分配失败时抛出 `RuntimeError`。重新尝试前请调用 `reset`，回调输入也需要重置数据源。
- 上限只计输出，解析器和事件仍需内存。需要分块写入文件或网络时可使用 `formatTo` 和 `emitTo`。

## 回调读写

可运行示例见 [callbacks.xl](examples/callbacks.xl)。`Reader(input=read)` 按需调用
`read(int capacity) as bytes`，返回不超过容量的字节，空字节串表示输入结束。
回调可以返回短块，也可以在 UTF-8 字符中间分块。桥接层检查长度和原始 NUL，
再复制到解析器提供的缓冲区。`nextEvent()`、`nextToken()`、`format()` 和
`formatTo(output, emitterFlags, extraFlags)` 都可用于回调输入。

`formatTo` 和 `Writer(output=write)` 按块调用
`write(c_int kind, yaml.OutputChunk chunk) as c_int`。用 `WRITE_*` 判断块类型。
回调返回实际写出的字节数，少写或多写均会中止输出。视图只在回调中有效，
用 `chunk.copy` 保留数据。缓冲写入用 `finish()` 取得字符串，回调写入用
`finishOutput()` 发射流结束事件。失败前已写出的部分可能保留在接收端。
在回调外用 `close()` 提前关闭并释放回调。请在同一线程串行使用，每次回调内
不能关闭或再次读写同一实例。回调捕获读写器时要显式关闭以断开引用。

解析和发射选项分别使用 `PARSE_*` 和 `EMIT_*`。可将 `emitIndent(n)`、
`emitWidth(n)` 与其他发射标志按位或组合。回调输出还支持 `EXTRA_*`，
例如 `EXTRA_EXTENDED_INDICATORS` 能区分冒号、逗号等标点的输出类型。

原生文档保留一份输入副本，因为上游 token 可以借用输入。读取标量时复制其内容并交给语言管理。输出器分配的文本直接转移给语言管理，释放时调用分配该内存的原生模块。文档对象释放原生树。

旧包的 `get` 和 `listAt` 使用按行查询和共享列表状态。新版入口是 `parse` 和显式节点路径。例如，`yaml.parse(source).scalar("/fruits/0")` 读取第一项。

## 构建和运行范例

构建时从锁定的 0.9.6 源码生成扫描器和发射器副本，仅静态目标使用。扫描器使别名沿用标量的注释处理路径，并修正创建注释句柄失败时的错误返回。流式发射器在块序列写完短横线后清除多余的缩进标志，防止带注释的条目和后续值脱离短横线。原始归档和解压的 SDK 文件保持不变。

需要 Python 3.12、CMake 3.19 或更高版本、Ninja、目标平台的 GCC 和 xlang SDK 头文件。默认使用
`release/<平台>/include`，也可指定 `--runtime-include`。下面的 PowerShell 命令为 Windows x64 生成独立的测试包目录。

```powershell
python tools/stage_yaml_extlib.py --build-dir build/yaml-native --package-root build/yaml-packages
$env:XLANG_PACKAGE_PATH = (Resolve-Path build/yaml-packages).Path
release/win_x64/xl.exe run lib/bindings/yaml/examples/document.xl
release/win_x64/xl.exe run lib/bindings/yaml/examples/callbacks.xl
release/win_x64/xl.exe run lib/bindings/yaml/examples/query.xl
release/win_x64/xl.exe run lib/bindings/yaml/examples/overlay.xl
release/win_x64/xl.exe run lib/bindings/yaml/examples/sort.xl
release/win_x64/xl.exe run lib/bindings/yaml/examples/lengths.xl
release/win_x64/xl.exe run lib/bindings/yaml/examples/manifests.xl
```

Linux x86_64 使用 `python3` 构建，并通过 `XLANG_PACKAGE_PATH="$PWD/build/yaml-packages" release/linux_x64/xl run lib/bindings/yaml/examples/document.xl` 执行范例。预期输出 `YAML document ok`。

`python tools/check_yaml_extlib.py --cli release/win_x64/xl.exe --package-root build/yaml-packages --native-work build/yaml-native` 运行原生 C 边界和桥接分配失败用例，以及 xlang 语义检查、JIT 和独立 AOT 测试。Linux 将 `--cli` 改为 `release/linux_x64/xl`。AOT 程序随附原生库，Windows 将 DLL 放在程序同级，Linux 通过 `LD_LIBRARY_PATH` 指定同批 `.so` 的目录。

## 写入整数、布尔值和空值

[交接库存](examples/stock_export.xl)把库位、扫码计数、库存调整和复核状态写进一份 YAML 文档，并重新读取。执行 `xl run examples/stock_export.xl` 可看到 `Bin 007 adjustment -3, recount pending`。

- [冷链温度复核](examples/cold_chain.xl)保留原始最高温度 `5.129`，另写两位小数的标签读数 `5.13`。是否暂扣按原始读数判断，避免舍入影响阈值判断。
- [货架标签](examples/shelf_tags.xl)通过 `Writer.formatted(pattern, args, style, anchor, tag, maxBytes)`
  组合库位、八位条码和百分比。默认写成双引号字符串，可保留前导零。仅需文字时可调用
  `ScalarArg.render(pattern, args, maxBytes)`。输出默认最多 1 MiB，按 UTF-8 字节计数。
- 使用 `ScalarArg.text`、`integer`、`unsignedInteger`、`real` 提供参数。
  `%s` 按字节指定宽度和精度，截断时保留完整 UTF-8 字符。`%d`、`%i` 接收有符号整数，
  `%u`、`%o`、`%x`、`%X` 接收无符号整数，均使用 64 位，允许显式 `ll`。
  `%f`、`%e`、`%g` 及其大写形式接收有限双精度数，使用小数点。`%%` 输出百分号。
- 支持适合各转换的 `-`、`+`、空格、`#`、`0` 标志及 0 到 4096 的固定宽度和精度。
  也可以用 `*` 读取宽度，用 `.*` 读取精度，均传入 `ScalarArg.integer`。
  `%*.*f` 依次读取宽度、精度、数值。负宽度表示左对齐，绝对值最多 4096。
  负精度等同于省略精度，非负精度最多 4096。
- [两种打印标签](examples/printer_labels.xl)用同一行数据生成 `N12-00042` 和
  `00042/N12`。`%2$0*3$d` 表示将第 2 个参数写成十进制，按第 3 个参数指定的
  宽度补零。位置从 1 开始，可重复引用。`%1$.*2$s` 按第 2 个参数截短第 1 个文本。
  使用位置编号时，每个转换、动态宽度和动态精度都要编号，且所有实参都要用到。
  `%%` 不消耗参数。不能混用顺序和编号模式。
- 不接受指针、零字节或写回转换。参数类型或个数错误、输出超限均抛出
  `ValueError`。格式化成功后才向发射器提交一个标量，因而格式错误后可在同一位置重试。
- `Writer.real(value, decimals=-1, anchor="", tag="")` 接收双精度数。默认逐步增加有效数字，直到按双精度读回原值。整数形式的结果保留 `.0`，负零写为 `-0.0`，科学计数法的指数带正负号。固定小数位数可选 0 到 17，超过范围抛出 `ValueError`。固定格式会舍入并保留末尾的零，零位小数时输出整数文本。
- 小数点固定使用 `.`，不会切换进程的全局区域设置。YAML 模式用 `.nan`、`.inf`、`-.inf` 表示非有限数值。JSON 模式在提交该标量之前抛出 `ValueError`，可以在原位置改写其他值。
- `Writer.integer(value)` 和 `unsignedInteger(value)` 分别写入有符号、无符号 64 位十进制整数。写入时不会转成浮点数。`boolean(value)` 写出 `true` 或 `false`，`nullValue()` 写出 `null`。四个方法都接受可选的 `anchor` 和 `tag`，按现有事件顺序写到当前位置。
- 需要保留前导零的编号，或者字面文本 `true`、`null` 时，使用 `scalar(text, yaml.SCALAR_STYLE_DOUBLE_QUOTED)`。输出为 JSON 时，接收方还需要支持相应的整数精度。使用双精度数存储所有数字的接收方可能丢失尾数。

## 修改已有文档的注释

[末班取件时间](examples/pickup_cutoff.xl)复制一份调度模板，在键上方写入线路说明，将值右侧的提示更新为提前 15 分钟到达，重新解析输出并核对原模板。

- 用 `yaml.parse(source, yaml.PARSE_COMMENTS)` 保留原有注释。调用 `node.setComment(placement, text)` 修改指定位置，传空字符串可清除此处的注释。再次清除同一位置也可以。其他位置的注释保留，先前取得的令牌快照和文档副本保持原样。
- `COMMENT_TOP`、`COMMENT_RIGHT` 和 `COMMENT_BOTTOM` 分别对应上方、右侧和下方。文本不含起始的 `# `，换行用 LF，单个位置最多 4096 个 UTF-8 字节。遍历回调内不能修改文档。
- 可修改标量、别名或带起始令牌的集合。合成或复制的集合可能没有起始令牌，这时会抛出 `ValueError`。
- [各线路的到站提示](examples/route_notes.xl)让两条线路共享同一取件时间。对别名调用 `setComment` 只改这一处引用的说明，其他引用和锚点目标都保持原样。要修改共享目标的注释，先调用 `resolveAlias()` 并检查返回值。范例将修改结果写出后重新解析，核对各自的行尾提示和共享的取件时间。
- [需单独通知的站点](examples/route_exceptions.xl)只列出别名后有行尾注释的站点。使用 `yaml.PARSE_COMMENTS` 时，块式条目、流式集合内的引用和逗号后的同行注释都可以通过引用的令牌读取。注释不会传给锚点或其他引用。默认解析仍跳过注释。
- 用 `comment(placement)` 或 `comments()` 读取节点上的结果。输出文件时要启用 `EMIT_OUTPUT_COMMENTS`。用 Document 发射整棵树时，libfyaml 0.9.6 在部分位置会省略注释，例如块映射值的上方和下方。生成配置优先采用键上方、单行值右侧的组合，再复读确认。

## 写入带注释的配置

[生成任务配置](examples/worker_config.xl) 为并发数和重试间隔添加说明。创建 `Writer` 时传入 `EMIT_DEFAULT | EMIT_MODE_BLOCK | EMIT_OUTPUT_COMMENTS`。写键时用 `scalar("workers", topComment="并发任务数")`，写值时用 `scalar("3", rightComment="1 to 8")`。字符串输出和回调输出都支持注释。无需手写 `#`。

注释按 UTF-8 计，每个位置最多 4096 字节。多行文本用换行符 LF 分隔。空字符串表示省略。根标量可以同时使用两个位置。行尾注释只用于单行标量，不用于折叠或字面块。重新扫描时用 `PARSE_COMMENTS`，第一个键上面的注释会出现在对应的 `TOKEN_BLOCK_MAPPING_START` 上。

[生成拣货单](examples/picking_steps.xl) 把货位编号写成块序列。用 `scalar("C-07", topComment="冷藏区", rightComment="装入保温袋")` 给同一个条目添加两条说明。复核程序照常读取 `/bins/1`。

```yaml
bins:
- A-03 # 先取纸箱
# 冷藏区
- C-07 # 装入保温袋
- D-12 # 易碎品放在最上层
station: P2
```

复读时，根序列首项上方的注释会挂在序列节点上。映射值中的序列若与键同级，首项上方的注释可从 `Reader.nextToken()` 返回的标量令牌读取，文档树的首项可能没有这条注释。需要逐条保留说明时，优先使用行尾注释。

[装箱规则](examples/packing_rules.xl) 把操作说明写在映射值的上方。下面的配置中，程序从 `/carton/limit` 读出每箱 6 件，算出 14 件需要 3 个箱子。操作员可以在同一处看到包装要求。

```yaml
carton:
  limit:
    # 每件要单独包裹
    # 不可叠放第二层
    6 # 件
  liner:
    # 易碎品用泡棉内衬
    foam
station: P3
```

使用 `Writer.scalar` 写映射值时，`topComment` 会让标量换行并比键多缩进一级。若有锚点，说明出现在锚点之前。字面块和折叠块的正文再缩进一级。用 `PARSE_COMMENTS` 解析输出，可从值节点的 `comment(COMMENT_TOP)` 读回说明。

写在键右侧的注释仍会在发送事件前抛出 `ValueError`，可修正参数后重试。流式样式和 JSON 输出不接受手动添加的注释。输出回调中止后应关闭写入器。

## 流式标注

[检查端口](examples/lint_port.xl) 在扫描时标出越界的端口号，输出文件名、行列、原文和指示符。无需创建文档树。

- 用 `nextEvent()` 读取事件后，可多次调用 `reportEvent(message, output, part, severity, colorize)`。选择 `FYEP_VALUE`、`FYEP_TAG` 或 `FYEP_ANCHOR` 分别定位值、标签或锚点。`peekEvent()` 不会切换标注对象。缺少对应令牌时抛出 `RuntimeError`。
- 用 `nextToken()` 扫描后，可调用 `reportToken(message, output, severity, filename, line, column, colorize)` 一次。指定文件名时行列从 1 开始。位置覆盖只影响标题，原文仍取自输入。参数错误可以修正后重试。进入上游报告函数后即消耗本次原生令牌，包括输出中止和抛出异常时。已复制的 `Token` 仍可读。
- 默认级别为 `FYET_ERROR`，默认无颜色。输出回调只在调用期间借用字节，保留数据请使用 `chunk.copy`。返回 0 会停止转发并使报告方法返回 `false`。不能在回调中重入同一读取器，也不能在游标未关闭时报告。两种报告均不写入 `Reader.diagnostics()`。
- `isValidToken`、`isYamlToken`、`isContentToken`、`isPathToken`、`isScalarExpressionToken` 按 libfyaml 0.9.6 的分类函数判断类型。路径和标量表达式的 `METHOD` 类型不在对应谓词的范围内。

## 配置检查日志

[上线检查](examples/deploy_check.xl)找到生产配置中误开的调试选项，将值所在的行、列和修正建议合并为一条消息。
`DiagnosticLog` 独立于解析器和文档，适合应用自己的配置规则。解析错误仍可用 `Reader.diagnostics()` 读取。

- `format()` 返回当前设置的副本。修改后调用 `configure(settings)` 才会生效。可以调整级别、模块掩码、颜色以及来源、位置、级别、模块四栏的显示和宽度。开关使用 0 或 1，宽度范围是 −256 到 256。初始设置使用 SDK 的默认值并关闭颜色。
- `write(message, severity, moduleId, line, column, source, sourceLine, functionName)` 返回格式化字符串，被过滤时返回 `null`。行和列原样显示，默认都为 −1 时省略。源码路径和函数名用于定位检查器。文档中的位置请用令牌提供的行列，显示给用户时可将两者各加一。
- `setLevel` 和 `setColorize` 可以单独修改设置。`raw(text)` 忽略过滤和格式，按原样写入文本，包括百分号。每条消息最多 4096 字节，源码路径和函数名分别最多 1024 和 256 字节，三者都不能包含 NUL。
- libfyaml 0.9.6 即使按模块过滤掉第一条错误，也会设置错误标志。后续错误降为调试级别。用 `hasError()` 读取，`setError(bool)` 主动设置，`reset()` 清除错误并保留格式。输出字符串归调用者所有，关闭日志后仍能使用。

## YAML diagnostics and source annotations

`Document(source).diagnostics()` copies all diagnostics collected while
opening a single document. `Reader.diagnostics()` reports on the current
stream. Each record has severity and module numbers, a message, filename,
one-based line and column where available, and optional zero-based token
marks. A document failure with no SDK record (for example, a second
document) gets a fallback record with `fromAdapter` set. Original document
reports are independent of edits and remain readable after close. Use
`Document(source)` when inspecting invalid input. `parse` raises on failure.

`severityName`, `severityNumber`, `moduleName` and `moduleNumber` map
libfyaml labels and constants. Unknown numbers return null and unknown
labels return FYET_MAX or FYEM_MAX. The SDK accepts decimal severity prefixes.
The binding supplies the missing name for FYEM_REFLECTION in 0.9.6.

[Validate stock](examples/validate_stock.xl) annotates a low inventory
value and writes the report when XLANG_YAML_REPORT names an output file.
Call `document.report(node, message, output, severity, filename, line,
column, colorize)` to annotate a node. Omit the location for the SDK's
in-memory source name and token position. An override requires a filename
and positive line and column. Filename and message limits are 1024 and
4096 UTF-8 bytes respectively. The SDK formats these strings on the stack.
Messages are literal, including percent signs. Neither string may contain
a zero byte. A node must belong to the document and still be valid.

The output callback receives a borrowed OutputChunk. Store `chunk.copy`
to keep bytes. Return 1 to continue or 0 to suppress remaining output and
make `report` return false. Exceptions propagate. The document cannot be
edited or closed while a callback is active. An annotation does not modify
the original parse diagnostics.
