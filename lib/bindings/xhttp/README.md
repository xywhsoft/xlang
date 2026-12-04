# xhttp URL 源码候选

此包启用已锁定的 XRT `url` 模块，HTTP Host 解析复用宿主 XRT。`Url` 的存储和解析结果对应上游 `xurl`，`Url.parseAuthority` 支持独立 authority。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 运行示例

先从完整地址得到 HTTP 请求目标，再把相对引用转换成绝对地址。两个示例均使用 `.test` 域名，离线运行。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xhttp/examples/request_target.xl
release/win_x64/xl.exe run lib/bindings/xhttp/examples/resolve_reference.xl
```

第一个示例打印 `/search?q=tea`。第二个示例打印 `https://example.test/items?limit=2#notes` 及 `/items?limit=2`。Linux 使用 `release/linux_x64/xl` 并设置同一源码搜索路径。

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

## 验证范围

```powershell
python tools/check_xhttp_url.py --xl release/win_x64/xl.exe --out build/xhttp-url-verification
```

脚本核对快照及十个常量，在实际编译器中运行 URL 合同和分配失败测试，构建并执行独立 AOT，另运行两个示例。当前候选覆盖 `url` 模块的 16 个函数。`url_param`、查询参数、表单和其他正文或协议模块待接入。旧包的原生句柄入口、`valid`、隐式字符串转换和剩余模块还需逐项核对，正式运行树继续使用原有包。 [候选验收回执](../../../dev/release-materials/provenance/xrt-xhttp-url-candidate-20261204.json)
