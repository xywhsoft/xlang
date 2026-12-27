# minio 2.0.0

通过 S3 路径式 API 和 [Signature V4](https://docs.aws.amazon.com/AmazonS3/latest/API/sig-v4-header-based-auth.html) 操作存储桶与二进制对象。源码包使用 xlang 的 HTTP/1、TLS、摘要和 HMAC 接口，列表解析依赖发行包里的 `xml.etree 1.0.0`。服务端单独运行。

## 读取对象

[可运行示例](examples/fingerprint.xl) 读取回环地址上的对象并输出 SHA-256。先准备一个已有对象，把密钥保存在仅当前用户可读的文件中。以下示例参数依次是访问 ID、密钥文件、端口、桶和对象键。

```powershell
xl run examples/fingerprint.xl -- example-id D:/private/minio.key 9000 inventory reports/day.bin
```

客户端也支持写入、按区间读取及分页列举。下面的函数需要一个已存在的桶，调用时会写入或覆盖 `reports/day.bin`。

```xl
import minio

func save(minio.Client store, string bucket)
    string key = "reports/day.bin"
    string etag = store.putObject(bucket, key, b"abc\x00def")
    assert store.statObject(bucket, key).etag == etag
    assert store.getRange(bucket, key, 3, 2) == b"\x00d"
    auto page = store.listObjects(bucket, "reports/", 100)
    while true
        for entry in page.items
            println(entry.key, entry.size)
        end
        if page.nextToken == "" then break end
        page = store.listObjects(bucket, "reports/", 100, page.nextToken)
    end
end
```

## 连接和资源

`Client(accessKey, secretKey, host="127.0.0.1", port=9000, tls=null, region="us-east-1", timeoutMs=10000)` 接收不含协议名和端口的主机名。请使用限定访问范围的凭据，保持系统时钟同步。HTTP 明文只允许 `127.0.0.1` 或 `::1`。其他主机必须显式传入 `TlsClientContext`，按主机名验证服务端证书。一个客户端串行使用，每次请求一条连接。用 `finally` 关闭客户端。

```xl
import minio

func readRemote(string access, string secret, string host, string caFile, string bucket, string key) as bytes
    auto trust = TrustStore()
    assert trust.add(Certificate.fromDer(file.readBytes(caFile)))
    auto context = TlsClientContext(TlsVerifier(trust.snapshot(), TlsVerificationPolicy()))
    auto store = minio.Client(access, secret, host, 443, context)
    try
        return store.getObject(bucket, key)
    finally
        store.close()
    end
end
```

## 接口与边界

- `createBucket(bucket)` 建桶，`bucketExists(bucket)` 检查是否存在，`deleteBucket(bucket)` 删除空桶。
- `putObject(bucket, key, data, mime="application/octet-stream")` 返回服务端原始 ETag。类型字段限无空白的可打印 ASCII。`getObject(bucket, key)` 返回字节串。`getRange(bucket, key, offset, count)` 从 0 起算，到达对象末尾可少于请求长度。
- `statObject(bucket, key)` 返回 `key`、`size`、`etag`、`lastModified` 和 `contentType`。`deleteObject(bucket, key)` 删除指定对象。`objectExists(bucket, key)` 与桶存在性查询只把 HTTP 404 视为缺失。
- `listObjects(bucket, prefix="", limit=1000, token="")` 调用 ListObjectsV2，返回一页 `items` 和 `nextToken`。每页 1 到 1000 项，令牌为空表示结束。列表没有媒体类型信息，按需调用 `statObject`。键按 UTF-8 原文传入，编码由客户端完成。服务端也可能按平台限制对象名。
- 输入非法抛出 `ValueError`。服务端错误和不符合约定的响应抛出 `IOError`。底层连接、超时和 TLS 错误向调用者传播。写入失去应答时，先查询对象状态再决定是否重试。客户端不跟随重定向，不自动重发请求。可以重复 `close()`，关闭后使用会抛出 `RuntimeError`。
- 单次上传或下载最多 16 MiB，采用内存缓冲。暂不支持分片上传、临时会话令牌、预签名 URL 或版本管理。1.0 的九个工具函数仍可调用，其中 `objectUrl` 仍只做字符串拼接。

## 验证

在仓库根目录使用 Python 3.12+ 和 `cryptography` 运行以下命令。首次下载后可省略 `--fetch`。

```powershell
python -B tools/check_minio_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

验证器校验 [MinIO Windows x64 测试程序](https://github.com/minio/minio/releases/tag/RELEASE.2025-09-07T16-13-09Z) 的 SHA-256。它只在外部工作目录用临时凭据、独立数据目录和测试证书启动两个回环服务。Python 独立写入示例对象并复查 xlang 的列表和字节内容。另用受控响应测试中途断开、拒绝访问、无效 XML、错误范围及恢复。服务程序、私钥与测试数据均不进入扩展包。其他平台和公网服务未验证。
