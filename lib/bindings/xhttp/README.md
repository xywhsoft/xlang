# xhttp URL、查询、表单与 HTTP 参数源码候选

此包启用已锁定的 XRT `url`、`query`、`query_codec`、`query_params`、`form_urlencoded` 与 `url_param` 模块，复用宿主 XRT 的 HTTP 参数、HTTP Host、percent codec 和 `Buffer`。`Url` 的存储和解析结果对应上游 `xurl`，`Url.parseAuthority` 支持独立 authority。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 运行示例

先从完整地址得到 HTTP 请求目标，再把相对引用转换成绝对地址。查询示例演示重复键、无值项和查询与表单的两种空格编码。HTTP 参数示例进一步从字段参数中读取带转义的相对 URI。五个示例均可离线运行。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xhttp/examples/request_target.xl
release/win_x64/xl.exe run lib/bindings/xhttp/examples/resolve_reference.xl
release/win_x64/xl.exe run lib/bindings/xhttp/examples/repeated_query_params.xl
release/win_x64/xl.exe run lib/bindings/xhttp/examples/query_and_form_encoding.xl
release/win_x64/xl.exe run lib/bindings/xhttp/examples/http_parameter_reference.xl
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

`lookup` 与 `find` 附带单独的查找状态，因为现有借用输出物化需要独立的 C 成功状态。桥接成本包括句柄控制记录、每次查找的调用准入，以及返回键和值的字节复制。`append`、`set`、`sort` 和 `compact` 直接调用上游。上游解析失败的字节偏移仍待公开映射。

## 原始查询与表单

| 上游入口 | 语言入口与合同 |
| --- | --- |
| `xrtQueryCount`、`xrtQueryValidate` | `Query.count` 计数，`Query.validate` 按 `QueryLimits` 检查条目数、键和值长度 |
| `xrtQueryNext`、`xrtQueryFind` | `Query.next`、`Query.find` 接受文本或字节，保留原生字节偏移及条目、结束状态。键和值在借用范围内复制 |
| `xrtQueryRawWrite`、`xrtQueryRawBuild` | `Query.writeRawInto`、`Query.buildRaw` 保留查询字节。分配式入口返回 `bytes` |
| `xrtQueryWrite`、`xrtQueryBuild` | `Query.writeInto`、`Query.build` 使用 RFC 3986 查询编码和重复项顺序。空格编码为 `%20` |
| `xrtFormEncode`、`xrtFormEncodeNew` | `FormCodec.encodeInto` 写入调用方缓冲区，`encode` 接受文本、字节或 `Buffer` 并接管输出。空格编码为 `+` |
| `xrtFormDecode`、`xrtFormDecodeNew` | `FormCodec.decodeInto` 写入调用方缓冲区，`decodeBytes` 和 `decode` 接管含精确长度的原生分配，`decodeText` 执行 UTF-8 转换 |
| `xrtFormParse` | `FormCodec.measure` 查询字段数。`parse` 支持 `FormLimits`，在拥有型 `FormFields` 的内部缓冲区完成原位解码。调用方缓冲区的原位契约待映射 |
| `xrtFormFind` | `FormCodec.findSize`、`FormCodec.findInto` 保留原生查找状态、后续偏移与解码长度 |
| `xrtFormWrite`、`xrtFormBuild` | `FormCodec.writeInto`、`FormCodec.build` 按顺序组装字段，可保留重复名称和空值 |

四种写入方法接收按列排列的名称、值和适用的查询 flags。`count=-1` 要求各列等长。显式数量在现有投影规则下选取可用前缀。编译器为非空输入分配一个原生记录数组并逐项写入指针和长度，字段内容由调用范围保活。查询额外扫描记录，将无等号项的空值转换为上游要求的空指针，必要时另分配并复制记录数组。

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

脚本核对快照及二十四个常量，以 JIT 和独立 AOT 运行四组合同及分配失败检查，另外通过 JIT 运行五个示例。隔离运行树的归档验证使用 `--default-package`。正文及其他协议模块、旧包的 `QueryParams` 快照迭代、`QueryParam` 与 URL 兼容入口仍待迁移。正式运行树继续使用原有包。 [URL 验收回执](../../../dev/release-materials/provenance/xrt-xhttp-url-candidate-20261204.json) · [查询参数验收回执](../../../dev/release-materials/provenance/xrt-xhttp-query-params-candidate-20261204.json) · [原始查询与表单验收回执](../../../dev/release-materials/provenance/xrt-xhttp-query-form-candidate-20261204.json) · [HTTP 参数验收回执](../../../dev/release-materials/provenance/xrt-xhttp-parameter-candidate-20261204.json)
