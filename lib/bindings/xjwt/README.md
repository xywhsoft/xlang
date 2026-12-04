# xjwt 源码候选

此目录使用 [XRT 基线](../../../dev/extlibs/xrt-integration/upstream.json) 中未经修改的 `xjwt.h` 和许可证。编译单元只启用 XJWT 实现，XRT Core 的符号由宿主或最终链接提供。当前声明和资源方法涉及上游 24 个函数中的 20 个。两条解码入口先覆盖不请求附加输出的调用。

## 运行本地例子

从 xlang 仓库根目录使用已构建的编译器。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xjwt/examples/sign_and_verify.xl
release/win_x64/xl.exe run lib/bindings/xjwt/examples/require_issuer_and_audience.xl
```

```bash
export XLANG_PACKAGE_PATH="$PWD/lib/bindings"
release/linux_x64/xl run lib/bindings/xjwt/examples/sign_and_verify.xl
release/linux_x64/xl run lib/bindings/xjwt/examples/require_issuer_and_audience.xl
```

示例离线运行，预期依次打印 `account-42` 和 `example-service`。用实际编译器验收可运行 `python tools/check_xjwt.py --xl release/win_x64/xl.exe --out <新的验收目录>`，Linux 将编译器参数改为 `release/linux_x64/xl`。

验收覆盖七种签发算法、错误密钥、未知算法、签发前后输入不变、时钟覆盖值和容差、空受众与缺失受众、解码输出、调用方缓冲区截断，以及公钥和 JWKS 的别名释放。PEM 和 JWKS 测试数据来自本基线的 `extlibs/xjwt/tests/test_keys.h` 中的 `K_RSA_PRIV`、`K_RSA_PUB`、`K_EC_PRIV`、`K_EC_PUB` 和 `K_JWKS`。

## 当前合同与待验收项

- 签发的 claims 使用 `json.parse` 生成的 XRT JSON 对象。签发后 token 由 `@owned` 接管同一个 `xrtFree` 分配，仍需读取 NUL 定位长度。普通 xlang 字典使用不同的内部表示。是否为字典提供转换入口需要核对复制成本。
- 默认验签传入 C 的空 `xjwtcheck*`。显式校验参数由编译器在栈上构造同一个原生结构，借用字符串贯穿调用期。头文件别名让默认调用与栈上描述结构使用各自的编译期映射，最终链接到同一个上游符号。验签成功接管结果 `xvalue*`，失败沿 xlang 的外部调用错误路径传播，保留原始域 `xrt.jwt` 和错误码。原 C 的空指针加 `xjwtLastError` 契约还需要绑定验收。
- `claimString` 使用 `Buffer.len()` 作为可写范围，保留上游的截断、补 NUL 和正常 false 返回。传入空缓冲区得到 false。
- `Key` 和 `Jwks` 由各自的工厂接管原生指针，受 xlang 资源控制记录管理。复制语言句柄共享同一个原生资源，调用 `close()` 后现有别名无法再验签。工厂将原生指针返回映射为状态和输出，验签直接调用上游函数并使用外部资源调用作用域。
- `algName` 将原生借用字符串复制给 xlang，未知算法编号返回 null。桥接成本比较和默认运行树安装在完整接口验收后执行。

| 上游入口 | 绑定状态与待核对合同 |
| --- | --- |
| `xjwtHs256`、`xjwtHs384`、`xjwtHs512` | 已验证直接调用和 token 所有权承接 |
| `xjwtVerify` | 已验证默认检查、带 `xjwtcheck` 的调用、成功结果和错误域 |
| `xjwtAlgName`、`xjwtAlgParse` | 已验证有效和未知算法的结果 |
| `xjwtRs256`、`xjwtRs384`、`xjwtRs512`、`xjwtEs256` | 已验证 PEM 签发和验签 |
| `xjwtCheckInit`、`xjwtConfigInit`、`xjwtSign` | 核对结构尺寸、字段偏移、C 字符串空值和初始化结果 |
| `xjwtKeyParse`、`xjwtKeyFree`、`xjwtVerifyKey` | 已验证解析、验签、显式关闭后的别名和无效输入。分配失败回滚待验收 |
| `xjwtDecode`、`xjwtDecodeHeader` | 已验证只读取 claims 或 header。算法和 `kid` 输出、空 `kid` 与缺失的区别及释放待补。解码结果只用于查看内容 |
| `xjwtClaimsValid`、`xjwtClaimString` | 已验证条件与时间边界、错误传播，以及调用方缓冲区和正常 false |
| `xjwtLastError` | 核对当前执行上下文的 C 错误读取与 xlang 异常边界 |
| `xjwtJwksParse`、`xjwtJwksFree`、`xjwtVerifyJwks` | 已验证解析、验签、显式关闭后的别名和无效输入。含 `kid` 的验签、分配失败和部分解析待验收 |

`xjwtcheck` 的字段是 `Issuer`、`Audience`、`NowOverride`、`ClockLeeway`。时间单位是秒。`xjwtconfig` 的字段是 `Alg`、`KeyPem`、`KeyId`、`Issuer`、`Audience`、`Subject`、`ExpireSeconds`、`Jti`。验收程序会核对全部 22 个版本、算法和错误码常量。当前上游头无回调声明。
