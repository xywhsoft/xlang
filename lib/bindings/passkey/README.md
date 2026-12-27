# passkey 2.0.0

为 xlang 服务端提供 WebAuthn 注册和指定账户的登录验证。通过 [go-webauthn](https://pkg.go.dev/github.com/go-webauthn/webauthn/webauthn) v0.18.2 处理协议、挑战、COSE 公钥和签名校验。当前范围为 ES256、`none` 证明、要求用户验证和可发现凭据的注册，以及指定单条已有凭据的登录。验证依据见 W3C [注册流程](https://www.w3.org/TR/webauthn-3/#sctn-registering-a-new-credential)和[登录流程](https://www.w3.org/TR/webauthn-3/#sctn-verifying-assertion)。

## 接入

```xl
import passkey

auto rp = passkey.RelyingParty("example.test","https://example.test","示例应用")
auto registration = rp.register(b"sample-account","sample","示例用户")
println(registration.options())
registration.close()
```

示例只展示生成选项和取消。实际接入要把同一 Ceremony 保留到该用户的请求完成，不能用新对象校验上一轮响应。见[完整测试](test/flow.xl)。应用负责以下步骤。

1. 从服务端配置构造 `RelyingParty(rpid, origin, site)`。使用小写 ASCII 域名和精确的浏览器来源，域名必须与 RP ID 相同，不带路径或尾斜杠。使用 HTTPS，只有本地开发的 localhost 允许 HTTP。不要从来访请求的 Host 字段生成信任配置。
2. 注册前核实当前账户和注册权限。用服务端保存的 1 至 64 字节不透明用户标识调用 `rp.register(userId, name, display)`。登录时用 `rp.login(userId, savedRecord)`，第二个参数只可取自服务端可信存储。一个账户有多条凭据时，应用需先选择对应记录。
3. 将 `ceremony.options()` 的 JSON 返回给同一发起者。浏览器对其中的 `publicKey` 调用 `PublicKeyCredential.parseCreationOptionsFromJSON` 或 `parseRequestOptionsFromJSON`，再交给 `navigator.credentials.create` 或 `get`。浏览器实现需支持相关 JSON 方法，或由应用正确转换二进制字段。
4. 用浏览器返回的 PublicKeyCredential JSON 调用 `ceremony.finish(responseJson)`。每个对象独占一次挑战，有效期 120 秒。只在原进程中由一个调用方使用，绑定到发起时的账户和会话。成功或失败均消耗请求，取消或超时应 `close()`。验证不通过抛出 `ValueError`，使用已关闭对象抛出 `RuntimeError`。
5. 成功结果包含 base64url 的 `id`、存储字符串 `record` 和 `signCount`。注册时在 RP 内对凭据 ID 建立唯一约束，防止覆盖其他用户的记录。登录时用条件更新原子保存新的 record，避免并发写回旧计数。完成这些检查后再建立登录会话。不要把 record、原始响应或会话写入公开日志。

服务端生成挑战，无需传种子。旧版 `genChallenge(seed,len)` 仅为复算历史测试向量保留，不能用于认证。旧版 `validRpId`、`originMatches`、名称和标记函数只提供语法辅助。实际验证还会检查精确来源、RP、用户、挑战、签名、验证标记和计数器。没有提供浏览器 UI、账户授权、数据库、跨进程会话存储、无用户名登录或其他证明格式。

## 构建和验证

Windows x64 下使用 Python 3.12+（本次使用 cryptography 51.0.1）、w64devkit GCC 15.2.0、GNU binutils 和现有 xl。在仓库根目录执行

```powershell
python -B tools/check_passkey_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器检查 Go 1.27.5、[固定模块清单](native/modules.json)和 python-fido2 2.3.0 的 SHA-256。先在仓库外准备发布源码，再离线构建动态库。对 MinGW 产生的 BigObj 中间文件，构建辅助程序调用 objcopy 转换为 cgo 能读取的标准 x64 COFF。随归档附依赖声明和许可证。运行端使用匹配的归档及 DLL，不依赖 Python 或 Go 工具链。

测试只用内存中新建的软件认证器。覆盖注册、两次登录、签名计数更新、来源和用户不符、用户未验证、密钥不同、重复计数、格式错误以及会话释放。真实浏览器、平台认证器、硬件密钥、其他平台及生产安全评审仍待验证。
