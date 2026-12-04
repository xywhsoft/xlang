# xhttp URL 与 QueryParams 源码候选

此包启用已锁定的 XRT `url` 与 `query_params` 模块，复用宿主 XRT 的 HTTP Host 和 percent codec。`Url` 的存储和解析结果对应上游 `xurl`，`Url.parseAuthority` 支持独立 authority。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 运行示例

先从完整地址得到 HTTP 请求目标，再把相对引用转换成绝对地址。查询参数示例演示重复键与无值项。三个示例均可离线运行。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xhttp/examples/request_target.xl
release/win_x64/xl.exe run lib/bindings/xhttp/examples/resolve_reference.xl
release/win_x64/xl.exe run lib/bindings/xhttp/examples/repeated_query_params.xl
```

第一个示例打印 `/search?q=tea`。第二个示例打印 `https://example.test/items?limit=2#notes` 及 `/items?limit=2`。查询示例打印 `hot pot` 和 `tag=tea&tag=hot+pot&flag&empty=&page=2`。Linux 使用 `release/linux_x64/xl` 并设置同一源码搜索路径。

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

## 验证范围

```powershell
python tools/check_xhttp_url.py --xl release/win_x64/xl.exe --out build/xhttp-url-verification
```

脚本核对快照及十五个常量，在实际编译器中运行 URL、查询参数合同和分配失败测试，构建并执行独立 AOT，另运行三个示例。当前候选覆盖 `url` 和 `query_params` 模块的入口。`url_param`、原始查询、表单与其他正文或协议模块待接入。旧包的原生句柄、`valid`、隐式字符串转换和快照迭代接口待核对，正式运行树继续使用原有包。 [URL 验收回执](../../../dev/release-materials/provenance/xrt-xhttp-url-candidate-20261204.json) · [查询参数验收回执](../../../dev/release-materials/provenance/xrt-xhttp-query-params-candidate-20261204.json)
