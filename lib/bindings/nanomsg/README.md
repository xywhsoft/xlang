# nanomsg 2.0.1

通过 nanomsg 1.2.1 的标准模式套接字收发二进制消息。先运行包内 `xl run examples/request.xl`，在同一个进程的 REQ 和 REP 间发送请求、接收包含零字节的回复。

```xl
import nanomsg

auto jobs = nanomsg.Socket("PULL", timeoutMs = 1000)
auto producer = nanomsg.Socket("PUSH")
int listener = jobs.bind("inproc://jobs")
int connection = producer.connect("inproc://jobs")
if not producer.send(b"a\0b") then throw RuntimeError "发送超时" end
auto data = jobs.receive()
if data != null then println(data.length) end
producer.shutdown(connection)
jobs.shutdown(listener)
producer.close()
jobs.close()
```

## 套接字

- `Socket(kind, timeoutMs=2000, maxBytes=1048576)` 支持 PAIR、PUB/SUB、REQ/REP、PUSH/PULL、SURVEYOR/RESPONDENT 和 BUS。协议名忽略大小写。超时单位为毫秒，0 表示立即尝试。单条消息上限为正整数，最多 2147483647 字节。
- `bind(address)` 和 `connect(address)` 允许多个端点，返回当前套接字的端点编号。`shutdown(id)` 移除指定端点。`close()` 可重复调用，销毁时也会关闭套接字。不要同时从多个线程操作同一个对象。
- `connect` 返回表示已开始连接。可以用 `writable(ms=0)` 和 `readable(ms=0)` 等待可写和可读状态。连接断开后上游会重连，建连前可用 `setReconnectInterval(ms)` 设置间隔。REQ 的自动重发间隔由 `setResendInterval(ms)` 设置，服务端应能处理重复请求。SURVEYOR 用 `setSurveyDeadline(ms)` 设置问卷期限。
- `send(bytes)` 成功返回 true，等待超时返回 false。成功表示本地接受了消息。需要确认到达时请使用应用层回复。`receive()` 返回独立的 bytes，超时为 null，合法空消息为 `b""`。PUB 可能丢弃尚未连接时的消息，SUB 要先 `subscribe(prefix)`，默认空前缀匹配全部，`unsubscribe(prefix)` 取消对应订阅。
- 参数越界或包装层发现超限时抛出 ValueError。TCP 还会在传输层检查 NN_RCVMAXSIZE，超限可能导致上游断开并重连，调用方最终看到超时。无效地址、已关闭对象和协议状态错误抛出 RuntimeError。REP 必须先收到请求再回复。

## 兼容与边界

`getProto` 和 `getBody` 会把无效的十六进制文本报告为 `ValueError`，包括位数为奇数的输入。空正文合法，消息头仍须完整。

保留 1.0 的十个辅助函数。旧 `header`、`message`、`getProto`、`getBody` 使用十六进制表示的八字节头和文本正文，支持长正文和内嵌零字节。`protoName`、`validProto` 同时识别旧的问卷编号 0x60/0x61 和上游 0x62/0x63。其余为 `transportName`、`address`、`version`、`defaultPort`。发送时直接传正文，由库完成握手和 TCP 长度编码。请勿把旧辅助格式当作传输层数据再次包装。

本轮验收范围是 Windows x64 的 inproc 和回环 TCP。未验收 IPC、WebSocket、BUS 多节点、多平台或长期负载。默认传输没有加密或身份验证，请只用于可信环境。

## 构建与复核

在仓库根目录使用 Python 3.12、CMake、GCC/G++ 和 make，运行 `python -B tools/check_message_extlibs.py nanomsg --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild`。脚本固定[上游源码](https://github.com/nanomsg/nanomsg/tree/1.2.1)的摘要，在 Windows 外部构建副本中把 worker_win.h 的接收回调形参改为与两个实现相同的 `void *`，再将静态库链接到包内动态库。包内保留 COPYING 和 AUTHORS。

工具在仓库外解包验收，分别用 JIT、AOT 连接 Python 标准库实现的 TCP 对端，核对握手、空消息、128 KiB 二进制消息和强制断开后的重连。重复构建复用同一份上游静态库。工具不会安装或覆盖运行目录。
