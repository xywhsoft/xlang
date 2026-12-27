# ftp 2.0.0

使用 xlang 标准库的 TCP 客户端，支持被动模式 FTP 的登录、工作目录、文件管理和二进制传输。适用于隔离测试环境或已受保护的可信网络。**FTP 明文传输用户名、口令和数据**。本包不提供 FTPS、SFTP 或主动模式。

## 试用

仓库附带[只读下载范例](examples/download.xl)。以下命令连接本机 2121 端口，要求服务允许匿名访问并提供 `reference.bin`。没有本地服务时，可直接运行文末的自动验收脚本，它会启动临时服务并执行范例。

```powershell
$env:XLANG_PACKAGE_PATH = (Resolve-Path lib/bindings).Path
release/win_x64/xl.exe run lib/bindings/ftp/examples/download.xl -- 2121
```

具备写权限时，可在专用测试目录内使用下列操作。上传和下载会覆盖目标，选用可替换的测试文件名。

```xlang
import ftp

auto client = ftp.Client("127.0.0.1", 2121, timeoutMs=15000)
try
    client.login("local", "fixture")
    client.upload("example.bin", b"\x00ab\xff")
    assert client.download("example.bin") == b"\x00ab\xff"
    client.remove("example.bin")
    client.quit()
finally
    client.close()
end
```

## 接口与行为

- `Client(host, port=21, timeoutMs=15000, maxBytes=67108864)` 延迟到 `login(user, password)` 才联网。登录后自动选择二进制模式。一个对象一次执行一个操作，调用方负责同步。超时按一次操作的网络阶段累计计算。每次上传、下载或列目录默认最多 64 MiB。
- `pwd()` 读取当前目录。`changeDir(path)`、`makeDir(path)`、`removeDir(path)` 切换、新建和移除空目录。`listNames(path="")` 用 NLST 读取 UTF-8 名称。`rename(source, target)` 和 `remove(path)` 操作远端文件。路径和账号字段拒绝换行与 NUL。
- `upload(remote, data)` 接收 bytes，`download(remote)` 返回 bytes。`uploadFile(remote, localPath)` 和 `downloadFile(remote, localPath)` 分块读写。下载到同目录临时文件，收到成功结束应答、写入并关闭成功后再替换目标。上传中断可能在服务端留下部分文件。
- 按 [RFC 959](https://www.rfc-editor.org/rfc/rfc959.html) 区分传输开始与结束应答，支持多行响应。按 [RFC 2428](https://www.rfc-editor.org/rfc/rfc2428.html) 优先使用 EPSV。IPv4 对端明确不支持时回退 PASV，只采用应答中的端口，实际连接沿用控制通道对端。暂不支持断点续传和非 UTF-8 文件名。
- `connected()` 表示本地会话尚未关闭。控制连接出错或传输中断会关闭会话，可重新调用 `login`。明确拒绝文件请求时可继续使用会话。`quit()` 发送退出命令并关闭，`close()` 可重复调用。
- 保留原有 `replyCategory`、`replyText`、`cmdName`、`transferType`、`parsePasv`、`isPositive`。被动地址解析增加范围检查，非法 PASV 返回空串，非法 EPSV 由 `parseEpsv` 返回 0。旧的 `isPositive` 含 1xx 和 3xx，不能用来判断传输已成功。

## 验证

使用 Python 3.12 或更新版本，从仓库根目录运行下列命令。首次获取固定版本的 [pyftpdlib 2.2.0](https://pypi.org/project/pyftpdlib/2.2.0/) 及测试依赖，校验 SHA-256 后在仓库外解包。已有缓存时可去掉 `--fetch`。这些依赖仅用于测试。

```powershell
python -B tools/check_ftp_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

脚本仅监听回环地址。覆盖[协议解析](test/protocol.xl)、[真实服务往返](test/exchange.xl)、[超时和中断](test/interrupted.xl)、兼容用例和教学范例。服务端与客户端分别核对二进制文件哈希，传输被拒绝、超限、收到 426 或缺失结束应答时检查原文件不变。
