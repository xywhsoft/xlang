# xhttp URL、查询、表单、头字段与内容协商候选

此包启用已锁定的 XRT `url`、`query`、`query_codec`、`query_params`、`form_urlencoded`、`url_param`、`http_headers`、`http_language`、`mime_types`、`mime` 与 `http_accept` 模块，复用宿主 XRT 的 HTTP 参数、HTTP Host、percent codec 和 `Buffer`。`Url` 的存储和解析结果对应上游 `xurl`，`Url.parseAuthority` 支持独立 authority。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 响应媒体类型和优先级

[解析 Content-Type](examples/response_content_type.xl) 从内存中的 HTTP/1.1 响应取得 `HttpResponse.contentType()`。没有这个字段时返回 `null`，重复和格式错误分别报告 `XHTTP_RESPONSE_ERROR_HEADER` 和 `XHTTP_RESPONSE_ERROR_CONTENT_TYPE`。返回的 `MediaType` 独立持有主类型、子类型及参数，关闭响应后仍可读取。用完请调用 `close()`。

[更新 Priority](examples/update_priority.xl) 用 `Priority.read` 解析重复字段行，用 `Priority.parse` 解析单个值。缺少参数时使用 `Priority.defaults()` 中的默认值。`Priority.overlay` 只覆盖更新中显式出现的参数。调用 `Priority.writeInto` 先测量再写入，容量不足时返回 0 和所需长度，保留已有内容。

## HTTP 结构化字段

[读取重复字段](examples/structured_dictionary.xl) 演示 RFC 9651 的两种读取顺序。`dictionaryNext` 保留逐项出现的次序。`mapNext`、`dictionaryCount`、`dictionaryAt` 和 `dictionaryFind` 按键首次出现的顺序返回最后一次赋值。`StructuredReader.open` 保存输入字节或头字段集合的快照，调用方可立即释放原对象。迭代返回 1 表示有值，0 表示结束，格式错误抛出异常。切换迭代类型前先调用 `rewind()`。随机查找会替换当前值，顺序游标位置不变。

用 `valueType` 判断裸值类型。`number` 对小数使用千分之一单位，对日期使用秒。`encoded()` 返回去掉定界符的原始内容，字符串、字节序列与显示字符串可用 `decodeInto()` 获取解码长度，再传入已调整长度的 Buffer。`inner()` 和 `parameters()` 返回独立字节串，可另开读取器分别用 `innerNext` 和 `parameterNext` 迭代。参数的 `parameterCount`、`parameterAt` 和 `parameterFind` 同样使用最后一次赋值。

[写入列表与字典](examples/structured_write.xl) 用 `StructuredWriter` 保存有序记录。字典的顶层成员都要给出键。向 `add` 和 `parameter` 传入数值或未编码的原始字节。在 `endInner` 后添加外层参数。写入时统一检查语法、重复键和数值范围。省略输出缓冲区可查询所需长度。短缓冲区返回 0 和所需长度，已有内容不变。调用 `clear()` 可复用记录与文本存储。

[缓存与代理状态](examples/status_hops.xl) 用 `cacheStatusNext` 和 `proxyStatusNext` 读取单行或同名的全部字段行。先检查 `flags`、`invalidFlags` 和缓存的 `issues` 再使用数值，分别区分有效参数、类型错误和异常组合。`statusPart` 接受当前状态中的一个文本参数标志，返回类型与编码内容。用 `writeCacheStatusInto` 和 `writeProxyStatusInto` 写一个成员。[代理别名](examples/proxy_aliases.xl) 演示 RFC 9532 的百分号编码、逐项读取和解码。所有持有资源的读取器和写入器用完应调用 `close()`。

## 摘要、链接和转发链

[内容摘要](examples/content_digest.xl) 以传输的字节为输入。用 `ContentDigest.sha256Into` 或 `sha512Into` 先测长度再写入字段。也可以用 `writeInto` 写入已有的二进制摘要。用 `StructuredReader.digestNext` 遍历字段并用 `verifySha2` 校验当前成员，分别处理匹配、不匹配和算法不支持。摘要偏好使用 `writePreferenceInto` 和 `digestPreferenceNext`，权重为 0 到 10。

[解析下一页](examples/link_next.xl)、[遍历 Via](examples/via_hops.xl) 和 [解析 Forwarded](examples/forwarded_hops.xl) 展示三种读取器。`open` 接受单行字节或现有的 `HttpHeaders`，并保存快照。`next()` 跨行迭代，返回 1 表示有值，0 表示结束。单个元素可用 `parseElement()`。在下次迭代前读取当前元素的属性。遇到语法错误时捕获异常，最后用 `close()` 释放快照。转发链中的值来自消息，调用方需要按自己的代理配置判断是否可信。

[构建列表](examples/header_list_writer.xl) 通过 `HeaderListWriter` 追加同类元素，链接参数和转发扩展归属最后一个元素。`build()` 返回整个字段的字节串。也可以使用 `writeInto` 或按从零开始的下标调用 `writeElementInto`，省略 Buffer 可查询所需容量。切换字段种类前调用 `clear()`，最后调用 `close()`。

## 重复头字段和 Cookie

[保留同名值](examples/header_values.xl) 用 `HttpHeaders.getAll(name)` 保存所有匹配值。传入第二个参数可限制复制数量，传 0 时仍可查询总数。`total` 是匹配总数，`count` 是实际保存的数量，`at` 从 0 开始。空值返回空字节串，越界返回 `null`。即使随后更改或关闭原来的头字段集合，快照仍然有效。用完调用 `close()`。请求和响应的 `headerDataAt`、`trailerDataAt` 直接从连续字段表按下标取值。构造请求时可以通过 `reserveTrailers` 预留尾部字段和文本空间。

[批量处理 Cookie](examples/cookie_pairs.xl) 保留重复的名称。用 `CookieField.find` 从指定偏移开始区分大小写查找。用 `validate` 或 `parse` 时，可通过 `CookieLimits` 限制项数、名称长度、值长度和字段总长度，各项为 0 表示无限制。`parse` 的结果保留原始字节并提供按下标读取，用完要关闭。`build` 返回规范化字段，`writeInto` 写入已有缓冲区。按默认计数构建时，各列长度必须相同。

[构造 Set-Cookie](examples/set_cookie_options.xl) 用 `SetCookieOptions` 指定存在位及属性。扩展属性的三列为名称、值与标志。用 `XCOOKIE_ATTRIBUTE_HAS_VALUE` 区分没有值的属性与显式空值。接收响应时从 0 开始调用 `setCookieNext`，依次得到状态、下一个头字段下标和单行字节。状态为 1 时可将字节交给 `parseSetCookie` 并用 `attributeNext` 遍历原始属性，状态 0 表示结束。无效下标或解析失败会抛出异常。

## 预检、解析器重配与响应快照

[按位置匹配](examples/match_query_fields.xl)在调用期间直接比较已解码的名称和值，不创建返回字符串。下标从 0 开始。

- `q.matchesAt(i, "flag")` 只匹配没有等号的 `flag`。`q.matchesAt(i, "flag", "")` 只匹配 `flag=`。名称和值均区分大小写。
- 文本形式要求该位置的名称和值都是有效的 UTF-8，格式错误抛出 `ValueError`。比较任意字节可以用 `q.matchesAt(i, b"raw", b"\x00\xff")`，无等号时也可以只传字节名称。
- 两种形式在下标越界时都抛出 `IndexError`。重复键按当前位置判断。只关心任一位置是否存在该键时可以用 `q.has(name)`。

[只读需要的字段](examples/query_fields.xl)演示按下标筛选无等号项。保留旧包的 `query.length`、`nameAt(i)`、`hasValueAt(i)` 和 `valueAt(i)`。指定下标必须在 0 到 `length - 1` 之间，越界抛出 `IndexError`。名称和值分别校验 UTF-8，只有实际读取的字段会复制。检查是否有等号不会解码或复制键值。Windows 下对四个参数计数，读取两个文本字段会产生 7 次 XRT 分配，只读 `hasValueAt` 无分配。读取期间如需修改容器，先创建一份快照。

`query.toString()` 与 `query.build()` 都返回序列化参数，`url.toString()` 与 `url.text()` 都返回原始 URL。旧代码里的 `string(query)`、`string(url)` 改用这些显式方法。需要单个参数对象时将 `query[i]` 改为 `xhttp.QueryParam.read(query, i)`。

[按名称定位重复字段](examples/repeated_query_params.xl)可用 `params.indexOf(name, start)`。`start` 默认为 0，包含当前位置，等于字段总数时返回 -1，负数或超过总数会报错。命中时返回原表中从零开始的位置，未命中返回 -1。遍历时将下一次起点设为 `position + 1`。名称可以是字符串或字节，按解码后的字节区分大小写，值不参与匹配，也不会被复制或解码。修改、删除或排序后位置可能变化。

只需判断有没有等号时，可在命中后调用 `hasValueAt(position)`。需要字段副本时用 `find` 或 `findRaw`，它们返回的是下一次搜索的起点。`get(name, occurrence)` 则按同名字段的出现序号取值。

[查询参数快照](examples/query_snapshot.xl)保留原顺序和重复键。旧包的 `for field in query` 改为 `for field in xhttp.QueryParamsIter(query)`。快照深复制一次，原容器随后可以改写或关闭。迭代器有自己的游标，提前跳出后再次遍历会从下一项继续，随机读取 `entries.at(index)` 不影响游标。逐项遍历、`nextText()`、`nextBytes()` 和 `nextInto(output)` 共用一个位置。转换失败或目标太短时，可在同一项改用字节读取或扩容后重试。需要及时释放快照时采用示例中的 `try` 和 `finally`。

[在查询快照中记录位置](examples/read_query_snapshot.xl)适合需要回看某些字段的解析器。用 `fields = xhttp.QueryParamsSnapshot.open(query)` 复制一次查询。原查询可以立即改写或关闭。`position` 是从零开始的下一项位置，`seek(mark)` 可以定位到任一项或末尾 `count`。超过末尾会返回 `false`，原位置不变。多个变量持有同一快照时共用游标，使用完毕应调用 `close()`。

用 `peekText()`、`peekBytes()` 查看当前位置，或用 `textAt(index)` 按序号读取，都不会移动游标。`advance()` 前进一项，已到末尾时保持不动。`nextInto(output)` 把名称和值连续写入缓冲区，只有完整写入才会前进。`Found` 为真而 `Written` 为假时，按 `NameBytes + ValueBytes` 扩容并重试。需要再次遍历同一份数据时可调用 `seek(c_size(0))`。要保存更新后的查询内容，请重新打开快照。

只需要判断已保存的字段时，可用 `fields.matchesAt(2, "flag")` 或 `fields.matchesAt(1, b"data", b"\x00\xff")`。索引从零开始，和当前游标无关。比较成功、失败或抛出异常时都保留游标。即使已读到末尾，仍能比较之前的字段。与原查询的 `matchesAt` 一样，裸键与空值不同，越界抛出 `IndexError`。包含非 UTF-8 字节时用字节形式，文本形式会抛出 `ValueError`。

[按位置读取快照字段](examples/read_snapshot_at.xl)演示顺序读取时怎样查看其他位置的数据。原查询关闭后，`fields.hasValueAt(index)` 仍可区分没有等号的 `alarm` 与有空值的 `note=`，越界会抛出 `IndexError`。`fields.atInto(index, output)` 直接把解码后的名称和值写入同一个缓冲区，适用于含零字节或非 UTF-8 的字段。索引从 0 开始。不存在时 `Found` 为假，空间不足时 `Found` 为真而 `Written` 为假，两种情况下原缓冲区都不变。可按 `NameBytes + ValueBytes` 扩容，再用原索引重试。两种操作都不移动共享游标。

[按名称查找快照字段](examples/find_snapshot_field.xl) 在顺序读取途中查找两个同名的 `tag`，输出 `red`、`green` 和 `page 1`。原查询关闭后仍能查找。两个方法都从指定的绝对位置开始搜索，默认从 0 开始，区分大小写，接受字符串或原始字节，均不改变 `position`。

- `indexOf(name, start)` 返回匹配位置，未找到时返回 -1。查下一个同名字段时从上次位置加 1 开始。起点可以等于字段数，越界会报错。
- `findValueInto(name, output, start)` 只把值写入 `Buffer`。先检查 `Found` 和 `Written`。空间不足时保留原内容和起点，用 `ValueBytes` 调整缓冲区长度后重试。成功后用 `Next` 继续。只读取前 `ValueBytes` 个字节，长度为 0 时用 `HasValue` 区分 `tag=` 和 `tag`。

在源码仓库用 `tools/check_xhttp_query_bench.py --workload query` 做对照。`reader_index` 按字节键查找两个位置，`reader_value` 按文本键把两个值写入同一缓冲区。两项都检查第三次查找未命中。`reader_flags` 统计没有等号的字段，`reader_at` 逐项校验写入缓冲区的原始字节。四项都检查游标保持原位，快照创建和缓冲区准备在计时区间之外。

[更新游标快照](examples/refresh_query_snapshot.xl)时，调用已有快照的 `fields.replaceFrom(query)`。快照复制新字段并将读取位置移回开头，所有引用都能看到此次更新。只想重读同一批数据时，用 `seek(0)` 即可。快照保留创建时的容量限制，空间足够时可复用存储。若复制过程中遇到容量限制或分配失败，会抛出错误并清空快照，游标归零，可以再次尝试。源查询不会被改写。

[反复更新同一个备份](examples/reuse_query_snapshot.xl)时，可先创建一次 `saved = xhttp.QueryParams.createEmpty()`，每次用 `saved.replaceFrom(query)` 保存独立副本。复制保留字段顺序、重复键、原始字节、无等号项与显式空值。关闭或清空原查询不会影响结果。目标容器沿用自己的大小限制，可预先调用 `saved.reserve(query.count, query.bytes)`。源和目标为同一对象时保持原样。

此方法会清除旧备份。容量不足时自动扩容，若扩容失败或某项超过目标限制则抛出异常，目标为空，可以重试。若需保留上一次成功的结果，先用 `query.clone()` 创建独立对象，成功后再替换。

[按名称读出重复的二进制值](examples/query_values.xl)时，调用 `query.findValueInto(name, output, start)`。名称接受字符串或字节，按解码后的字节区分大小写。起点默认为 0，超过字段数会报错。只把值写入缓冲区，名称不占空间。

* `Found` 为假时停止。每次成功后用 `Next` 继续查找同名项。
* 已找到但 `Written` 为假时，按 `ValueBytes` 扩容后重试。原缓冲区和起点均保持不变。
* 写入成功时只读取前 `ValueBytes` 个字节。无等号的 `sample` 和显式空值 `sample=` 均占零字节，前者的 `HasValue` 为假，后者为真。
* 遍历期间保持查询内容不变。需要在修改后保留旧值时，先复制查询或保存所需数据。

[复用查询字段缓冲区](examples/query_buffer.xl)用 `params.atInto(index, output)` 随机读取，或用 `entries.nextInto(output)` 顺序读取快照。两者都返回 `QueryFieldInfo`。名称和值是已经解码的原始字节，无需有效 UTF-8。输出从位置 0 开始，先写名称的 `NameBytes` 个字节，紧跟值的 `ValueBytes` 个字节，中间没有等号，末尾不补零。只读取本次写入的范围，后面的旧数据会保留。

- `Found` 为假表示没有这一项。字段存在时，`HasValue` 可区分没有等号的 `flag` 与值为空的 `flag=`。
- 先用 `resize` 设置缓冲区的可写长度。若 `Found` 为真且 `Written` 为假，按两段长度之和扩容后重试。原内容和游标都不会改变。
- `nextInto` 在写入前准备下一个位置。若为新位置分配内存失败，输出和当前位置保持原样，处理错误后可重试同一个字段。
- `Written` 为真表示已完整写入。即使两段长度都为零，顺序读取也会前进一项。与 `nextText()`、`nextBytes()` 和 `for` 共用游标。

[交替读取文本和二进制参数](examples/query_mixed_fields.xl)用同一个快照处理标题、二进制内容和开关。`entries.nextText()` 与 `entries.nextBytes()` 均返回状态、可空的名称和可空的值。读到一项时状态是 `XQUERY_NEXT_ITEM`。没有等号时值为 `null`，空值和空名称仍有长度为零的内容。读完后返回 `XQUERY_NEXT_END` 和两个 `null`。两种读法与 `for` 共用游标，`at(index)` 不移动游标。

文本解码失败会抛出 `ValueError`。游标留在原处，可以用 `nextBytes()` 读取这一项的解码字节。两种方法均复制字段，关闭快照后仍可使用。它们省去了每次创建 `QueryParam` 对象的步骤。若只需与已知键值比较，使用 `query.matchesAt`。需要与原容器隔离时可先 `clone()`，在副本上调用 `matchesAt`，最后关闭副本。

旧包按索引返回对象的调用改用 `xhttp.QueryParam.read(query, index)`。返回值保留 `name`、`value` 和 `hasValue`，下标越界抛出 `IndexError`。无等号的 `flag` 对应空引用，带等号的 `tag=` 对应空字符串。只读一项也可以用 `query.textAt(c_size(index))` 直接取得状态、名称和可空值。文本接口要求 UTF-8，遇到任意字节请用 `query.at` 保留原始内容。两种读取方式都会复制返回的字段。

`tools/check_xhttp_query_bench.py` 分别比较直接读取和创建快照后读取四项的代价。两组 C 对照均在借用期内校验字段，`clone_buffer` 组每轮克隆并释放，`reuse_buffer` 组两边都提前准备好备份容器和字段缓冲区，每轮重新复制全部字段并核对字节。xlang 返回的字符串可以在快照关闭后继续使用。

[一次读取 URL 信息](examples/inspect_url.xl)用 `Url.inspect(text)` 取得按值返回的 `UrlInfo`，不持有输入文本，无需关闭。先检查 `Valid`。合法时可读取 `Flags`、`Secure`、`PortKnown`、`Port` 和 `PortIsDefault`。其中 `Secure` 表示 scheme 是 HTTPS 或 WSS，`PortIsDefault` 沿用原生语义，只在显式端口为空或等于默认值且 scheme 有默认端口时为真。省略 HTTPS 端口时 `Port` 为 443，`PortIsDefault` 为假。端口值为 0 时用 `PortKnown` 区分显式零和未知。需要主机名、路径等原文时继续使用 `Url.parse`，用完关闭。

`tools/check_xhttp_url_bench.py` 对照持有 URL、按值查询和手写 C。计时前用错误的主机、路径和合法地址核对探测函数不改动已有错误。Windows x64 静态和动态链接下按值查询均未新增 XRT 分配。测试只覆盖读取上述标志和端口的路径。

[地址的有效端口](examples/url_effective_port.xl) 演示 `Url.valid`、`tryPort` 和 `Origin.sameTuple`。合法的相对地址也可能没有端口，此时 `tryPort` 返回 false 和 0。没有三元组的 null Origin 与任何来源比较都返回 false。`MultipartRanges.tryLength` 返回是否能组成规范的分段响应及所需字节数，范围非法时返回 false 和 0。

[重新配置 SSE](examples/sse_options.xl) 在原来的句柄上更换解析器。新的配置生效后从一条新事件流开始读取。配置无效或新解析器分配失败时会抛出异常，已读入的半条事件、上一条结果和诊断仍然有效。

[恢复响应快照](examples/response_snapshot.xl) 适合从本地缓存、测试数据或独立传输获得已解析的响应。用 `HttpResponse.buffered` 保存正文副本，或用 `delivered` 只记录已经向下游交付的字节数。两个方法均复制头字段和尾部字段，调用方仍负责关闭原集合。默认线路字节数与交付长度相同。对于调用前已经解码的正文，显式传入线路字节数和原始编码标识，快照将移除旧的 Content-Encoding 和 Content-Length。这个操作只记录解码结果。用 `headerValueInto` 按下标读请求或响应的字段值，返回状态和所需长度。状态 1 表示成功，0 表示缓冲区过短，-1 表示下标不存在。

## 正文构造和发送

[生成重复正文](examples/body_repeat.xl) 用 `repeatBodyBytes` 保存一份输入字节，按需生成多个片段。读取器的进度互相独立。读取器关闭后仍可使用已取得的片段，读取下一段前调用 `release()`。重复次数或输入长度为零会得到空正文。总长度溢出或等于未知长度哨兵时抛出异常。

[写入请求文本](examples/request_text.xl) 直接调用 `request.setBody(text)`，默认类型为 `text/plain; charset=utf-8`。传入第二个参数可指定类型，传空字符串保留原有的类型字段。返回 `false` 或遇到内存错误时，原正文与类型均不变。传入空文本会设置长度为零的正文，调用无参数的 `setBody()` 才会清除正文。需要发送任意字节时用 `setBytes`。在循环里使用相同的自定义类型或空字符串时，可将它保存到循环外的字符串变量中，避免每轮创建临时字符串。

[发送文本前的准备](examples/text_body.xl) 演示怎样把正文交给请求。单段文本直接用 `HttpBody.fromText(text)`。旧包曾用 `body = body.appendText(...)` 拼接正文。迁移后先打开 `HttpBodyBuilder`，用 `appendText` 追加或用 `prependText` 在头部插入，检查返回值，再用 `takeBody()` 取得正文。构建器按字节计数，保留 UTF-8 和内嵌零字节。插入开头需要移动已有字节，已知顺序时优先逐段追加。

传入的文本只在调用期间借用。方法会复制有效字节，调用结束后可释放原字符串。请求通过 `setBody` 持有正文，内容类型使用 `setHeader` 单独指定。替换正文或关闭请求不影响之前通过 `body()` 取得并独立持有的正文，用完仍须分别关闭。

[组装正文](examples/body_builder.xl) 用 `HttpBodyBuilder.append` 累积数据，`takeBody()` 成功后把这一块内存转交给正文，原构建器重置为空。[处理背压](examples/stream_transfer.xl) 把构建器交给 `producer.writeTake`，只有返回 `XHTTP_BODY_STREAM_OK` 才移交内存。队列满时原始数据仍归构建器，释放已读片段并等到可以写入后重试。对多个已知长度的字节串，可用 `writeParts` 一次提交一个片段。

[只改变一次请求](examples/override_field.xl) 用 `prepareWithField` 为本次 HTTP/1 请求替换所有同名字段，保留原始请求内容。[编码短响应](examples/encode_reply.xl) 的 `Http1ServerResponse.encode` 在返回前完成序列化并释放所有借用。持续发送正文时用 `fromSource` 生成计划，计划保留正文引用。使用 `output` 读取输出后，通过 `outputConsume` 确认已消费的长度。

`wireBody` 和[移交发送片段](examples/send_wire_chunks.xl)中的 `takeWireChunks` 接受已经编码完成的完整响应字节。调用方负责保证消息格式正确。前者要求非零、已知长度，后者接管有效且互不重复的片段。遇到无效项或内存分配失败时已取出的片段归还原槽。成功后可立即关闭空槽和原读取器。

## 运行示例

先从完整地址得到 HTTP 请求目标，再把相对引用转换成绝对地址。查询示例演示重复键、无值项和查询与表单的两种空格编码。HTTP 参数示例进一步从字段参数中读取带转义的相对 URI。五个示例均可离线运行。安装配套的扩展包后，从 SDK 根目录运行以下命令。直接测试仓库源码时，将 `XLANG_PACKAGE_PATH` 设为 `lib/bindings` 的绝对路径，使用配套的 `xl` 运行 `lib/bindings/xhttp/examples/` 中的文件。

```sh
./xl run extlibs/xhttp/examples/request_target.xl
./xl run extlibs/xhttp/examples/resolve_reference.xl
./xl run extlibs/xhttp/examples/repeated_query_params.xl
./xl run extlibs/xhttp/examples/query_and_form_encoding.xl
./xl run extlibs/xhttp/examples/http_parameter_reference.xl
```

第一个示例打印 `/search?q=tea`。第二个示例打印 `https://example.test/items?limit=2#notes` 及 `/items?limit=2`。查询示例打印 `hot pot` 和 `tag=tea&tag=hot+pot&flag&empty=&page=2`。编解码示例依次打印 `tag=hot%20pot&tag=tea%2Brice` 和 `tag=hot+pot&tag=tea%2Brice`。HTTP 参数示例打印 `../items?limit=2`。Linux 使用 `release/linux_x64/xl` 并设置对应源码搜索路径。

## 原生合同

| 上游入口 | 语言入口与合同 |
| --- | --- |
| `xrtUrlParse`、`xrtUrlAuthorityParse` | `Url.parse`、`Url.parseAuthority`。单次分配存放 `xurl` 和输入副本，原生组件借用这份文本 |
| `xrtUrlDefaultPort`、`xrtUrlPort`、`xrtUrlSchemeIs`、`xrtUrlSecure`、`xrtUrlPortIsDefault` | 默认端口、端口获取和方案判断使用原生逻辑。端口字段使用 `c_ushort`，`explicitPort` 用 -1 表示无可用数值端口 |
| `xrtUrlWrite`、`xrtUrlAuthorityWrite`、`xrtUrlHostWrite`、`xrtUrlTargetWrite` | 四种缓冲区写入入口，接受可写 `Buffer`，使用其当前长度。返回原生成功状态的整数形式及写入长度，原生诊断通过异常传播 |
| `xrtUrlBuild`、`xrtUrlPathNormalizeBuild` | `build`、`Url.normalizePath` 接管同一份原生结果分配及精确长度 |
| `xrtUrlPathNormalize` | `normalizePathInto` 使用调用方缓冲区 |
| `xrtUrlResolve`、`xrtUrlResolveBuild` | `resolveInto` 写入调用方缓冲区，`resolveText` 接管原生结果。`resolve` 另分配一个 `xurl` 所有者并解析该原生结果 |

`Flags`、`Port` 和八个 `xstrview` 字段使用上游布局。通过十个存在位判断显式空组件，例如 `?` 与省略查询。组件读取在原生借用范围内复制文本，关闭 `Url` 后已取得的字符串仍可读取；同一资源的别名一起关闭。`clone` 保留普通解析和 authority 解析的区别。

持有 URL 会增加一次原生所有者分配、一次输入复制，并使用语言句柄的控制记录和调用检查。`resolve` 接管上游输出时增加所有者分配与重新解析。分配式 `authorityText`、`hostText` 和 `target` 先查询长度，再分配并写入，由语言接管。现有外部声明对带输出参数的原生 `bool` 使用内联状态适配，对带长度输出的拥有文本使用显式接管。成本仍需用同版本手写 C 测量。

## 查询参数

| 上游入口 | 语言入口与合同 |
| --- | --- |
| `xrtQueryParamsConfigInit`、`xrtQueryParamsCreate`、`xrtQueryParamsParse`、`xrtQueryParamsClone`、`xrtQueryParamsDestroy` | `queryParamsConfig` 初始化七个原生选项，`QueryParams` 工厂接管原生容器，`clone` 深复制，`close` 交还原生所有权 |
| `xrtQueryParamsClear`、`xrtQueryParamsReserve`、`xrtQueryParamsCount`、`xrtQueryParamsBytes` | 保留容量的清空、预留、条目数及有效解码字节数 |
| `xrtQueryParamsAppendPair`、`xrtQueryParamsAppend`、`xrtQueryParamsSetPair`、`xrtQueryParamsSet` | `appendPair` 和 `setPair` 处理字节和 flags，`appendName` 与 `setName` 写入无等号项。`append` 和 `set` 处理文本键值 |
| `xrtQueryParamsRemove`、`xrtQueryParamsCountName`、`xrtQueryParamsHas` | 按字节区分大小写地筛选名称 |
| `xrtQueryParamsAt`、`xrtQueryParamsGet`、`xrtQueryParamsFind` | `at`、`lookup`、`find` 和 `findRaw` 保留正常结束与条目状态。`get` 按旧式序号返回可空文本 |
| `xrtQueryParamsParseAppend`、`xrtQueryParamsSort`、`xrtQueryParamsCompact` | 原子追加、稳定排序与存储压缩。成功追加的偏移量可由 `parseAppendWithOffset` 读取 |
| `xrtQueryParamsWrite`、`xrtQueryParamsBuild` | `writeInto` 写入调用方缓冲区，`build` 接管原生输出及精确长度 |

查询容器保留重复项、顺序和大小写。详细读取返回 `bytes?`，可保留嵌入的 NUL 和非 UTF-8 数据，并用空字节串与 null 分别表示空值和无值。绑定在调用范围内复制借用的键和值，返回值在容器改动或关闭后仍可读取。`get` 只复制请求的文本值。可变容器绑定使用创建线程资源策略。

`lookup` 与 `find` 附带单独的查找状态，因为现有借用输出物化需要独立的 C 成功状态。桥接成本包括句柄控制记录、每次查找的调用准入，以及返回键和值的字节复制。`append`、`set`、`sort` 和 `compact` 直接调用上游。

[追加失败时定位错误](examples/append_query_safely.xl) 使用 `tryParseAppend(text)` 原子地追加一段查询串。它返回状态和偏移。偏移从本次传入的文本开头算起，以 UTF-8 字节为单位，从零开始，开头的 `?` 也占一个字节。

| 状态 | 偏移含义 |
| --- | --- |
| `QUERY_APPEND_OK` | 读完的总字节数 |
| `QUERY_APPEND_BAD_ESCAPE` | 第一个非法百分号转义中 `%` 的位置 |
| `QUERY_APPEND_LIMIT` | 超出字段数或字节数限制的字段起点 |

失败时保留原来的参数，不会留下半次追加的字段。宽松模式按原生规则保留非法转义字面量。内存分配失败仍抛出异常。`parseAppend` 和 `parseAppendWithOffset` 继续对格式错误及超限抛出异常。

## 原始查询与表单

| 上游入口 | 语言入口与合同 |
| --- | --- |
| `xrtQueryCount`、`xrtQueryValidate` | `Query.count` 计数，`Query.validate` 按 `QueryLimits` 检查条目数、键和值长度 |
| `xrtQueryNext`、`xrtQueryFind` | `Query.next`、`Query.find` 接受文本或字节，保留原生字节偏移及条目、结束状态。键和值在借用范围内复制 |
| `xrtQueryRawWrite`、`xrtQueryRawBuild` | `Query.writeRawInto`、`Query.buildRaw` 保留查询字节。分配式入口返回 `bytes` |
| `xrtQueryWrite`、`xrtQueryBuild` | `Query.writeInto`、`Query.build` 使用 RFC 3986 查询编码和重复项顺序。空格编码为 `%20` |
| `xrtFormEncode`、`xrtFormEncodeNew` | `FormCodec.encodeInto` 写入调用方缓冲区，`encode` 接受文本、字节或 `Buffer` 并接管输出。空格编码为 `+` |
| `xrtFormDecode`、`xrtFormDecodeNew` | `FormCodec.decodeInto` 写入调用方缓冲区，`decodeBytes` 和 `decode` 接管含精确长度的原生分配，`decodeText` 执行 UTF-8 转换 |
| `xrtFormParse` | `FormCodec.measure` 查询字段数。`parse` 支持 `FormLimits`，在拥有型 `FormFields` 的内部缓冲区完成原位解码。`FormIndex.parseInPlace` 直接解码调用方的 `Buffer` |
| `xrtFormFind` | `FormCodec.findSize`、`FormCodec.findInto` 保留原生查找状态、后续偏移与解码长度 |
| `xrtFormWrite`、`xrtFormBuild` | `FormCodec.writeInto`、`FormCodec.build` 按顺序组装字段，可保留重复名称和空值 |

四种写入方法接收按列排列的名称、值和适用的查询 flags。`count=-1` 要求各列等长。显式数量在现有投影规则下选取可用前缀。编译器为非空输入分配一个原生记录数组并逐项写入指针和长度，字段内容由调用范围保活。查询额外扫描记录，将无等号项的空值转换为上游要求的空指针，必要时另分配并复制记录数组。

[读取第二个同名表单字段](examples/repeated_form_values.xl)先把两个标签编码为 `tag=hot+tea&tag=tea%2Brice`。空格写成 `+`，字面加号写成 `%2B`。第一次调用 `FormCodec.findSize` 返回的偏移是下一次搜索的起点。把它传给 `findInto`，按返回长度缩短缓冲区，就能读到 `tea+rice`。这个值已经解码，再次解码会把加号变成空格。

[原位解码表单](examples/form_in_place.xl) 先用 `FormCodec.measure(input)` 预检可写缓冲区并计算字段数，不修改输入。用这个数量创建 `FormIndex.open(capacity)` 后，`parseInPlace(input)` 在原来的字节位置解码，返回字段数。这两步都可再传入 `FormLimits`。示例输出 `space 32` 和 `sample 2 0 255`。

`at(i)` 返回 `FormRange`，其中 `NameOffset`、`NameBytes`、`ValueOffset`、`ValueBytes` 都按字节计算。加号解码为空格，百分号编码解码后可能缩短。缓冲区总长不变，空隙里可能残留原始字节。只读取返回的范围。索引不持有输入，修改或复用缓冲区后，旧范围不再代表原内容。

使用 `tools/check_xhttp_form_info_bench.py --workload form_index` 可复测字段计数和复用索引。两侧在每轮原位解析前都恢复输入，解析后核对同一对二进制字节。

索引可以重复使用，`close()` 释放索引。字段过多、格式错误或超出限额会抛错，输入保持原样，索引计数清零。需要保留编码原文时可以用下方的复制方式。

`FormCodec.parse` 先查询字段数，再分配一块连续内存保存原生记录和输入副本，随后调用原生解析。`FormFields.at` 复制键和值，可以在 `close` 后读取已取得的字节。分配式字节输出由语言对象接管，`decode` 为 `Buffer` 创建描述记录并转交原生数据指针。跨调用的桥接成本仍待用同版本手写 C 对照测量。

## HTTP 字段参数

| 上游入口 | 语言入口与合同 |
| --- | --- |
| `xrtHttpParamNext`、`xrtHttpNameValueNext`、`xrtHttpParamCount`、`xrtHttpParamFind` | `HttpParameters.next`、`nextSeparated`、`count`、`find`。迭代保留原生字节偏移，查找验证全部后缀 |
| `xrtHttpDirectiveNext`、`xrtHttpDirectiveCount`、`xrtHttpDirectiveFind` | `HttpParameters.nextDirective`、`countDirectives`、`findDirective` 解析可含空成员的逗号指令列表 |
| `xrtHttpQuotedValid`、`xrtHttpQuotedRead`、`xrtHttpQuotedWrite`、`xrtHttpQuotedBuild` | `QuotedString.valid`、`readInto`、`writeInto`、`build` 使用原生引号与 quoted-pair 规则，接受和返回字节 |
| `xrtHttpParamWrite`、`xrtHttpParamBuild` | `HttpParameters.writeInto` 写入调用方缓冲区，`build` 接管原生分配。省略值、token 与 quoted-string 由 flags 指定 |
| `xrtHttpParamTokenValid`、`xrtHttpParamTokenEqual`、`xrtHttpParamHostValid`、`xrtUrlParamValid` | `HttpParamValue.tokenValid`、`tokenEqual`、`hostValid`、`uriReferenceValid` 直接验证解码后的语义值 |
| `xrtHttpParamValueWrite` | `HttpParamValue.writeInto` 解码语义值。传空缓冲区引用可查询精确长度 |
| `xrtHttpParamValueCursorInit`、`xrtHttpParamValueNext` | `HttpParamValue.cursor` 创建游标，`reset` 从头开始，`next` 返回状态、原始字节偏移和解码字节。`close` 释放游标 |

列表输出将借用的名称和值复制为独立字节。值保留线路上的反斜杠转义，省略值为 null，显式空字符串为非空引用。同步谓词和解码使用编译器在栈上填写 `xhttpparam`，借用现有字节。游标需要跨调用保留稳定地址，使用一次原生分配保存描述符、游标及输入副本，并受创建线程的资源策略保护。构建结果按精确长度接管原生分配，保留 HTTP 的非 UTF-8 字节。

带原生诊断的非法输入或缓冲区不足通过语言异常传播。`writeInto` 和 `readInto` 可先用默认的 null 缓冲区查询长度。原生失败时写回的所需长度和游标偏移仍待通过通用外部结果约定公开。

## 验证范围

```powershell
python tools/check_xhttp_url.py --xl release/win_x64/xl.exe --out build/xhttp-url-verification
```

脚本核对快照及常量，以 JIT 和独立 AOT 运行九组合同与分配失败检查，通过 JIT 运行五个基础示例，并通过 JIT 和独立 AOT 运行四个头字段与协商示例。隔离运行树的归档验证使用 `--default-package`。以下三份回执记录最初的候选范围。 [URL 验收回执](../../../dev/release-materials/provenance/xrt-xhttp-url-candidate-20261204.json) · [查询参数验收回执](../../../dev/release-materials/provenance/xrt-xhttp-query-params-candidate-20261204.json) · [原始查询与表单验收回执](../../../dev/release-materials/provenance/xrt-xhttp-query-form-candidate-20261204.json) · [HTTP 参数验收回执](../../../dev/release-materials/provenance/xrt-xhttp-parameter-candidate-20261204.json)

## 头字段集合

`HttpHeaders` 对应原生 `xhttpheaders`，持有各字段的名称和值，并保留原来的顺序、拼写、重复字段、空值与非 UTF-8 字节。名称匹配按 HTTP 规则忽略 ASCII 大小写。`unique` 在发现重复时传播原生错误，`firstValue` 按 `bytes?` 区分缺失和空值。`at` 与 `nth` 复制请求的字段，可在修改或关闭后保留。可变容器使用创建线程的资源策略。

`parse` 解析完整字段块。`addBlock` 原子追加，非法字段与分配失败都保留原有字段。`clone` 深复制，`swap` 交换完整字段与配置。`writeInto` 可查询总长度或写入调用者的缓冲区，`build` 接管原生分配。连续的 `xrtHttpHeadersData` 借用范围用于本包的协商接口。面向语言调用方的批量借用、`xrtHttpHeadersGetAll` 的有界数组输出以及解析异常中的原生偏移仍待映射。

使用 `./xl run extlibs/xhttp/examples/assemble_response_headers.xl` 运行头字段练习。示例输出 `Content-Type: text/plain` 和两行顺序保留的 `Set-Cookie`。 [组装响应头](examples/assemble_response_headers.xl)

## 语言协商

`HttpLanguage` 覆盖原生的范围与标签校验、Basic Filtering、单字段和重复字段迭代、匹配详情、有效权重、按服务端偏好选择及 Lookup。游标和匹配详情保留原生数值字段，权重以千分数表示。协商读取 `HttpHeaders` 的原生连续字段，不复制输入字段。调用方的语言候选列表由编译器投影成单个原生 `xstrview` 数组。

使用 `./xl run extlibs/xhttp/examples/choose_response_language.xl` 运行协商练习。同一请求用两种规则选择语言。基本过滤要求范围能匹配候选标签，`zh-Hant-TW` 不能匹配较短的 `zh-Hant`，于是 `selectTag` 选中第二个字段里的 `en`。本站采用 `lookup`，允许首选范围逐级回退，响应输出 `Content-Language: zh-Hant` 和 `Vary: Accept-Language`。 [选择响应语言](examples/choose_response_language.xl)

## MIME 与媒体类型协商

`Mime.byExtension` 和 `byPath` 查询原生扩展名表，接受字符串或原始字节。未知扩展名返回 null。`typeForPath` 使用原生 C 字符串入口，默认类型为 `application/octet-stream`。`MediaType.parse` 严格解析媒体类型与参数，重复参数名称或无效引号传播原生诊断。结果持有一份输入副本，可读取 subtype 和结构化语法后缀，查找参数，判断是否适合压缩，以及写入调用方缓冲区或接管原生构建的字节。 [检查 MIME 类型](examples/inspect_mime_type.xl)

`MediaRange` 使用一个可复用的原生结果槽。`read` 返回单字段的后续字节位置，`readHeaders` 返回跨重复 `Accept` 字段的游标。每个成功范围拥有类型、子类型与参数文本的副本，保留原生具体度及千分权重。原生解析到末尾或返回格式错误时清空结果。扩容失败时保留上一条范围和先前游标，可用同一输入重试。`parameterNext` 跳过权重参数 `q`，`matchType` 直接调用原生范围匹配。范围槽由创建线程操作。

`HttpAccept` 在宿主借用范围内使用头字段集合的原生连续字段。`matchType` 返回决定权重的字段位置、顺序、参数数和具体度。`selectType` 在同权重时保留服务端候选顺序，合法的零权重不产生协议错误。 [选择响应媒体类型](examples/choose_response_media_type.xl)

## 正文、读取与组合

`HttpBody.empty()` 创建可重放的空正文，`HttpBody.copy(bytes)` 复制输入，`borrowBodyBytes(bytes)` 保留原有不可变字节的引用。打开同一个可重放正文会取得独立的读取器。`copyView()` 复制连续正文，空正文返回空字节，组合或自定义正文返回 null。

`HttpBodyReader.nextInto(limit, chunk)` 每次最多读取指定字节数。返回 `XHTTP_BODY_DATA` 时，`HttpBodyChunk` 持有独立租约，可跨越正文和读取器关闭。用 `copy()` 得到独立字节，用 `release()` 归还租约后复用结果槽。已有租约的槽会拒绝读取，原租约和读取位置保持有效。`readInto(Buffer)` 直接使用调用方缓冲区，其元组中的长度限定此次有效数据。 [逐块读取正文](examples/read_body_in_chunks.xl)

异步来源返回 `XHTTP_BODY_AGAIN` 后，可取一次 `waitReadable()`。Future 完成后重新尝试读取，来源可能再次返回 `AGAIN`。`cancel()` 向原生令牌发出取消请求，完成时机由来源决定。读取器失败后保留原诊断，可用 `hasCause` 和 `raiseCause()` 查询与传播。正文、读取器、分块、Future 和片段容器遵循创建线程约束。

`HttpBodyParts` 可按任意顺序添加子正文与字节。添加字节时固定输入所有权，`build()` 由原生实现复制字节片段并持有子正文引用。构建后可以关闭输入对象和片段容器。组装继续保留子正文的可重放标志与未知长度。 [组合响应正文](examples/compose_a_response_body.xl)

原生归档和共享库包含自定义来源、裸地址借用、`xrtMalloc` 缓冲区移交和自定义释放过程。xlang 可用 `HttpBodyBuilder.takeBody()` 移交缓冲区，用 `repeatBodyBytes` 从固定模式按需供给正文。

### 按需生成正文

[按偏移量生成数据](examples/generate_body.xl)使用 `HttpBody.generate(length, replayable, source)`。长度以字节计，未知时用 `XHTTP_BODY_UNKNOWN`。每次打开正文都会创建新的读取器。不可重放的正文只允许打开一次。

- `source` 接收仅在本次回调内有效的 `HttpBodyRead`。`offset` 是当前读取器已经交付的字节数，`limit` 是本次能交付的最大字节数。
- 每次调用用 `supplyBodyBytes(request, data)` 交出非空字节，或用 `supplyBodySlice(request, data, start, count)` 交出其中一段。到达末尾时执行 `request.finish()`。三种操作必须恰好选择一次。单次输出不得超过 `limit`。已知长度的正文还会检查实际交付的总字节数。
- [分别读取同一条记录](examples/replay_body_slices.xl)演示独立的偏移量。分块保留原字节的引用，无需提前切片。关闭正文和读取器后仍能读到已交出的分块，使用完应及时释放。
- 回调应快速返回，暂时没有数据的异步生产者使用 `openBodyStream`。不能递归读取同一个读取器或让嵌套读取复用同一个输出槽。异常会使当前读取器失败，可用 `raiseCause()` 取回原因。
- 原生客户端可能在工作线程上请求数据。可重放时应按偏移量返回一致的内容，并保证共享状态的并发安全。避免在闭包中保存正文自身或使用其他线程专属的对象。

[客户端回环测试](../xhttp-client/test/generated_retry.xl)在提交后立即关闭请求和正文，核对可重放的 PUT 重试以及单次流式上传。

## 流式正文

`openBodyStream()` 返回一对可独立关闭的 `HttpBody` 和 `HttpBodyStream`。正文长度未知，只允许一次打开读取器。生产端的 `finish()` 发布 EOF，已入队的数据仍会交付。最后一个生产端引用关闭时也会发布 EOF。消费端关闭后，生产端的正常写入返回 `XHTTP_BODY_STREAM_CLOSED`。 [生产流式正文](examples/produce_streamed_body.xl)

`HttpBodyStream.defaults()` 提供 1 MiB 和 256 个分块的原生硬预算。`write(bytes)` 复制载荷。`writeBodyStreamBytes(producer, bytes)` 固定不可变字节的所有权，仅在写入成功时将租约交给原生流。两种写法都区分成功、背压、关闭与失败。预算包含排队数据和尚未归还的分块租约，分段读取在最后一段归还后释放该节点的预算。收到 `XHTTP_BODY_STREAM_AGAIN` 后，`waitWritable()` 返回共享的可写性 Future。完成表示应当重试，调用方负责释放自己取得的 Future 引用。 [等候容量后重试](examples/wait_for_body_stream_capacity.xl)

`info()` 返回并发快照。`fail(error)` 将已有 xlang 错误完整传给原生流，错误成为稳定生产失败的原因，尚未交付的队列会被清空。语言句柄遵循创建线程约束，原生多生产者并发合同由独立 C 测试验证。`writeTake` 接管构建器数据，`writeParts` 用多个片段填充一个分块。

### 按实际可用的队列空间生成正文

调用 `producer.build(size, fill)` 先预约一个定长分块，成功后在调用线程同步执行一次 `fill`。`size` 是非零字节数。队列暂时没有空间时返回 `XHTTP_BODY_STREAM_AGAIN`，不会调用回调。读端释放分块后可重试。同一线程负责读写时，应先让读端取得进展。生产端或消费端关闭时，检查 `XHTTP_BODY_STREAM_CLOSED`。只有返回 `XHTTP_BODY_STREAM_OK` 才能认定入队成功。

- [写入一个二进制分块](examples/build_a_binary_record.xl) 用 `append(string)` 写入 UTF-8 文本、`appendByte` 写单字节、`append(bytes)` 写原始数据。`remaining` 表示可用字节数。
- [队列满后恢复写入](examples/resume_body_fill.xl) 在循环外创建回调，复用固定片段。回调通过共享游标获取下一条记录的编号，发送端只在提交成功后推进游标。

回调参数 `HttpBodyOutput` 仅本次调用有效。写满后返回 true。少写、越界、返回 false 或抛出错误都会撤销本次预约，读端不会看到部分记录。越界后即使回调自行捕获错误，也不能提交该分块。用户回调在队列锁之外运行，执行期间关闭流可能令提交失败。

[行为测试](test/body_fill_contract.xl)及[分配失败测试](test/body_fill_allocations.xl)覆盖预约、失效和回滚。`tools/check_xhttp_body_fill_bench.py` 在同一可执行程序里比较复用回调、队列满、直接复制与每次重新创建回调四种情况。计时不含队列的创建和销毁。

## 正文压缩与解压

`HttpBodyCoding.deflate` 和 `inflate` 创建可继续编排的流式正文。压缩支持 raw DEFLATE、zlib 和 gzip，默认输出 gzip。显式解压支持这三种格式及兼容 HTTP deflate 的自动识别。变换持有来源的独立引用，保留来源的可重放能力，每个读取器单独创建编解码器。异步来源的 `AGAIN` 和可读性 Future 沿链传递。 [压缩为 gzip 正文](examples/gzip_a_body.xl)

`HttpBodyCoding.decode` 接受单一字段值或整个 `HttpHeaders`，按重复 `Content-Encoding` 字段中的编码逆序解码。`HttpBodyDecodeResult.status` 保留原样、已解码和不支持三种正常结果。遇到未知编码时返回整个原始正文。用 `body()` 获取独立引用，结果关闭后该正文仍可读取。 [按 Content-Encoding 解码](examples/decode_content_encoding.xl)

配置保留原生读块大小、待交付队列上限、压缩级别、策略和窗口参数。解压默认每层最多输出 64 MiB，内容解码默认最多处理四层编码。`inflateDefaults()` 的 `Inflate.OutputLimit` 控制单层输出上限，`decodeDefaults()` 的 `Inflate.Inflate.OutputLimit` 和 `MaxCodings` 控制每层输出和总层数。损坏、截断和超限由原生读取器报告，重试会返回同一错误。

## 编码协商与字段检查

`HttpEncoding.acceptDefaults()` 表示请求未发送 `Accept-Encoding`。存在但为空的字段允许 `identity`，gzip 和 deflate 的质量为零。`addAccept()` 返回合并后的值，`parseAccept()` 直接读取 `HttpHeaders` 中的重复字段。质量以千分数表示，重复编码取最高质量。用 `select()` 传入服务端实际支持的编码，可在同权重时指定偏好。 [选择响应编码](examples/choose_response_encoding.xl)

`plan()` 返回字段数、编码层数、可解码层数、未知层数和合并后的字节数。`next()` 按字段出现顺序读取，保留 token 的原始字节，并将未知编码的值标记为 `XHTTP_CODING_NONE`。返回的 token 拥有自己的字节，关闭头字段后仍可使用。 [检查 Content-Encoding](examples/inspect_content_encodings.xl)

`writeContentInto(headers)` 查询所需空间，传入 `Buffer` 后在现有范围写入，以逗号和空格合并字段值。空间不足会传播原生范围错误，输出内容保持原样。所需大小可用查询入口获得，异常中的附加原生大小槽仍待编译器映射。

这组接口直接接收 `xhttp.HttpHeaders`。它与内置 HTTP 标准库使用同一组驻留 XRT 协商函数。

## 构建客户端请求

`HttpRequest.open()` 接受绝对 HTTP 或 HTTPS URL 文本或已有 `Url`。构建器持有方法、解析后的 URL、头字段和正文引用。原始 URL 保留片段，`target()` 返回由路径与查询组成的目标。方法和 URL 校验失败时继续保留之前的值。可用 `HttpHeadersConfig` 为请求设置头字段限额。 [构建 JSON 请求](examples/build_client_request.xl)

`addHeader()` 保留重复字段，`setHeader()` 合并同名字段，`header()` 复制第一个值。空值和缺失字段分别返回空字节与 null。`copyUrl()` 和 `copyHeaders()` 返回独立快照，`body()` 返回独立的原生正文引用。`clone()` 复制方法、URL 与头字段并共享正文引用，保留正文自身的可重放规则。

`setQueryParams()` 替换查询组件并保留 URL 片段，空参数表表达显式空查询。`setForm()` 按上游规则设置 URL 编码正文和唯一的 `Content-Type`。`setBytes()` 复制字节并按需设置类型，`setBody()` 保留正文引用，省略参数可清除正文。发送阶段的分帧属于后续 HTTP/1 准备层。 [构建查询与表单请求](examples/build_form_request.xl)

[编辑请求头和 Trailer](examples/edit_request_fields.xl) 先输出 `2 1`，再输出 `ready`。`request.editHeaders()` 返回 `HttpRequestFieldEditor`。在编辑器上追加两个同名字段后，通过请求合并它们。编辑器能看到这次修改，提前调用 `clone()` 得到的副本仍有两个字段。

编辑器可以跨调用复用。`reserve` 预留空间，`countName` 统计同名字段，`firstValue` 和 `at` 返回字段的字节副本。`add`、`set`、`remove`、`clear` 和 `compact` 直接作用于请求。不要单独关闭编辑器。关闭请求后再使用编辑器会抛错。需要长期保留整个容器时可用 `clone()` 或 `request.copyHeaders()`，用完后关闭副本。

用 `tools/check_xhttp_request_text_bench.py --workload request_fields` 对比同一请求的一对头字段和 Trailer。`reuse` 先取得编辑器，反复统计同名字段。`borrow` 每轮重新借用，`copy` 每轮创建并释放独立副本。`edit` 先取得编辑器，每轮清空、重新追加并核对数量。`reuse` 和 `edit` 不计入初次取得编辑器的成本。

## HTTP/1 线路准备与 Trailer

`HttpRequest.prepare()` 冻结原生 HTTP/1.1 请求计划。可以使用自动、原始路径、绝对 URL、authority、星号或自定义目标。自定义目标参数按原始字节传入，缺省目标与显式空目标遵循原生校验规则。计划保存原始 URL、实际目标及来自 URL 的连接端点。原请求修改或关闭后，计划中的线路字节和正文引用仍有效。

`Http1RequestPlan.head()` 返回独立的请求头字节。分帧模式区分无正文、定长和 chunked，是否等候 100 Continue 和是否关闭连接也由原生准备层决定。固定长度、用户头字段或方法冲突会在准备时报告原始错误。 [准备固定长度请求](examples/prepare_http1_request.xl)

`addTrailer()`、`setTrailer()` 和 `removeTrailer()` 修改请求 Trailer。生成的 chunked 计划冻结 Trailer 声明与 `endChunk()` 的终块字节。定长正文附带 Trailer 时也可生成 chunked 线路。非 chunked 计划的 `endChunk()` 返回空字节。`acceptTrailers()` 原子地补齐接受响应 Trailer 所需的 `TE` 和 `Connection`，重复调用保持幂等。 [准备带 Trailer 的 chunked 请求](examples/prepare_chunked_request.xl)

`request.trailers()` 返回只读的 `HttpRequestFields?`。尚未创建容器时返回 `null`。`request.editTrailers()` 在首次调用时创建容器并返回可写编辑器。`clearTrailers()` 清空内容后，已有视图仍可复用。关闭请求会同时结束读写视图的借用。已经通过 `prepare()` 生成的计划不受后续修改影响。

计划生成接口向 C 提供最终目标处的字段回调。语言侧的回调写入仍待映射。

## 通过传输驱动 HTTP/1 交换

`Http1Exchange.open(request)` 准备请求并将该计划交给原生交换器。可传入 `defaults()` 返回的配置，分别设置报文头、字段存储、正文、Trailer 和信息响应限额。默认缓冲正文的上限为 64 MiB。请求构建器可以在打开交换后关闭。

调用 `output(maxBytes)` 从交换器取得线路片段，按传输实际接受的字节数调用 `outputConsume(count)`。`XHTTP1_OUTPUT_AGAIN` 表示正文生产者暂时没有数据，可用 `outputWait()` 取得一次可读通知。`XHTTP1_OUTPUT_CONTINUE` 表示需要处理服务端的 100 Continue 或按上层超时策略调用 `allowContinue()`。语言侧的输出片段是独立字节，输出复制失败时可重新取得当前片段。

运行 [等待上传许可](examples/wait_for_continue.xl)，跟踪同一个三字节正文 `tea`。例子用内存里的字节模拟服务器回复和等待超时，无需联网。

- 收到 `100 Continue` 后发送正文，打印 `continue 204 body bytes 3`。
- 等待期限已到且调用方允许继续时，调用 `allowContinue()`，打印 `timeout 204 body bytes 3`。等待时间由传输层决定。
- 收到最终答复 `417 Expectation Failed` 后直接取回响应，打印 `refused 417 body bytes 0`。此时输出已经结束，上传没有完成。

可以把第一条回复里的 `100 Continue` 改成 `103 Early Hints`。这时交换器仍会要求等待，例子中断言正文已经就绪的那一行会失败。[交换器测试](test/exchange_contract.xl) 展示了先收到 103、再收到 417 时如何处理。

`feed(input, endOfInput)` 接受任意分片，返回状态和已处理或缓冲的前缀长度。返回 `XHTTP1_FEED_ERROR` 时仍可读取该长度，通过 `raiseCause()` 传播原生诊断。只有可靠传输正常结束时才传入 `endOfInput=true`。完成或升级后，未接受的外部后缀由传输持有。已缓冲的后缀可从 `remainder()` 取得。连接复用还要求调用方检查外部剩余输入。

`takeResponse()` 在完成或升级后移交响应所有权。关闭交换后，响应仍可查询状态、重复头字段、正文和 Trailer。用 `body()` 取得原始字节，用 `bodyText()` 读取原生 C 文本。头字段和 Trailer 也可以复制为独立容器。 [用本地 TCP 交换一条 HTTP/1 消息](examples/exchange_over_loopback_tcp.xl)

原生 ABI 保留从预先构建的计划接管所有权、同步事件回调、借用输出及借用未完成响应的入口。语言层的计划移交、同步事件和可跨调用的借用仍需对应的所有权映射。生产客户端的 TCP/TLS 连接、池和策略位于后续 `xhttp-client` 包。

## Cookie 字段与 Set-Cookie

`CookieField.next(bytes, offset)` 依次读取请求 Cookie 字段，保留空值，并以状态区分字段项与结束。返回的名称和值各自拥有字节。

`parseSetCookie(bytes)` 使用上游用户代理解析规则，保留输入字节供解析结果借用。返回对象可查询存在位、SameSite、Priority 和原始属性。字段 getter 返回可以独立保存的字节。`SetCookie.validate()` 可检查服务端生成语法，`parseDate()` 返回 XRT `xtime` 毫秒值。 [读取 Set-Cookie 属性](examples/inspect_set_cookie.xl)

候选提供请求 Cookie 的整段解析与写出、Set-Cookie 的结构化写出，以及逐条读取响应 Set-Cookie 的原生入口。语言层使用 `build` 或 `writeInto` 组装字段，通过 `SetCookie.attributeNext` 遍历原始属性。Cookie 的持久化、请求选择和字段批量接收属于 [xhttp-policy](../xhttp-policy/README.md)。

Set-Cookie 成本对照中，C 使用栈上借用记录，xlang 固定原输入、发布拥有型对象并关闭。双平台每次的中位耗时分别为 150–196 纳秒和 3.01–9.07 微秒。xlang 的每组 20,000 次多 60,001 次堆分配，主要涉及解析记录及受管所有权。 [Cookie 字段与 Jar 验收回执](../../../dev/release-materials/provenance/xrt-xhttp-policy-cookie-jar-candidate-20261205.json)

## 缓存字段与新鲜度

`CacheFields.control()` 读取头字段容器、请求或响应中的 `Cache-Control`。结果保留重复项和无效项的计数及标志。`next()` 返回游标和独立拥有的名称、值字节，关闭头字段容器后仍可读取。`addControl()` 在已有记录的副本上追加一条字段，解析失败可继续使用原记录。

`CacheFields.time()` 读取 `Date`、`Age`、`Expires`。`Date`、`Expires` 和传入 `currentAge()` 的接收时间使用与 `xrtNow()` 相同的 XRT `xtime` 毫秒基准。`currentAge()` 的三个单调时钟输入以秒计，线上 `Age` 和 `CurrentAgeSeconds` 也以秒计。计算得到的年龄区间、`CurrentAge` 和新鲜期以毫秒计。`freshness()` 在共享模式优先使用有效的 `s-maxage`。计算保留上游的缺失和无效状态。

先用固定时钟计算响应年龄，再将年龄和新鲜期交给策略包。 [计算缓存响应年龄](examples/measure_cached_response_age.xl) · [决定是否复用缓存响应](../xhttp-policy/examples/decide_whether_to_reuse_response.xl)

两平台静态与动态候选的同产物对照中，同时解析缓存指令和时间为 C 的 1.60–1.81 倍。复用记录计算年龄和新鲜期在 xlang 中为 0.53–2.45 微秒，C 为 31–59 纳秒。每组 20,000 次的两项对照均比 C 多一次分配，重分配计数相同。 [缓存字段与决策验收回执](../../../dev/release-materials/provenance/xrt-xhttp-policy-cache-decisions-candidate-20261205.json)

## Vary 与转发前的字段检查

`VaryFields.plan()` 汇总重复的 `Vary` 字段，区分缺失、空字段、名称、星号和混合列表。`next()` 按线路顺序读取成员并返回新游标。`find()` 按不区分大小写的字段名查找，命中后仍验证整个列表。两种读取返回独立名称字节。`writeInto(headers)` 查询原序合并所需的字节数，可用同一方法将内容直接写入调用方 Buffer。 [读取 Vary 选择维度](examples/inspect_vary_dimensions.xl)

`ForwardFields.hopField()` 同时检查固定逐跳字段和 `Connection` 提名的字段。`maxForwardsUpdate()` 区分本节点处理和继续转发。继续转发时先减一，再应用本地上限。计数以非空十进制原生解析并写出，保留 64 位范围及诊断。 [准备转发 OPTIONS 请求](examples/prepare_forwarded_options.xl)

两种写入都支持先查询大小，短缓冲区失败时保留原内容。xlang 以异常传播该次原生错误，调用方通过独立的尺寸查询取得所需长度。

从SDK 根目录用已安装该包的 `xl` 运行示例。

```sh
./xl run extlibs/xhttp/examples/inspect_vary_dimensions.xl
./xl run extlibs/xhttp/examples/prepare_forwarded_options.xl
```

第一个示例依序打印 `Accept-Language` 和 `Accept-Encoding`。第二个示例保留 `Accept application/json`，将转发预算减为 `Max-Forwards 3`。

双平台同产物 C 对照使用五组各 20,000 次。汇总 Vary 为 C 的 1.34–1.71 倍。两边都复制首个字段名时，xlang 为 2.93–3.93 倍。复用 Buffer 合并写出为 2.00–2.70 倍，判断逐跳字段为 1.58–2.19 倍。更新并写出 `Max-Forwards` 耗时为 0.58–1.51 微秒，C 为 21–26 纳秒。每组五项各比 C 多一次堆分配，重分配次数相同。 [Vary 与转发候选回执](../../../dev/release-materials/provenance/xrt-xhttp-vary-forward-candidate-20261205.json)

## 实体标签与条件请求

`EntityTag.parse()` 返回独立的 opaque-tag 字节和弱标签标志。`tryParse()` 遇到非法线路值时返回空引用，有效的空标签仍返回空字节。`next()` 可读取条件字段列表，区分普通标签、星号和列表结束。强比较要求两边都是强标签，弱比较只比较不透明字节。列表查找在命中后继续验证剩余条目。 [比较强弱实体标签](examples/compare_entity_tags.xl)

`EntityTag.writeInto()` 可查询长度或写入调用方 Buffer，短写失败保留原内容。`build()` 将 XRT 分配的线路字节移交给 xlang，结果不含 C 结尾零字节。

`Preconditions.representation()` 初始化表示事实。设置 `HasETag` 后，将标签正文和弱标签标志交给 `evaluate()` 或 `ifRangeMatch()`。修改时间使用与 `xrtNow()` 相同的 XRT `xtime` 毫秒基准。原生决策保留继续处理、304 和 412，`ifRangeMatch()` 的正常不匹配返回 false。函数只在调用期间借用请求头和标签正文。 [评估条件请求](examples/evaluate_conditional_request.xl)

从SDK 根目录用已安装该包的 `xl` 运行示例。

```sh
./xl run extlibs/xhttp/examples/compare_entity_tags.xl
./xl run extlibs/xhttp/examples/evaluate_conditional_request.xl
```

第一个示例打印原弱标签和 `weak match only`。第二个示例对相同验证器打印 `GET 304` 和 `PUT 412`。

两平台的静态与动态候选使用同产物手写 C 对照，各取五组 20,000 次的中位数。两边都复制解析后的标签时，xlang 为 C 的 2.94–3.90 倍。构建并接管原生结果为 1.49–1.73 倍，完整列表匹配为 1.75–1.99 倍，条件求值为 2.00–2.48 倍，`If-Range` 强标签匹配为 3.32–3.96 倍。每项整组比 C 多一次堆分配，重分配次数相同。 [验证器候选回执](../../../dev/release-materials/provenance/xrt-xhttp-validators-candidate-20261205.json)

## Origin 来源

`Origin.parse()` 读取单个线路值。`fromHeaders()` 读取唯一 Origin 字段，缺失时返回空引用。`fromUrl()` 提取来源三元组，结果在关闭原 URL 后仍可使用。`same()` 按上游规则比较 scheme、host 和有效端口，线路上的 `null` 始终与另一个来源不同源。 [从 URL 提取来源](examples/derive_origin_from_url.xl) · [读取请求来源](examples/read_request_origin.xl)

`OriginCursor.open()` 保存历史 Origin 列表的线路字节。`nextInto()` 在首次公布项目之前验证完整列表，成功后更新调用方的结果槽和游标。结果槽拥有当前项目，关闭游标后仍可使用。失败和读取结束时保留上一次结果。

`writeInto()` 和 `writeListInto()` 可查询准确字节数或写入 Buffer，短缓冲区失败时保留原内容。`build()` 和 `buildList()` 接管上游分配的规范字节。列表调用临时固定每个 Origin 的原生引用，再投影为上游需要的连续描述符数组。

用已安装该包的 `xl` 从SDK 根目录运行两个示例。

```sh
./xl run extlibs/xhttp/examples/derive_origin_from_url.xl
./xl run extlibs/xhttp/examples/read_request_origin.xl
```

第一个示例打印 `https://app.example`。第二个示例打印 `same origin https://app.example`。

两平台的静态与动态候选使用同产物手写 C 对照，各取五组 20,000 次的中位数。拥有型解析并关闭为 C 的 5.94–7.35 倍，打开列表游标并取得首项为 3.53–4.45 倍，复用两个 Origin 比较为 2.16–2.96 倍。复用 Buffer 写出单项为 3.60–8.15 倍，写出两项列表为 6.80–10.75 倍。解析、游标和列表写出每组各多 40,001 次堆分配，比较和单项写出每组各多一次，重分配计数相同。 [Origin 候选回执](../../../dev/release-materials/provenance/xrt-xhttp-origin-candidate-20261205.json)

## 字节范围与 multipart 响应

`ByteRanges.parse()` 将 `Range` 拆为范围单位和集合，返回值各自拥有字节。应用确认支持该单位后，可以用 `next()` 读取闭区间、开放区间及后缀长度。`resolve()` 按表示长度裁剪，两个有效端点均为包含式下标。普通越界返回 `XHTTP_RANGE_UNSATISFIED`，零长度表示上的非零后缀返回 `XHTTP_RANGE_EMPTY`。`tryParse()`、`tryNext()` 与 `ContentRanges.tryParse()` 用结果值报告无效线路输入。

`resolveInto()` 使用调用方 `Buffer`。先用 `count()` 统计完整集合，再将 Buffer 的长度设为至少 `count * recordSize()` 字节。上游排序并合并范围，`mergeGap` 指定额外允许合并的间隔字节数。结果给出有效记录数与选中的总字节数，只读取 `recordAt()` 的前 `count` 个有效位置。使用 `writeInto()` 时，传入 `null` 或无存储的空 Buffer 可查询长度，传入有存储的 Buffer 按其当前长度写入。`build()` 接管上游分配的规范字段值。

`ContentRanges` 保留满足状态、完整长度是否已知及 64 位端点。`MultipartRanges.length()` 要求按起点递增的非重叠范围。`headWriteInto()` 写入某个 part 的边界及字段，应用接着写该 part 的字节，随后写入 `endWriteInto()` 产生的 CRLF。整个正文以 `closeWriteInto()` 结束。空媒体类型使用 `application/octet-stream`。

用已安装该包的 `xl` 从SDK 根目录运行两个示例。

```sh
./xl run extlibs/xhttp/examples/apply_byte_range.xl
./xl run extlibs/xhttp/examples/build_multipart_ranges.xl
```

第一个示例打印 `206 Content-Range bytes 3-9/10`。第二个验证 multipart 正文和测量长度一致，并打印 `multipart parts 2`。 [字节范围候选回执](../../../dev/release-materials/provenance/xrt-xhttp-range-candidate-20261205.json)

相同原生库的手写 C 对照覆盖独立拥有的解析结果、`Range` 构建、复用记录缓冲区的范围集合解析、multipart 长度测量和 part 头部写入。构建和测量经当前编译器投影定长记录数组，每次调用复制全部记录并分配一次临时存储。集合解析及 part 头部写入直接使用原缓冲区。两平台的耗时和分配计数收录在候选回执中。 [基准源码](bench/range_workload.xl) · [手写 C 对照](bench/range_reference.c)

## HTTP 认证字段与扩展参数

`HttpAuth.parse()` 严格读取一份凭据，返回 scheme、参数种类和可选数据，保留无数据、token68 及参数列表的区别。`challengeNext()` 在单个字段值内迭代，`fieldChallengeNext()` 沿 `HttpHeaders` 中同名字段的线路顺序迭代。`paramNext()` 给出参数名、值和引号标志，保留引号内部的逗号。对应返回字节可在源头字段关闭后继续使用。`writeInto()` 可先查询长度再写入调用方 Buffer，`build()` 接管上游分配的结果。

`DigestFields` 读取标准算法和 qop 名称、摘要字节数，并向 Buffer 写入八位小写十六进制 nonce count。`algorithmSupported()` 查询原生构建启用的计算后端。本包声明与 xhttp-policy 配套的 SHA-2 后端能力。具体的认证协商和计算由 xhttp-policy 提供。

`HttpExtendedValue` 读取 RFC 8187 中的字符集、语言和编码切片。`readInto()` 把百分号转义转换为字节，应用可根据返回的字符集解释这些字节。`writeInto()` 和 `build()` 以空字符集选择 UTF-8。认证字段写入、扩展参数读写及 nonce count 写入都验证了缓冲区不足时保持原内容。

从SDK 根目录用已安装 `xhttp` 的 `xl` 运行两个示例。

```sh
./xl run extlibs/xhttp/examples/read_authentication_challenges.xl
./xl run extlibs/xhttp/examples/encode_extended_filename.xl
```

第一个示例按线路顺序打印 `Digest images, archive` 和 `Basic images`。第二个示例输出 `UTF-8'en'caf%C3%A9.txt` 并验证解码结果。 [认证字段候选回执](../../../dev/release-materials/provenance/xrt-xhttp-auth-fields-candidate-20261205.json)

## Basic 和 Bearer

`BasicCredentials` 和 `BasicChallenge` 分别处理 Basic 凭据和质询，接收原始字节。质询的 `Utf8` 字段保留服务端声明。Basic 的 Base64 字段含可还原的凭据，本节示例使用虚构数据。

`BearerCredentials.read()` 返回 token 在原字段中的偏移和长度。`tokenValid()` 检查线路字符。`BearerChallenge` 用五个存在位表示 `realm`、`scope`、`error`、`error_description` 和 `error_uri`，可区分缺失参数和显式空 `realm`。

`readInto()` 在省略 Buffer 时查询所需的容量和可用元数据。传入 Buffer 后，可用 `AuthText.read()` 从解码结果复制独立的字节，或用 `AuthText.readWire()` 从 Bearer 原字段复制 token。`writeFrom()` 借用仍保持原内容的解码缓冲区或原字段。`writeInto()` 直接接收各字段，两种写法均支持省略输出以查询长度。Basic 的长输入沿用 XRT 临时缓冲区的分配和擦除行为，调用者管理传入 Buffer 和取得的独立副本。

```sh
./xl run extlibs/xhttp/examples/write_basic_credentials.xl
./xl run extlibs/xhttp/examples/read_bearer_credentials.xl
./xl run extlibs/xhttp/examples/read_bearer_challenge.xl
```

三个示例分别输出 `Basic round trip: example-reader`、`Bearer token syntax accepted` 和 `invalid_token (token expired)`。 [Basic 与 Bearer 候选回执](../../../dev/release-materials/provenance/xrt-xhttp-basic-bearer-candidate-20261205.json)

## Digest 线路数据

`DigestChallenge`、`DigestCredentials` 和 `DigestInfo` 分别读写 challenge、完整的 Digest `Authorization` 以及 `Authentication-Info` 参数值。`readInto()` 可先用 `null` 查询所需字节数和元数据，再传入已调整长度的 Buffer。`DigestInfo.readInto()` 需要当前请求的算法作为上下文。返回记录中的 nonce count 是 `c_uint`，规范写出时使用八位小写十六进制。

解码字段用偏移、长度和 `Present` 表示，使用期间由调用方保留同一个解码 Buffer 及其原内容。`Present` 区分缺失字段和长度为零的字段。`DigestText.read()` 按需取得独立字节。未知算法的 `UnknownAlgorithmName` 对应原线路字节，用 `DigestText.readWire()` 读取。已知算法名可用 `DigestFields.algorithmName()` 查询。

`writeInto()` 接收独立字段，`writeFrom()` 直接借用解析记录和对应的缓冲区。两者在省略输出时查询长度，传入 Buffer 时写入其当前长度范围。缓冲区太短时，上游保留原有字节，调用方可通过查询模式取得准确容量。摘要计算及验证由后续策略模块提供。

```sh
./xl run extlibs/xhttp/examples/read_digest_challenge.xl
./xl run extlibs/xhttp/examples/read_digest_extended_username.xl
./xl run extlibs/xhttp/examples/write_digest_authentication_info.xl
```

三个示例分别打印 `SHA-256 catalog`、`extended username, nonce count 10` 和 `nextnonce="server-next"`。 [Digest 线路候选回执](../../../dev/release-materials/provenance/xrt-xhttp-digest-wire-candidate-20261205.json)

## 客户端请求和响应认证

`HttpRequest` 的 `setAuth()`、`setBasicAuth()`、`setBearerAuth()` 和 `setDigestAuth()` 原子替换源站认证字段。代理方法使用 `Proxy-Authorization`。清除方法返回删除数量，Digest 设置也可借用 `DigestCredentials.readInto()` 的字段和原始缓冲区。

`HttpResponse` 用独立游标遍历源站和代理质询。通用迭代返回独立的方案名和数据字节。Basic、Bearer 和 Digest 专用迭代在查询命中时保留游标，实际解码成功后返回推进的位置，到达末尾时返回 `XHTTP_NEXT_END` 和终点游标。短缓冲的异常保留上游错误域和原因，重试可使用原游标。

专用解码记录中的字段相对于调用者的 Buffer。未知 Digest 算法名留在响应头中，返回记录包含头字段索引和字节范围。需要独立副本时，在响应关闭前调用 `authFieldBytes()`。已知算法名通过 `DigestFields.algorithmName()` 取得。`digestInfo()` 和 `proxyDigestInfo()` 分别读取唯一的响应认证信息，算法来自相关请求的上下文。

```sh
./xl run extlibs/xhttp/examples/set_client_authentication.xl
./xl run extlibs/xhttp/examples/read_client_challenges.xl
./xl run extlibs/xhttp/examples/read_client_digest_info.xl
```

示例依次输出 `origin: Basic, proxy: Bearer`、`catalog, proxy` 和 `nextnonce: sample-next`。 [客户端认证候选回执](../../../dev/release-materials/provenance/xrt-xhttp-client-auth-candidate-20261205.json)

## 服务端请求和回复

`Http1ServerExchange` 接收连接输入，并返回上游确认消费的精确字节数。调用者保留未消费的后缀供下一条请求使用。当前 xlang 工厂沿用原生默认的缓冲正文策略。请求头完成后可用 `request()` 取得独立引用，后续 `feed()` 为该请求推进正文和 Trailer。收到 `XHTTP1_SERVER_FEED_COMPLETE` 后即可按完整请求读取，调用 `next()` 进入下一条可复用连接上的请求。

`HttpServerRequest.parseTarget()` 返回相对于原始 target 的字段位置。`authority()` 用 `FromTarget` 标明 authority 来自 request-target 还是 Host 字段，`authorityBytes()` 按需复制对应字节。请求引用可以跨越 Exchange 关闭或切换；跨越该边界时，已经取得的请求字节副本也可以单独保留。

`HttpReply` 构建状态、原因短语、字段、Trailer 和正文。`headers()` 和 `trailers()` 返回由 Reply 管理的只读视图，`editHeaders()` 与 `editTrailers()` 返回编辑视图，Reply 关闭时这些视图失效。`body()` 返回独立正文引用，`clone()` 复制元数据并持有正文引用。

`Http1ServerResponse.open(request, reply)` 根据请求事实冻结回复。`prepare()` 接收已知的版本、方法和标志，`inform()` 冻结信息响应。`output()` 发布线路片段，按下游实际接受的长度调用 `outputConsume()`。输出为 `AGAIN` 时可用 `waitReadable()` 获取正文可读 Future。服务器运行器和服务端事件回调另行接入。

```sh
./xl run extlibs/xhttp/examples/parse_http1_server_request.xl
./xl run extlibs/xhttp/examples/build_http1_server_reply.xl
./xl run extlibs/xhttp/examples/serve_http1_over_loopback.xl
```

示例依次输出 `POST /catalog tea`、`200 tea` 和 `server 200 tea`。 [服务端核心候选回执](../../../dev/release-materials/provenance/xrt-xhttp-server-core-candidate-20261205.json)

## 服务端认证

`HttpServerRequest` 提供源站和代理的通用、Basic、Bearer 和 Digest 读取方法。字段缺失返回 `XHTTP_NEXT_END`，重复字段和错误格式保留 XRT 的请求错误域及原因。通用认证的方案、参数和 Bearer token 返回独立字节。Basic 和 Digest 可以先查询解码大小，再把结果写入调用方的 `Buffer`，字段位置相对于这个缓冲区。打开 `reportShortBuffer` 后，缓冲不足会返回原生 `XHTTP_NEXT_ERROR`、所需长度和空字段，并保留原缓冲内容。默认路径抛出带原生诊断的异常。

未知 Digest 算法名的位置相对于原始认证字段。需要独立字节时用同一请求的 `digestAuthAlgorithm` 或 `proxyDigestAuthAlgorithm`。`HttpReply` 可以追加多条 `WWW-Authenticate` 或 `Proxy-Authenticate`，设置 Digest 认证信息时则替换同名字段。Bearer 和 Digest 的写出在调用点组装原生描述符，XRT 负责校验、转义和发布。

```sh
./xl run extlibs/xhttp/examples/read_server_basic_auth.xl
./xl run extlibs/xhttp/examples/build_server_auth_challenges.xl
./xl run extlibs/xhttp/examples/challenge_over_loopback_tcp.xl
```

这三个示例分别读取演示用户名、构造两种质询、通过本地 TCP 返回 `401`。 [服务端认证候选回执](../../../dev/release-materials/provenance/xrt-xhttp-server-auth-candidate-20261205.json)

## 服务端查询、Cookie 和表单

`request.queryParams()` 解码 request-target 的查询部分，`request.form()` 验证媒体类型并解码完整缓冲的 `application/x-www-form-urlencoded` 正文。两者返回独立的 `QueryParams`，并接受同一套容器限额和解析选项。需要原生位置时，将 `Buffer` 的长度设为至少 `ServerParamOffset.storageSize()` 并传给方法。`ServerParamOffset.read(buffer)` 读取成功或失败时原生写入的位置，单位是查询或正文中的字节。

`request.cookie(name)` 查找第一个同名 Cookie，`cookieCount()` 查询数量，`cookies()` 保留线序和重复名称。批量结果持有原生请求引用，关闭请求后仍可按索引读取。`contentType()` 验证唯一的 Content-Type 并返回相对该字段的字节位置。`contentTypeBytes()` 从同一请求取得独立副本。字段缺失返回原生的正常结束状态，重复或无效字段保留原生诊断。

```sh
./xl run extlibs/xhttp/examples/read_server_query_params.xl
./xl run extlibs/xhttp/examples/read_server_cookies.xl
./xl run extlibs/xhttp/examples/handle_server_form_over_loopback.xl
```

示例分别读取同名查询参数、枚举两个 Cookie，以及从真实回环连接读取表单并回送解码值。 [服务端请求字段候选回执](../../../dev/release-materials/provenance/xrt-xhttp-server-fields-candidate-20261206.json)

## Multipart 与文件表单

完整的表单正文可以交给 `FormData.parseContentType(contentType, body)`，已取得边界时可用 `FormData.parse(body, boundary)`。服务端使用 `request.formData()` 解析已收齐的请求正文，可分别传入 `FormDataConfig` 与 `MultipartLimits` 限制元数据和线缆解析。容器按插入顺序保留同名字段，使用 `bytes` 可以按原始字节匹配字段名。`at`、`get` 和 `find` 返回独立的元数据字节，并为 Part 正文保留单独的 `HttpBody` 引用。调用方可在关闭表单后继续读取该正文。文件名缺失返回 `null`，显式空文件名返回空字节。

[统计同名上传项](examples/upload_sizes.xl)演示 `form.findInfo(name, fromIndex)`。它返回状态、下一项的起始索引、正文长度和标志。把返回的索引传回下一次调用，遇到 `XHTTP_NEXT_END` 时停止。只返回数值，无需释放正文。文本名可以直接写成字符串。使用原始字节名时，可在循环外准备好同一个 `bytes` 键。对长度未知的流，先判断 `length == xhttp.XHTTP_BODY_UNKNOWN`，不要把该值计入总和。遍历期间请勿增删字段。可用 [性能对照](../../../tools/check_xhttp_form_info_bench.py) 比较 `findInfo`、`find` 和 C 遍历同一组上传项的成本。

`HttpRequest.setFormDataRandom(form)` 生成安全随机边界并原子更新请求的 Content-Type 与正文。需要可重复的线缆数据时，用 `Multipart.boundary(bytes)` 解析显式边界，传给 `request.setFormData(form, boundary)` 或 `form.body(boundary)`。编码结果持有需要的正文引用，可以通过 `HttpBodyReader` 分块发送。

`Multipart.next`、`Multipart.parse` 与 `MultipartReader.read` 提供逐项、整包和逐块三种解析方式。前两者发布相对整包正文的偏移，流式读取发布相对本次输入的偏移。收到 `XMULTIPART_READ_MORE` 时保留尚未消费的字节，和下一块一起提交。流式错误可从 `reader.diagnostic()` 读取代码及全局字节偏移，整包和服务端解析可传入长度至少为 `Multipart.diagnosticSize()` 的诊断缓冲区。`MultipartParts` 持有原始字节一次，`read(slice)` 只为指定片段生成独立副本。

`Multipart` 和 `ContentDisposition` 的 `*Into` 写入方法返回 `(status, size)`。省略输出时测量所需字节数。提供足够空间时，状态 `1` 表示写入成功。`0` 表示空间不足，返回所需长度并保留原缓冲区内容。其他失败保留原生错误。解析 `Content-Disposition` 可选择读取原始参数，或使用 `buildFileName` 处理 `filename*` 的优先级和解码。

```sh
./xl run extlibs/xhttp/examples/parse_multipart_form.xl
./xl run extlibs/xhttp/examples/read_multipart_stream.xl
./xl run extlibs/xhttp/examples/write_multipart_request.xl
./xl run extlibs/xhttp/examples/edit_upload_draft.xl
```

[编辑上传草稿](examples/edit_upload_draft.xl) 从五个字段开始。复制草稿后，用 `setText` 把两个同名标签合并为一个，删除内部备注，更新版本和附件。关闭两份表单后，再从请求读回正文，核对文件名、类型和含零字节的内容。输出 `draft 5 fields` 和 `upload data.bin 3`。这个例子在内存中检查三字节附件。大文件应逐块处理。

旧 `xhttp.form_data` 和 `xhttp.multipart` 的四个教学入口已切到 `import xhttp`。迁移旧程序时，请一起将 `xhttp.client` 调用方改用 [xhttp-client](../xhttp-client/README.md)。套件升级工具会同时移除这三个旧包。 [教学索引](../../../examples/learn/extlibs/xhttp/README.md#表单与本机交换)

候选回执记录 Windows 与 Linux 的原生 ABI、装包还原、独立 AOT 和配对 C 基准。基准覆盖整包解析与释放、Part 描述读取、表单正文构造，以及在复用缓冲区写入字段。 [Multipart 候选回执](../../../dev/release-materials/provenance/xrt-xhttp-multipart-candidate-20261206.json) · [xlang 工作负载](bench/multipart_workload.xl) · [手写 C 对照](bench/multipart_reference.c)

## Retry-After 和 Server-Sent Events

`RetryAfter` 解析相对秒数或绝对 HTTP 日期。`delay` 和 `read` 返回毫秒数，日期参数沿用 XRT 的 `xtime`。`read` 区分缺失与有效字段，重复或非法字段触发原生错误。`writeInto` 可查询精确长度，缓冲区不足时返回 `0` 和所需长度，并保留缓冲区内容。

`Sse` 封包数据、注释和重连字段，并设置 EventSource 的请求与响应头。`SseParser.read` 每次至多产生一项，调用方按 `Consumed` 推进输入。`item()` 按需把当前借用字段复制到独立字节值，可在复制失败后重试。`read`、`reset`、`reconnect` 和 `trim` 会结束当前借用结果。`lastRead()` 保存最近一次读取的状态、进度和诊断，`raiseCause()` 抛出原生解析错误。调用方串行操作同一个解析器。

```sh
./xl run extlibs/xhttp/examples/read_retry_after.xl
./xl run extlibs/xhttp/examples/read_sse_in_chunks.xl
```

## 本机候选与成本

`tools/stage_xhttp_native.py` 使用匹配 SDK 生成静态归档与动态库。构建时按锁定的上游声明核对全部 719 个原生函数的导出名称。运行 `python tools/check_xhttp_surface.py --sdk <匹配的SDK目录>` 可复核从语言入口到 719 个原生函数的静态引用路径，包括内部回调和资源释放。此检查不能衡量运行覆盖率或全部可选回调的开放程度。动态库另外公开一个绑定入口，经匹配的 ABI 见证使用宿主 XRT 的分配器、错误槽、并发、HTTP、Base64、压缩、Unicode 和安全随机原语。静态归档直接使用宿主符号。动态调用经过宿主 XRT 函数指针分发，部分 SDK 内联辅助函数中的宿主调用使用本地转发函数。

默认打包时，GCC 把适配代码和各自的初始化入口预编译进归档。独立程序使用 `native/static/libxhttp_native.a`。JIT 和显式动态链接使用 `native/libxhttp_adapters.a` 搭配动态库。两种组合均保留宿主 XRT 的分配器和错误处理。请用目标平台的同版 SDK 重新生成整包，避免单独替换某个归档。需要对照源码编译或适配其他工具链时，可在打包时指定 `--source-adapters`。

Windows 静态归档通过包内的格式化入口使用最终编译器的 C99 `vsnprintf`。该入口保留为 `windows_static_stdio.c`，交给最终编译器处理。独立 AOT 已验证默认端口和大于 32 位的 `Content-Length`。

交换阶段沿用同一二进制中五组各 20,000 次的 C 对照。准备 GET 并创建、关闭交换为手写 C 的 1.95–2.34 倍，每个样本多 40,001 次堆分配。完整内存往返涵盖请求头输出、发送确认、定长响应解析及响应所有权移交，为 2.13–2.38 倍，每个样本多 80,001 次分配。两边都复制待发送片段时为 2.58–3.85 倍，每个样本多两次分配。C 直接借用片段的对照单独记录。xlang 返回独立字节，每个样本多 20,001 次分配。 [HTTP/1 交换候选回执](../../../dev/release-materials/provenance/xrt-xhttp-exchange-candidate-20261205.json)

请求计划阶段在两端的静态与动态候选上对照同一二进制中的手写 C，取五组各 20,000 次的中位数。准备并关闭带 Trailer 的 chunked 计划为 C 的 1.55–1.66 倍，每组多 40,001 次堆分配。复用计划读取端口、分帧模式及长度，三个读取合计耗时在 xlang 为 0.61–2.57 微秒，在 C 为 3.84–8.56 纳秒，整个样本多一次分配。两边都复制 142 字节请求头时，xlang 为 C 的 1.48–1.76 倍，整个样本多两次分配。C 直接借用头字节的对照单独记录，语言结果拥有独立存储，每个样本多 20,001 次分配。四项对照的重分配计数均为零。 [请求计划与 Trailer 候选回执](../../../dev/release-materials/provenance/xrt-xhttp-request-plan-candidate-20261205.json)

头字段与语言协商阶段的基准使用相同二进制对比同一套 XRT 和 xhttp 下的 xlang 与手写 C，记录五组各 20,000 次操作。该阶段静态和动态候选的头字段解析并关闭中位耗时为 C 的 2.87–3.09 倍。复用容器读取首个字段为 8.59–12.97 倍，语言选择为 1.39–1.51 倍。前两项每组增加 40,001 次分配，选择增加 20,001 次。语言层调用包含受管句柄检查，字段读取复制 16 字节样本，选择创建候选标签描述数组。 [比较与验收回执](../../../dev/release-materials/provenance/xrt-xhttp-headers-language-candidate-20261205.json)

MIME 与媒体协商阶段沿用相同二进制内的手写 C 对照。对照覆盖静态表查找、媒体类型解析与销毁、热复用媒体范围和 `Accept` 选择。静态表查找的中位耗时为每次 0.30–1.09 微秒，手写 C 为 14–17 纳秒。媒体类型解析并关闭、热复用媒体范围、`Accept` 选择的中位耗时分别为 C 的 8.23–10.86 倍、2.38–2.88 倍和 1.30–1.36 倍。热范围每组 20,000 次只观测到一次分配。成本来源包括静态结果的字符串物化、媒体类型输入复制与资源记录、热范围字段复制、以及选择时投影候选记录数组。 [MIME 与媒体协商候选回执](../../../dev/release-materials/provenance/xrt-xhttp-media-accept-candidate-20261205.json)

正文阶段在两端的静态与动态候选中比较创建并关闭 98 字节正文，以及复用结果槽取得并归还 64 字节租约。各组以五次运行的中位数计，每次 20,000 个操作。创建并关闭为手写 C 的 9.26–11.19 倍，每组增加 40,001 次堆分配。热路径为 11.20–14.84 倍，整组多一次堆分配，两条路径均直接借用正文存储。热路径包含结果槽占用检查、受管资源检查和错误作用域。组合、复制分块及 Future 操作的单独成本仍待测量。 [正文候选回执](../../../dev/release-materials/provenance/xrt-xhttp-body-candidate-20261205.json)

流式阶段沿用五组各 20,000 次的手写 C 对照。构造并关闭两端的中位耗时为 C 的 14.21–16.81 倍，每组增加 140,001 次堆分配。两个原生引用直接移交给各自句柄，额外成本来自中间所有权记录、语言资源控制和错误作用域。复用两端写入、读取并归还 98 字节租约时，复制写入为 C 的 2.31–3.28 倍，每组多一次堆分配。固定字节写入为 C 的 3.08–3.87 倍，每组多两次堆分配，两边均直接借用载荷。等待、取消与关闭并发的单独成本待测量。 [流式正文候选回执](../../../dev/release-materials/provenance/xrt-xhttp-body-stream-candidate-20261205.json)

编解码阶段沿用同产物、五组各 20,000 次对照。构造并关闭压缩正文为手写 C 的 5.65–9.17 倍，每组多 40,001 次堆分配。根据头字段建立解码正文并关闭为 6.12–7.11 倍，每组多 100,001 次，包含结果记录、正文引用和受管句柄。已经打开的 gzip 往返读取器每次取得并归还最多 64 字节的租约，中位耗时为 1.94–2.48 倍，整组比 C 多一次堆分配。该热路径使用 1,280,000 字节的重复载荷，两边均通过相同原生编解码器处理。 [正文编解码候选回执](../../../dev/release-materials/provenance/xrt-xhttp-body-coding-candidate-20261205.json)

编码协商阶段沿用同产物、五组各 20,000 次对照。解析新的协商状态为手写 C 的 1.51–1.81 倍，规划后写入复用缓冲区为 1.40–1.45 倍，两项每组各多一次堆分配。复用状态选择编码在 xlang 中耗时 123–417 纳秒，C 为 9–18 纳秒，每组多一次堆分配。取得并复制四字节 token 为 C 的 4.84–5.96 倍，每组多 20,001 次堆分配。额外成本包括调用与错误作用域、记录投影、句柄检查及生成独立 token。 [编码协商候选回执](../../../dev/release-materials/provenance/xrt-xhttp-encoding-candidate-20261205.json)

请求构建阶段沿用同产物、五组各 20,000 次对照。创建并关闭请求为手写 C 的 2.51–2.99 倍，每组多 60,001 次堆分配。复用请求替换查询并设置表单为 1.34–1.46 倍，每组多一次分配。读取并复制八字节头字段值为 9.20–14.07 倍，每组多 40,001 次分配。取得、查询并关闭独立正文引用的 xlang 中位耗时为 1.70–5.57 微秒，C 为 9–26 纳秒。该操作两边都增加原生引用且直接使用正文原有存储，语言侧每组多 40,001 次堆分配，包含可空结果和受管句柄的成本。 [请求构建候选回执](../../../dev/release-materials/provenance/xrt-xhttp-request-candidate-20261205.json)
