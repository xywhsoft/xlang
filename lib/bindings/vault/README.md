# vault 2.0.0

使用 Vault 的 [KV v2 HTTP API](https://developer.hashicorp.com/vault/api-docs/secret/kv/kv-v2) 读写版本化的键值数据。支持按版本读取、条件写入、元数据、列出子目录、软删除和恢复。包使用标准库的 TLS、HTTP/1 和 JSON。

## 使用

[只读范例](examples/version.xl) 使用本机的 TLS 服务，读取 `secret` 挂载点下指定键的当前版本号。它只输出版本号或 `missing`。请使用限定权限的令牌和受保护的令牌文件。

```powershell
xl run examples/version.xl -- 8200 D:/private/token.txt D:/private/ca.der app/config
```

以下函数在调用方指定的路径上写入新的配置值。首次创建时传 0，更新时传读取到的版本。如果有其他调用方先完成写入，Vault 会拒绝使用旧版本的请求。

```xl
import vault

func setColor(vault.Client store, string name, string color) as int
    auto prior = store.read(name)
    int version = 0
    if prior != null then version = prior.version end
    return store.write(name, {"color":color}, version)
end
```

## 接口

- `Client(token, host="127.0.0.1", port=8200, mount="secret", tls=null, timeoutMs=10000)` 使用已有令牌。主机名不带协议与端口。只有 `127.0.0.1` 与 `::1` 可用明文。其他主机必须提供验证服务端证书和主机名的 `TlsClientContext`。每个客户端请串行使用并在 `finally` 中 `close()`。
- `read(name, version=0)` 返回 `Entry` 或 `null`，后者表示识别到缺失或软删除。0 表示当前版本。可读取 `entry.version`、`entry.createdTime` 和字典 `entry.data`。删除后再写入时，先查元数据获得当前版本。
- `write(name, values, cas=-1)` 写入完整字典，返回新版本号。默认不设置条件，0 只允许首次创建，正整数要求当前版本匹配。不自动合并已有字段。
- `metadata(name)` 返回 `Metadata` 或 `null`。支持 `currentVersion`、`oldestVersion`、`deletionTime(version)` 和 `destroyed(version)`。`listKeys(prefix="")` 列出一层名称，子目录名带末尾斜杠。传入的路径使用未编码的原文，不加首尾斜杠。
- `deleteLatest(name)` 软删除当前版本。`deleteVersions(name, [1, 2])` 和 `restoreVersions(name, [1, 2])` 处理指定版本，每批 1 到 1024 项。不提供永久销毁接口。
- 参数错误抛出 `ValueError`，服务端拒绝、版本冲突及响应格式错误抛出 `IOError`。不会把服务端错误正文放进异常消息，不跟随重定向，不自动重发。写入应答丢失时，应先读取元数据和当前版本再决定如何处理。关闭后使用抛出 `RuntimeError`。
- 单次请求体限 4 MiB，响应限 16 MiB，服务端也可能设置更小的限制。保留 1.0 的路径和请求体辅助函数，令牌签发、自动续租及其他认证流程未实现。

## 复查

在仓库根目录使用 Python 3.12+ 和 Windows x64 的 xl 运行以下命令。

```powershell
python -B tools/check_vault_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器校验 [Vault 1.21.4](https://releases.hashicorp.com/vault/1.21.4/) 的下载摘要。使用仅监听回环地址、启用 TLS 的临时开发实例和独立测试配置，不读取用户的 Vault 令牌。Python 写入初始数据并复查各版本，另用受控响应测试错误处理。下载的服务端、临时证书与测试凭据不进入扩展包。Linux 和生产集群待验证。
