# xhttp-transfer

依赖 appstorage、xhttp、xhttp-client、xhttp-policy，支持 Windows x64、Linux x64 和 Android ARM64。只在工作线程或命令行中调用，避免阻塞 UI 或网络引擎。Android 打包需要显式传入 --permission android.permission.INTERNET。

## 下载

```xl
import "xhttp-client" as client
import "xhttp-transfer" as transfer

func savePack(client.HttpClient http, string url, string digest) as int
    return transfer.download(http, url, "maps/地图包.bin", "data", 1073741824, 300000, digest)
end
```

download 的参数依次为客户端、完整 URL、应用相对文件名、存储区、最大字节数、HTTP 超时毫秒数、预期 SHA-256、是否允许续传和可选 CancellationToken。返回保存后的文件总字节数。存储区默认 cache。数据需长期保留时请选择 data。默认上限为 8 GiB，超时 300000 毫秒。摘要默认不指定，推荐从可信渠道获取 64 位十六进制值。

- 网络线程每次交付一个响应块，由调用线程写入、增量校验并恢复接收。请求关闭自动重试、缓存、内容解压及重定向，请提供最终地址。只接受无编码或 identity 的完整响应，或通过续传校验的完整后缀。
- 默认启用续传。中途断开或取消且已收到有效的强 ETag 和部分内容时，在同一存储区的 .xl-transfer 目录保留临时文件与校验记录。该目录由扩展专用。下次用同一 URL 和目标调用会重新校验已保存内容，再发 Range 和 If-Range。URL 只记录摘要。
- 只有 206 的 ETag 和 Content-Range 与请求吻合，且收齐剩余数据时才拼接成功。返回 200 时从头写入。416 会丢弃已失效的断点并报错，下次调用重新下载。指定 resume 为 false 可强制从头下载，不保留本次失败的断点。
- 传输、取消或校验失败时抛出异常，原文件保持不变。完成下载且通过校验后才原子替换。断点在可处理的失败路径写入，不能保证进程被强行终止后的恢复。调用方需串行操作同一目标和临时文件。

## 上传

```xl
int status = transfer.upload(http, url, "maps/地图包.bin", "data", "PUT")
```

upload 依次接受客户端、完整 URL、应用相对文件名、存储区、HTTP 方法、媒体类型、HTTP 超时毫秒数和可选 CancellationToken。默认从 data 读取，以 PUT 和 application/octet-stream 发送，超时 300000 毫秒。也可显式选择 POST。

- 从文件按 64 KiB 读取，生产队列最多四块、256 KiB，写满后等待可写通知。请求采用 HTTP/1.1 chunked 原始正文，服务端必须支持分块请求。需要固定 Content-Length 或 multipart 的接口无法直接使用。
- 完整文件已被读取且服务端返回 2xx 时返回 HTTP 状态码。其他状态、短读、取消和网络失败会抛出异常。响应正文限 64 KiB。上传不自动重试或追随重定向。中途断开后，远端可能已处理部分数据，是否重试由应用与服务端共同决定。
- 上传期间不要改写源文件。下载与上传都可将 CancellationSource 的 token 传给最后一个参数。取消后需要等当前文件操作结束，网络等待期间约每 100 毫秒检查一次。
