# Docker 2.1.0

纯 xlang 客户端，使用 [Docker Engine API v1.48](https://docs.docker.com/reference/api/engine/version/v1.48/) 管理已有镜像和容器。保留 1.x 的状态、网络、重启策略、驱动和路径速查，以及 `parsePort`。

## 连接

`docker.Client(host, port, tls=null, bearer="", timeoutMs=30000)` 要求显式传入主机和端口。使用主机名或 IP，省略 URL 协议和路径。发往非回环地址或带有令牌的请求必须提供已配置信任根的 `TlsClientContext`，客户端按 host 校验证书。每次请求独立建连，按顺序使用客户端，最后调用 `close()`。

Docker 管理接口权限很高。请通过受信且有访问控制的代理连接，参考 [Docker 守护进程访问保护](https://docs.docker.com/engine/security/protect-access/)。令牌由支持 Bearer 的代理验证。标准库当前无法发送客户端证书，要求双向 TLS 的 Engine 需由代理提供客户端身份。不要为使用此包放开未认证的 Docker TCP 端口。回环 HTTP 只适合由调用者隔离的临时测试环境。

若本机已有这样的 HTTPS 代理，以下示例会读取仅自己可访问的令牌文件和 DER 格式的 CA 证书，检查服务是否应答。命令中的端口和文件路径需替换为实际值。令牌文件只含令牌本身，无行尾换行。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/docker/examples/ping.xl -- 9443 D:/private/token.txt D:/private/ca.der
```

## 运行一个任务

以下函数接收已连接的客户端和空闲的容器名，假定引擎已有指定镜像。只在容器正常结束、日志读取成功后移除该容器。发生错误时可按名称检查实际状态。

```xl
import docker

func runJob(docker.Client engine, string name) as int
    string id = engine.createContainer(name, "busybox:latest", ["/bin/echo", "hello"])
    engine.start(id)
    int code = engine.wait(id)
    auto output = engine.logs(id)
    print(Buffer(output.stdout).text())
    engine.remove(id)
    return code
end
```

- `ping()` 和 `version()` 访问无版本前缀的服务信息。其他方法固定使用 v1.48，需确认服务端支持该版本。`images()` 列出本地镜像，`listContainers(all=false)` 默认只列出运行中的容器，`inspect(name)` 返回容器详情。保留服务端 JSON 结构。
- `createContainer(name, image, command, tty=false, network="none")` 返回容器完整 ID。命令为字符串数组，传空数组使用镜像默认命令。不会自动拉取镜像或插入 shell。默认禁止容器网络，也可以显式选择 bridge。建议后续按返回的 ID 操作。
- `start(name)`、`stop(name, seconds=10)` 在改变状态时返回 true，已处于目标状态时返回 false。`wait(name)` 等待容器停止并返回退出码，包括非零退出码。等待时间受客户端超时约束。超时不会自动停止容器。`remove(name)` 不强制终止容器，也不移除卷。
- `logs(name, tail=1000)` 返回 `Logs`，分别提供 `stdout`、`stderr` 字节串和 `tty` 标识。非终端容器按 Docker 帧头拆分后再合并同一通道的字节。终端容器只有合并后的 stdout。日志可读性取决于服务端日志驱动。
- 请求体最多 1 MiB，普通响应体最多 16 MiB。参数错误抛 `ValueError`，HTTP 错误、非法返回及损坏的帧抛 `IOError`，关闭后调用抛 `RuntimeError`。不跟随重定向，写操作丢失回执时不重发，请先检查容器状态。

## 一边接收日志一边处理

`streamLogs(name, visitor, tail=1000, follow=true, maxFrameBytes=4194304)` 会先读取尾部日志，再跟随新输出。只看现有记录请传 `follow=false`，从现在开始跟随请传 `tail=0`。每次调用占用一条独立连接。客户端的 `timeoutMs` 仍限制整次请求的网络等待时间。

```xl
import docker

func firstOutput(docker.Client engine, string id) as bool
    return engine.streamLogs(id, func(docker.LogChunk chunk) as bool
        println(chunk.channel + " " + string(chunk.data.length))
        return false
    end, tail=1)
end
```

- 返回 true 表示流正常结束。回调返回 false 时立即断开并返回 false，容器继续运行。回调抛出的异常传给调用者。不要在回调中重入或关闭当前客户端。
- 非终端容器按完整帧交付，`chunk.channel` 为 stdout 或 stderr。空帧跳过。终端容器的 `chunk.tty` 为 true，只有合并后的 stdout，按字节块交付。`chunk.data` 是原始字节，可能含零字节。一行文字或一个 UTF-8 字符可以跨块，按行处理时请分别缓存每个通道未完成的行。
- 不累计整个响应。单帧默认最多 4 MiB，可设为 1 字节至 16 MiB。超限帧、非法通道或不完整帧会抛出 `IOError`。终端输出会按上限拆成更小的块。连接断开后不会自动重连或去重。
- [统计字节数范例](examples/stream.xl)接收 HTTPS 代理端口、令牌文件、DER 格式 CA 证书和容器名。只读取现有日志，按通道输出总字节数。

## 验证

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check docker --fetch
```

在 Windows x64 上使用 Python 3.12+、7-Zip、Git for Windows 中的 OpenSSL 和 QEMU。默认从 `D:/linux` 读取 `qemu/qemu-system-x86_64.exe`、`qemu/share` 和 CorePure64-16.2.iso。可使用 `--vm`、`--seven`、`--openssl` 改路径。首次下载 Docker 28.5.2 官方 Linux x64 静态包，后续可省略 `--fetch`。这些测试依赖不随扩展分发。

验证脚本在临时内存 Linux 中启动引擎，使用 vfs 和 cgroup v1。引擎强制双向 TLS，端口只转发到宿主回环地址。临时 HTTPS 代理检查随机令牌，再转发给引擎。测试镜像从虚拟机内的 BusyBox 构建，不挂载宿主磁盘，不使用现有容器、镜像或凭据。Python 直接向引擎复查退出状态和两条日志通道。

验证范围包括 Windows x64、HTTPS 代理、Linux 容器与禁用容器网络的模式。[服务测试](test/service.xl)读取运行中容器的第一帧日志，主动断开后检查容器仍在运行。另验证终端原始输出、[多路复用帧拆分与异常](test/streaming.xl)。其他客户端平台、bridge 联网、Unix 套接字、Windows 命名管道、直连双向 TLS 和镜像拉取仍需验证或开发。
