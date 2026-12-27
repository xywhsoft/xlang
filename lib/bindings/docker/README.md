# Docker 2.0.0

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
- 请求体最多 1 MiB，响应体最多 16 MiB，日志按尾部行数读取。参数错误抛 `ValueError`，HTTP 错误、非法返回及损坏的帧抛 `IOError`，关闭后调用抛 `RuntimeError`。不跟随重定向，写操作丢失回执时不重发，请先检查容器状态。

## 验证

```powershell
python -B tools/check_docker_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

在 Windows x64 上使用 Python 3.12+、7-Zip、Git for Windows 中的 OpenSSL 和 QEMU。默认从 `D:/linux` 读取 `qemu/qemu-system-x86_64.exe`、`qemu/share` 和 CorePure64-16.2.iso。可使用 `--vm`、`--seven`、`--openssl` 改路径。首次下载 Docker 28.5.2 官方 Linux x64 静态包，后续可省略 `--fetch`。这些测试依赖不随扩展分发。

验证脚本在临时内存 Linux 中启动引擎，使用 vfs 和 cgroup v1。引擎强制双向 TLS，端口只转发到宿主回环地址。临时 HTTPS 代理检查随机令牌，再转发给引擎。测试镜像从虚拟机内的 BusyBox 构建，不挂载宿主磁盘，不使用现有容器、镜像或凭据。Python 直接向引擎复查退出状态和两条日志通道。

当前证据覆盖 Windows x64、HTTPS 代理、Linux 容器与禁用容器网络的模式。其他客户端平台、bridge 联网、Unix 套接字、Windows 命名管道、直连双向 TLS、镜像拉取与持续日志流仍需验证或开发。
