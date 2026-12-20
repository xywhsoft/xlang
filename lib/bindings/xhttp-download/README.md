# xhttp-download

把一份完整的 HTTP(S) 文件下载到应用目录。适合小型资源包、离线表格和配置。客户端由调用方提供，可复用已启动的网络引擎和现有 TLS 配置。

```xl
import appstorage
import "xhttp-client" as client
import "xhttp-download" as download

func update(client.HttpClient http, string url, string digest) as int
    return download.fetch(http, url, "levels/地图.bin", "data", 4194304, 15000, digest)
end
```

- fetch(http, url, name, area, maxBytes, timeoutMs, expectedSha256) 同步请求并原子替换文件，返回保存的字节数。仅在工作线程或命令行中使用。area 默认是 cache，其他选项为 data 和 config。离线时可用 appstorage.readBytes(name, area) 读取上次成功的版本。
- start(http, url, maxBytes, timeoutMs) 返回 xhttp-client 的 HttpFuture。请求默认限量 16 MiB，最大 64 MiB，默认超时 30000 毫秒。响应完整缓存在内存中。客户端禁用本次 HTTP 缓存和自动重定向，请传最终地址。
- save(pending, name, area, expectedSha256) 消费已完成请求，校验成功后同步写入。返回字节数，允许空文件。非 200、非 identity 的内容编码、网络失败、取消、摘要不符或写入失败会抛出异常。expectedSha256 默认为空串，提供时应为来自可信渠道的 64 位十六进制 SHA-256 值。应用需自行安排同名文件的请求顺序。
- Android 打包须显式传 --permission android.permission.INTERNET。仅操作应用私有目录。为确保旧版宿主 xhttp 不会混入，请用配套 Clang SDK、工程锁文件或用 --extlibs 显式选择 toolchains/packages/common。

异步调用示例，轮询时不要阻塞界面。始终关闭请求，取消时先调用 pending.cancel()。提交保存前可在工作线程上等待。

```xl
auto pending = download.start(http, url, 4194304)
try
    if pending.waitFor(30000) == client.XWAIT_OK
        println(download.save(pending, "levels/地图.bin", "data", digest))
    else
        pending.cancel()
    end
finally
    pending.close()
end
```
