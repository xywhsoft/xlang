# LDAP 2.0.0

纯 xlang 的 LDAPv3 客户端，使用 [RFC 4511](https://www.rfc-editor.org/rfc/rfc4511.html) 的 BER 消息和经过证书校验的 LDAPS。支持 Simple Bind、按 DN 读取、属性值相等查询、添加、替换属性、删除和 Unbind。保留 1.x 的操作名、结果码、属性说明和 DN 粗检。

## 读取一个已知条目

示例连接本机经授权的 LDAPS 服务，服务器证书需包含 127.0.0.1。根据实际配置修改端口、密码文件、DER 格式 CA 证书、绑定 DN 和条目 DN。密码文件需仅当前用户可读，按 UTF-8 原样读取，不额外添加换行。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/ldap/examples/name.xl -- 636 D:/private/password.txt D:/private/ca.der "cn=reader,dc=xl,dc=test" "uid=sample,ou=people,dc=xl,dc=test"
```

构造 `ldap.Client(host, port, tls, bindDn, password, timeoutMs=30000)` 时传入具备信任根和验证策略的 `TlsClientContext`。连接按 host 验证服务器标识，TLS 建立后才提交绑定请求。拒绝空密码。绑定和其他操作各有超时预算。单个连接顺序调用，正常结束时可以 `unbind()`，在 finally 中始终 `close()`。

## 查找与修改

以下函数接收已绑定的客户端，只在指定组织单元的直属条目中匹配一个 uid。查询值按原始字节编码，星号、反斜杠和括号不作为过滤表达式解析。

```xl
import ldap

func displayName(ldap.Client directory, string uid) as string?
    auto rows = directory.searchEqual("ou=people,dc=xl,dc=test", "uid", string.bytes(uid), ["cn"], 2)
    if rows.length == 0 then return null end
    if rows.length != 1 then throw ValueError "Ambiguous uid" end
    return rows[0].firstText("cn")
end
```

- `read(dn, attributes)` 使用 baseObject 范围。不存在时返回 null。`searchEqual(base, name, value, attributes, limit=100, subtree=false)` 返回 `array<ldap.Entry>`，可显式启用子树查询。两种读取均需提供非空属性名列表。
- `Entry.dn` 和 `Entry.attributes` 保留返回的条目与属性。`values(name)` 返回原始字节数组，缺失时为空。`firstText(name)` 取首个 UTF-8 文本值，缺失时返回 null。多值属性没有固定顺序，二进制字段请用 `values`。
- `add(dn, attributes)` 需要完整的对象类和必需属性。`replace(dn, attributes)` 只替换指定属性的整个值集。使用 `ldap.textAttribute("cn", "张三")` 创建单值文本属性，使用 `ldap.Attribute("mail", [b"a@xl.test", b"b@xl.test"])` 创建多值属性。替换时传空值数组表示清除该属性。`remove(dn)` 删除指定条目。写入请使用有相应权限的测试目录，完整例子见 [service.xl](test/service.xl)。
- `validDn` 仅用于旧版粗检。传入完整、正确转义的 DN，语法和 schema 由服务器校验。当前不自动跟随引用，不支持明文绑定、StartTLS、SASL 或分页控件。

请求和单帧响应上限为 4 MiB，搜索条目内容合计最多 16 MiB，条数上限可设为 1 至 1000。服务端截断结果、达到数量限制时抛出错误，不返回残缺列表。输入不合法抛 `ValueError`。服务器拒绝操作会抛出包含结果码和名称的 `IOError`，不回显服务端诊断正文。协议错误或连接中断后客户端关闭，调用者应先核实写入结果再决定是否重新连接。已关闭的客户端抛 `RuntimeError`。

## 验证

```powershell
python -B tools/check_ldap_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

Windows x64 验证需要 Python 3.12+ 和 OpenSSL，默认使用 Git for Windows 附带的 openssl.exe，可用 `--openssl` 指定路径。首次下载固定版本的 Temurin JRE 21、Eclipse ECJ 3.40 和 UnboundID LDAP SDK 7.0.7，核对摘要后可离线复查。以上仅供测试，不随扩展包分发。

测试在回环地址启动独立的 [UnboundID 内存目录服务](https://docs.ldap.com/ldap-sdk/docs/in-memory-directory-server.html)，生成临时证书和测试身份，不连接现有目录。直接读取后端验证 JIT、AOT 写入的多值、中文和二进制属性及删除结果。另测分段接收、丢失应答、错误消息编号、异常长度、引用和 Unbind。其他客户端平台、OpenLDAP 与 Active Directory 尚待实测。
