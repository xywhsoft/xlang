# minio 2.1.0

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

## 分片上传

[上传文件范例](examples/upload.xl)在回环服务的已有桶中写入或覆盖指定对象，完成后复查 ETag 并输出对象字节数。参数中的密钥文件只应包含密钥本身。

```powershell
xl run examples/upload.xl -- example-id D:/private/minio.key 9000 inventory archive/month.bin D:/data/month.bin
```

- `uploadFile(bucket, key, filename, mime="application/octet-stream", partSize=8388608)` 顺序读取普通文件并返回对象 ETag。分片大小可选 5 到 16 MiB。空文件和不超过一片的文件走单次 PUT，其余使用[分片上传](https://docs.aws.amazon.com/AmazonS3/latest/userguide/mpuoverview.html)。最多 10,000 片。文件长度变化会触发错误，同长度的并发改写无法检测。请在上传期间保持源文件不变。
- 每次只读取一片。缓冲、签名和网络发送还会占用额外内存。超时按请求计算。取得上传 ID 后，读文件、发分片或合并失败时，自动尝试一次撤销，保留原错误。未收到初始化响应或撤销失败时，服务端可能仍有残留分片，建议配置过期清理。合并应答丢失时，对象可能已经可见，先核对对象状态再决定是否重试。
- 若要自己管理进度，先用 `startMultipart(bucket, key, mime="application/octet-stream")` 取得上传 ID。随后用 `uploadPart(bucket, key, uploadId, partNumber, data)` 取得该片的原始 ETag。序号从 1 开始，按顺序保存每片的 ETag。单片不超过 16 MiB，非末片至少 5 MiB。手动上传时由调用方保证分片尺寸和编号连续。
- `completeMultipart(bucket, key, uploadId, etags)` 按数组下标顺序合并并返回对象 ETag。会检查[成功状态中可能携带的合并错误](https://docs.aws.amazon.com/AmazonS3/latest/API/API_CompleteMultipartUpload.html)。放弃时调用 `abortMultipart(bucket, key, uploadId)`。手动接口不会自动撤销或重发。可参考[完整用例](test/multipart.xl)。

## 接口与边界

- `createBucket(bucket)` 建桶，`bucketExists(bucket)` 检查是否存在，`deleteBucket(bucket)` 删除空桶。
- `putObject(bucket, key, data, mime="application/octet-stream")` 返回服务端原始 ETag。类型字段限无空白的可打印 ASCII。`getObject(bucket, key)` 返回字节串。`getRange(bucket, key, offset, count)` 从 0 起算，到达对象末尾可少于请求长度。
- `statObject(bucket, key)` 返回 `key`、`size`、`etag`、`lastModified` 和 `contentType`。`deleteObject(bucket, key)` 删除指定对象。`objectExists(bucket, key)` 与桶存在性查询只把 HTTP 404 视为缺失。
- `listObjects(bucket, prefix="", limit=1000, token="")` 调用 ListObjectsV2，返回一页 `items` 和 `nextToken`。每页 1 到 1000 项，令牌为空表示结束。列表没有媒体类型信息，按需调用 `statObject`。键按 UTF-8 原文传入，编码由客户端完成。服务端也可能按平台限制对象名。
- 输入非法抛出 `ValueError`。服务端错误和不符合约定的响应抛出 `IOError`。底层连接、超时和 TLS 错误向调用者传播。写入失去应答时，先查询对象状态再决定是否重试。客户端不跟随重定向，不自动重发请求。可以重复 `close()`，关闭后使用会抛出 `RuntimeError`。
- 单个请求上传或下载最多 16 MiB，采用内存缓冲。暂不支持自动分段下载、临时会话令牌、预签名 URL 或版本管理。1.0 的九个工具函数仍可调用，其中 `objectUrl` 仍只做字符串拼接。

## 验证

在仓库根目录使用 Python 3.12+ 和 `cryptography` 运行以下命令。首次下载后可省略 `--fetch`。

```powershell
python -B tools/check_minio_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

如果 Windows 服务启动困难，可在同一命令追加 `--linux-server D:/linux`，改用两个隔离的 Linux x64 服务。该目录需有 `qemu/qemu-system-x86_64.exe`、QEMU 的 `share` 目录和 `CorePure64-16.2.iso`。另需 7-Zip，可用 `--seven` 指定程序路径。每个虚拟机分配 2 GiB 内存，只转发本机回环端口，数据保存在内存中。两种方式均运行 Windows x64 客户端。

验证器校验 [MinIO 测试程序](https://github.com/minio/minio/releases/tag/RELEASE.2025-09-07T16-13-09Z) 的 SHA-256。它只在外部工作目录用临时凭据、独立数据目录和测试证书启动两个回环服务。Python 独立写入示例对象并复查 xlang 的列表和字节内容。另测分片文件跨边界读取、手动合并与撤销、空文件、HTTP 200 内嵌错误，以及清理失败后原错误的保留。用受控响应测试中途断开、拒绝访问、无效 XML、错误范围及恢复。服务程序、私钥与测试数据均不进入扩展包。其他平台和公网服务未验证。
