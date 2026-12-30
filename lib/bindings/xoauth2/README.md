# xoauth2

此包使用锁定的 XRT OAuth2 2.0.0 实现。可以从源码运行，也可以用配套 SDK 构建动态和静态原生候选。上游模块、实现与许可证见[基线清单](../../../dev/extlibs/xrt-integration/upstream.json)。

## 从本地练习开始

13 个示例均可离线运行，无需服务商账号。第 11 课在本机回环地址上启动临时服务，其余示例只使用本地配置或内存数据。

| 顺序 | 示例 | 练习与预期结果 |
| --- | --- | --- |
| 1 | [生成 PKCE 配对](examples/prepare_pkce.xl) | 为 verifier 和 challenge 准备缓冲区，核对 S256 计算。输出 `PKCE S256 pair prepared` |
| 2 | [选择预设](examples/select_provider.xl) | 从空客户端开始，使用 GitHub 预设，核对端点和客户端标识。输出 `GitHub authorization URL prepared locally` |
| 3 | [自定义端点](examples/build_authorization_url.xl) | 配置 scope 与 nonce，检查请求参数。输出 `Authorization URL includes PKCE, state and nonce` |
| 4 | [清理后重配](examples/reset_client.xl) | 先使用带租户的 Microsoft 预设，再切换到自定义端点，观察 nonce 的变化。输出 `Client reset and configured for a new provider` |
| 5 | [复用传输外壳](examples/reuse_transport.xl) | 清理、重新初始化并检查挂起队列。输出 `true 0` |
| 6 | [借用网络引擎](examples/borrow_engine.xl) | 关闭传输后仍能用原引擎创建本地监听器。输出 `true` |
| 7 | [自定义 HTTP 回调](examples/mock_provider.xl) | 在内存中返回用户资料。输出 `local` |
| 8 | [读取模拟微信资料](examples/wechat_profile.xl) | 解析登录状态，交换本地模拟令牌并读取昵称。输出 `Local` |
| 9 | [Google 预设](examples/google_login_options.xl) | 只在本地构造授权地址，核对范围、state 和 nonce。输出 `Google openid email profile` |
| 10 | [到期提前量](examples/refresh_with_callback.xl) | 用内存回调模拟刷新结果，比较两个提前量。输出 `3600 false true` |
| 11 | [独立传输请求](examples/request_over_loopback.xl) | 只访问本机临时端口，释放传输后读取响应。输出 `200 local` |
| 12 | [重新选择授权范围](examples/choose_scope.xl) | 放弃预览后在同一客户端上从 profile 改为 email。依次输出 `preview profile` 和 `selected email` |
| 13 | [核对登录请求的 nonce](examples/verify_login_nonce.xl) | 用 XJWT 验证本机模拟的 ID 令牌，再核对一次性 nonce。依次输出 `verified reader-7` 和 `already used true` |

从 SDK 根目录运行第二课，替换文件名即可练习其他课程。直接测试仓库源码时，将 `XLANG_PACKAGE_PATH` 设为 `lib/bindings` 的绝对路径，使用配套的 `xl` 运行 `lib/bindings/xoauth2/examples/` 中的文件。

```sh
./xl run extlibs/xoauth2/examples/select_provider.xl
```

## 配置和生命周期

`createClient()` 对应零初始化的原生客户端。先使用 `useGithub`、`useGoogle`、`useWechat`、`useMicrosoft` 或 `useCustom`，再调用 `beginLogin`。也可直接传自定义端点给 `createClient`。预设的端点、认证方式、PKCE 和 nonce 开关均来自上游。Microsoft 的租户参数省略或为 `null` 时使用 `common`，传空串会触发参数错误并清掉旧端点。

第 12 课在发出登录请求之前切换范围。调用 `useCustom` 会清除上一笔登录的状态，原来的地址不能再用于这个客户端。需要同时处理多笔登录时，为每一笔保留独立的客户端。示例只显示范围，不输出完整地址。

第 13 课同时用到 `xoauth2` 和 `xjwt`。模拟服务商在内存回调中返回带有 nonce 的签名 ID 令牌。客户端先用 `xjwt.verify` 检查签名、有效期、签发者和受众，再把已验证的声明交给 `client.nonceConsume`。第一次匹配后，客户端清除保存的值。第二次检查同一值会抛出 `XOAUTH2_ERROR_NONCE_MISMATCH`。示例的固定密钥只用于离线练习。

原生配置借用文本。绑定在调用期间检查字符串，并为需要跨调用使用的字段各复制一次。带配置构造时文本存入客户端分配的尾部。重配时复用已有空间，空间不足时先申请一块新存储，成功后擦除旧文本。若这一步失败，原配置仍然有效。Microsoft 的三个动态地址由 XRT 分配和释放，分配失败后需重新配置。租户参数只用于本次调用。

重配会清除旧登录事务并解除传输关联。`unit()` 清除会话和配置，客户端仍可重用。直接 HTTP 传输由客户端单独持有，可用 `stopDirectHttp()` 退场，或由下次 `useDirectHttp` 和最终 `close()` 负责退场。替换失败时传输可能已拆除。请在创建线程调用 `close()`，例如放在 `finally` 中。关闭后别名也失效。

`Token` 持有原生令牌，可用 `close` 释放。字段读取把原生字符串复制到语言管理的存储，保留可选字段的 null。时间字段和 `expiring` 使用原生值，时间单位是秒。`httpGet` 对上游返回的 NUL 结尾文本扫描一次得到长度，然后接管原分配，并返回 HTTP 状态码。

| 上游入口 | 当前范围 |
| --- | --- |
| `xoauth2ConfigInit`、`xoauth2PkceGenerate`、`xoauth2StateGenerate`、`xoauth2UrlEncode`、`xoauth2LastError` | 基础工具直接声明 |
| `xoauth2UseCustom`、`xoauth2ClientUnit` | `createClient`、`Client.useCustom`、`Client.unit` 与 `Client.close` |
| `xoauth2BeginLogin`、`xoauth2CompleteLogin`、`xoauth2NonceConsume`、`xoauth2Refresh` | 回环测试覆盖授权 URL、状态消费、令牌交换、nonce 和刷新 |
| `xoauth2TokenFree`、`xoauth2TokenExpiring` | `Token.close` 和 `Token.expiring` |
| `xoauth2HttpGet`、`xoauth2GetUserInfo`、`xoauth2GetWechatUserInfo` | 本地验证通用 GET、Bearer 用户资料和微信模拟响应 |
| `xoauth2HttpXrtCreate`、`xoauth2HttpXrtCleanup`、`xoauth2HttpXrtDestroy`、`xoauth2HttpXrt` | 独立传输的 `open`、`cleanup`、`release`、`request`，也可用客户端托管的直接 HTTP 传输 |
| `xoauth2UseGithub`、`xoauth2UseGoogle`、`xoauth2UseWechat`、`xoauth2UseMicrosoft` | 四种预设均通过本地 URL 测试。真实服务商互通待验收 |
| `xoauth2HttpXrtInit`、`xoauth2HttpXrtUnit`、`xoauth2HttpXrtCleanupPending` | 独立传输的 `init`、`unit` 和模块函数 `cleanupPending` |

`Config` 映射 14 个原生字段。`Token` 的九个字段直接映射原生字段。构建检查 27 个公开函数、回调签名、结构布局和 14 个常量，隐藏 11 个内部函数。真实 HTTPS 服务商和微信在线互通仍待单独验收。

## 独立 HTTP 传输

1. 用 `newTransport()` 创建由 xlang 托管的空对象，再调用 `open(timeoutMs)` 创建原生传输。传入 `open(engine, timeoutMs)` 可借用已经启动的引擎。两种形式都可以在超时参数前传 PEM 信任证书。不传时使用系统信任库，超时为零时使用上游默认值。
2. `request(method, url, body, authorization)` 返回正文和 HTTP 状态码，后两个参数可省略。正文采用上游以零字节结尾的文本接口，不能用来收发含零字节的二进制数据。非成功状态仍返回给调用者。[回环测试](test/transport_loopback.xl)演示空响应和带状态码的错误正文。
3. `cleanup()` 返回成功后可以用 `init(...)` 重新初始化同一个外壳。`unit()` 不报告清理结果，复用前仍需调用 `cleanup()` 确认。`release()` 成功后可再调用 `open`。初始化或清理失败后应重试清理，不再发请求。借用结束后引擎仍由应用负责。
4. 最终在 `finally` 中调用 `close()`。停止发起新请求并关闭已交付对象后，可用 `cleanupPending(timeoutMs)` 获取上游构造失败后尚未退役的对象数。返回 `false` 时保留运行环境并稍后重试。该队列不负责已交付对象。

## 自定义 HTTP 回调

客户端配置好端点后调用 `useHttp`。客户端保留处理函数，直到替换、`stopHttp()`、重配、`unit()` 或关闭。按需读取请求方法、地址、正文和授权字段，不要记录敏感值。请求只在本次同步回调中有效。用 `reply(status, text)` 提交一次响应并检查返回值。状态码范围为 100 到 599，正文不能包含零字节。

未回复会导致请求失败。回复后抛出异常会丢弃回复并将错误传给调用者。回调期间不能再次对同一客户端发请求或修改配置，若调用 `close()`，正在执行的调用结束后才回收资源。参见[回调替换](test/http_callback.xl)、[表单和异常](test/callback_form.xl)、[回调重入](test/callback_reentry.xl)。

## 验证

`check_xoauth2.py` 运行源码回环测试。`check_xoauth2_native.py` 另行验证安装包。回环使用本地测试凭据和只供测试的 XJWT 源码，不向外部服务发送请求。故障注入依赖启用内存诊断的测试 SDK。性能测试在同一进程中对照同一上游实现的手写 C，记录两种启动顺序、首轮、七轮热测和堆分配。

以下命令使用一套包含编译器、运行库与头文件的独立 SDK 副本。`extlibs/xoauth2` 及各输出目录须为空缺。Linux 使用 `python3` 和 `xl`。

```powershell
$sdk = (Resolve-Path build/test-sdk).Path
$xl = Join-Path $sdk xl.exe
python tools/check_xoauth2.py --xl $xl --out build/xoauth2-source
python tools/stage_xoauth2_native.py --sdk "$sdk/include" --host-include "$sdk/include" --xrt ../xrt --package-root "$sdk/extlibs" --out build/xoauth2-native
python tools/check_xoauth2_native.py --xl $xl --source --out build/xoauth2-check-source
python tools/check_xoauth2_native.py --xl $xl --out build/xoauth2-check-installed
foreach ($mode in 'dynamic', 'static') {
    python tools/check_xoauth2_bench.py --xl $xl --native-linkage $mode --out "build/xoauth2-bench-$mode"
}
```
