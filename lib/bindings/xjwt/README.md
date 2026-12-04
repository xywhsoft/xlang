# xjwt 源码候选

此目录使用 [XRT 基线](../../../dev/extlibs/xrt-integration/upstream.json) 中未经修改的 `xjwt.h` 和许可证。编译单元只启用 XJWT 实现，XRT Core 的符号由宿主或最终链接提供。公开声明当前覆盖上游 24 个函数中的 6 个。验签入口已覆盖默认校验参数。

## 运行本地例子

从 xlang 仓库根目录使用已构建的编译器。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xjwt/examples/sign_and_verify.xl
release/win_x64/xl.exe run lib/bindings/xjwt/test/hmac_and_errors.xl
```

```bash
export XLANG_PACKAGE_PATH="$PWD/lib/bindings"
release/linux_x64/xl run lib/bindings/xjwt/examples/sign_and_verify.xl
release/linux_x64/xl run lib/bindings/xjwt/test/hmac_and_errors.xl
```

示例离线运行，打印 `account-42`，不生成文件。独立测试覆盖三个算法、未知算法名、错误密钥和输入 claims 不变性。

## 当前合同与待验收项

- 签发的 claims 使用 `json.parse` 生成的 XRT JSON 对象。签发后 token 由 `@owned` 接管同一个 `xrtFree` 分配，仍需读取 NUL 定位长度。普通 xlang 字典使用不同的内部表示。是否为字典提供转换入口需要核对复制成本。
- 默认验签传入 C 的空 `xjwtcheck*`。验签成功接管结果 `xvalue*`，失败沿 xlang 的外部调用错误路径传播，保留原始域 `xrt.jwt` 和错误码。原 C 的空指针加 `xjwtLastError` 契约还需要绑定验收。
- `algName` 将原生借用字符串复制给 xlang，未知算法编号返回 null。结构化配置、RSA/ECDSA、密钥缓存、JWKS、独立 claims 校验和解码仍需补齐。桥接成本比较和默认运行树安装在完整接口验收后执行。

| 上游入口 | 绑定状态与待核对合同 |
| --- | --- |
| `xjwtHs256`、`xjwtHs384`、`xjwtHs512` | 已验证直接调用和 token 所有权承接 |
| `xjwtVerify` | 已验证默认检查、成功结果和错误域。带 `xjwtcheck` 的调用待补 |
| `xjwtAlgName`、`xjwtAlgParse` | 已验证有效和未知算法的结果 |
| `xjwtRs256`、`xjwtRs384`、`xjwtRs512`、`xjwtEs256` | 核对 PEM 和签发输出所有权 |
| `xjwtCheckInit`、`xjwtConfigInit`、`xjwtSign` | 核对结构尺寸、字段偏移、C 字符串空值和初始化结果 |
| `xjwtKeyParse`、`xjwtKeyFree`、`xjwtVerifyKey` | 核对只读密钥缓存的共享、释放和失败回滚 |
| `xjwtDecode`、`xjwtDecodeHeader` | 核对可省略的算法和 `kid` 输出、空 `kid` 与缺失的区别、`kid` 释放。解码结果只用于查看内容 |
| `xjwtClaimsValid`、`xjwtClaimString` | 核对正常 false、错误传播和调用方缓冲区容量 |
| `xjwtLastError` | 核对当前执行上下文的 C 错误读取与 xlang 异常边界 |
| `xjwtJwksParse`、`xjwtJwksFree`、`xjwtVerifyJwks` | 核对集合生命周期、空 `kid`、未命中、分配失败和部分解析 |

`xjwtcheck` 的字段是 `Issuer`、`Audience`、`NowOverride`、`ClockLeeway`。时间单位是秒。`xjwtconfig` 的字段是 `Alg`、`KeyPem`、`KeyId`、`Issuer`、`Audience`、`Subject`、`ExpireSeconds`、`Jti`。待核对的类型还包括两个不透明资源 `xjwtkey` 和 `xjwtjwks`，以及版本、算法和错误码常量。当前上游头无回调声明。
