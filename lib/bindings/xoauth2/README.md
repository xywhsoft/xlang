# xoauth2 源码候选

此包使用锁定的 XRT OAuth2 2.0.0 实现。包清单声明所需的 XRT 模块，源文件复用编译器的 XRT。 [上游基线](../../../dev/extlibs/xrt-integration/upstream.json)

## 运行例子

第一个示例在调用方缓冲区生成 S256 PKCE 配对。第二个示例在本地生成含 scope、state 和 nonce 的授权 URL，并释放客户端。两个示例都可离线运行。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/xoauth2/examples/prepare_pkce.xl
release/win_x64/xl.exe run lib/bindings/xoauth2/examples/build_authorization_url.xl
```

## 当前调用合同

`createClient` 创建由创建线程管理的 `Client`。原生客户端借用配置，适配层将配置文本复制到客户端同一次分配的尾部。`beginLogin` 生成 PKCE、state 和可选 nonce。调用 `useDirectHttp` 后，客户端可交换授权码、刷新令牌、读取用户资料及响应文本。`useDirectHttp` 支持系统 CA 和显式 CA PEM 文本。请在创建线程调用 `close`。`stopDirectHttp` 退场后可重新附加传输。若替换传输失败，客户端可能处于已拆除状态。

`Token` 持有原生令牌，可用 `close` 释放。字段读取把原生字符串复制到语言管理的存储，保留可选字段的 null。时间字段和 `expiring` 使用原生值，时间单位是秒。`httpGet` 对上游返回的 NUL 结尾文本扫描一次得到长度，然后接管原分配，并返回 HTTP 状态码。

| 上游入口 | 当前范围 |
| --- | --- |
| `xoauth2ConfigInit`、`xoauth2PkceGenerate`、`xoauth2StateGenerate`、`xoauth2UrlEncode`、`xoauth2LastError` | 基础工具直接声明 |
| `xoauth2UseCustom`、`xoauth2ClientUnit` | 由 `createClient` 和 `Client.close` 管理分配、配置复制及退场。已有客户端重配待接入 |
| `xoauth2BeginLogin`、`xoauth2CompleteLogin`、`xoauth2NonceConsume`、`xoauth2Refresh` | 回环测试覆盖授权 URL、状态消费、令牌交换、nonce 和刷新 |
| `xoauth2TokenFree`、`xoauth2TokenExpiring` | `Token.close` 和 `Token.expiring` |
| `xoauth2HttpGet`、`xoauth2GetUserInfo`、`xoauth2GetWechatUserInfo` | 通用 GET 和 Bearer 用户资料已跑通。微信分支待验收 |
| `xoauth2HttpXrtCreate`、`xoauth2HttpXrtCleanup`、`xoauth2HttpXrtDestroy`、`xoauth2HttpXrt` | 由客户端的直接 HTTP 传输托管。独立传输对象和回调收发调用待接入 |
| `xoauth2UseGithub`、`xoauth2UseGoogle`、`xoauth2UseWechat`、`xoauth2UseMicrosoft` | 服务商预设待接入 |
| `xoauth2HttpXrtInit`、`xoauth2HttpXrtUnit`、`xoauth2HttpXrtCleanupPending` | 借用引擎、分离退场和挂起队列待接入 |

`Config` 映射 14 个原生字段，测试会核对全部 14 个版本、错误和认证方式常量。`Token` 的九个字段直接映射原生字段。仍需验证 `xoauth2httpproc` 的完整签名、同步调用和返回分配的所有权。完整 ABI 对照、HTTPS 信任、分配失败及手写 C 成本对照待验收。

## 验证

```powershell
python tools/check_xoauth2.py --xl release/win_x64/xl.exe --out build/xoauth2-verification
```

Linux 使用 `release/linux_x64/xl` 和 `python3`。测试用回环 HTTP 服务和本地签名材料检查授权码交换、刷新、Bearer 用户资料、通过 `xjwt` 的 JWKS 验签及 state 和 nonce 单次消费。脚本验证 JIT 和独立 AOT，并运行两个教学示例。 [回环候选回执](../../../dev/release-materials/provenance/xrt-xoauth2-loopback-candidate-20261204.json)
