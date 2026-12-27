# rtmp 2.0.0

纯 xlang 的 RTMP 直播客户端和 FLV 标签读写器。保留 1.x 的编号查询和 URL 前缀判断。调用者提供已编码的媒体数据，运行时只用标准库。FFmpeg 和 MediaMTX 仅用于验证。

## 拉取一段直播

```xl
import rtmp

func main(...) as int
    auto stream = rtmp.Session("127.0.0.1",1935,"live","input",false)
    array<rtmp.Tag> tags = []
    try
        for i in range(30)
            tags.push(stream.read())
        end
    finally
        stream.close()
    end
    file.writeBytes("sample.flv",rtmp.encodeFlv(tags))
    return 0
end
```

示例需要已有的本机直播源 `rtmp://127.0.0.1:1935/live/input`。标签数包含配置、脚本和音频，片段能否独立解码取决于其中是否有对应配置和关键帧。对已有文件可运行 `xl run examples/inspect.xl -- sample.flv` 统计 AVC 数据包。

## 会话和数据

- `Session(host, port, app, name, publish, tls=null, timeoutMs=15000)` 完成连接、版本 3 简单握手和 AMF0 建流。host 不带协议，IPv6 地址省略方括号。一个会话承载一路直播，由单一调用方顺序使用。
- 省略 TLS 时使用明文 TCP，仅在可信的隔离网络中使用。RTMPS 传入含受信根和验证策略的 `TlsClientContext`，验证名取 host。见 [拉流测试](test/play.xl)。客户端不会自动回退到明文。
- `publish=false` 时用 `read()` 逐个读取音频、视频、脚本标签。`publish=true` 时用 `write(tag)` 推送。先发编解码配置，再按时间戳节奏提供媒体帧。见 [推流测试](test/publish.xl)。写入之间会处理已到达的控制消息，空闲时无后台心跳。
- 建连、每次读或写分别使用一次超时预算。流终止、传输或协议失败后关闭会话，重连由调用者决定。可重复调用 `close()`，直接释放连接。单个会话最多 64 个分块通道，未完成消息累计声明长度上限 32 MiB。
- `Tag(kind, timestamp, payload)` 使用 FLV 类型 8、9、18，时间戳为 0 至 4294967295 毫秒。payload 是标签体，包含媒体格式字节，长度 1 至 16777215 字节。`decodeFlv(bytes)` 和 `encodeFlv(array<Tag>)` 在内存处理 FLV v1，限制 64 MiB 和 10 万个标签，校验边界、流编号和前一标签长度。
- 兼容 `msgType`、`csidName`、`ucmEvent`、`audioCodec`、`videoCodec`、`frameType`、`commandName` 和 `validUrl`。`validUrl` 仅识别旧版前缀，不能保证地址可连。

## 验证和范围

在仓库根目录用 Windows x64、Python 3.12+、Git for Windows 的 OpenSSL 和现有 xl 执行。可用 `--openssl` 指定可执行文件。

```powershell
python -B tools/check_rtmp_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

脚本校验固定版本的 [MediaMTX](https://mediamtx.org/docs/publish/rtmp-clients) 1.16.1 和 [FFmpeg](https://ffmpeg.org/ffmpeg-protocols.html#rtmp) 7.1，只监听回环地址。FFmpeg 生成无声 H.264 色条，分别对 xlang 通过 RTMPS 拉取的文件、通过 RTMP 发布后由 FFmpeg 读回的画面逐帧比对。另用脚本对端验证交错分块、扩展时间戳、心跳、确认和畸形响应。临时测试证书和私钥在结束时清理。

当前仅覆盖简单握手、AMF0 控制命令和单路直播。未实现服务端、RTMPT、RTMPE、完整 AMF3、点播定位、鉴权协商、自动转码和自动重连。音频透传只有分块及文件测试，真实音视频同步、其他服务端、长时压力和其他平台仍待验证。
