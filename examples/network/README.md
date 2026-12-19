# 用 xlang 写网络服务

先在 Windows SDK 目录打开终端。每个工程的正常入口可供浏览器或另一个终端连接，检查入口使用随机回环端口，完成断言后自动关闭。教学服务只绑定本机。源码仓库维护者先在仓库根目录运行 `python tools/network_sdk.py --check`，随后进入 `release/win_x64`。工具给示例工程安装私有依赖并记录摘要，保留旧项目使用的全局库。可用 `--out` 指定全新目录。

## N01–N04 传输

```powershell
./xl.exe run examples/network/transport.xl
./xl.exe run examples/network/transport.xl -- serve tcp 8081
```

第一条打印 `N01 N02 N03 N04 OK`。第二条持续接收客户端，Ctrl+C 停止。将 tcp 替换成下列模式练习。自动检查中的客户端可作为独立客户端代码的起点。

| 模式 | 请求与期望 | 练习 |
| --- | --- | --- |
| N01 tcp | 一个连接回显首块，测试用一个字节 T | 加长输入，观察 TCP 读写边界 |
| N02 frames | 依次写入十六进制 03 74 和 65 61 04 6D 69 6C 6B，读回带长度的 tea 和 milk | 让对端只发一半消息就关闭 |
| N03 udp | 给监听端发送一个数据报，收到相同的数据报 | 比较两个发送者的源端口 |
| N04 tls | 用课程 CA 验证 localhost，回显 T | 把校验名称改成错误值，检查握手结果 |

## H01–H03、H05、H07 浏览器可访问的服务

在 IDE 打开本目录的 `http.xlp` 并运行，或在终端执行下列命令。按回车停止服务后再执行下一行。

```powershell
./xl.exe run examples/network/http.xlp
./xl.exe run examples/network/http.xlp -- https 8443
./xl.exe run examples/network/http.xlp -- check
```

* H01 浏览器访问 http://127.0.0.1:8080/ 得到 hello xlang。
* H02 打开 /colors/blue 得到 blue。试试 /colors 和 POST /colors/blue，分别为 404、405。
* H03 HTTPS 使用内存中的课程身份与固定教学验证时间。浏览器默认不信任此 CA。使用 check 内的 TLS 客户端验证，禁止将课程私钥用于真实网站。
* H05 另开终端运行 `curl.exe --data hello http://127.0.0.1:8080/upload/note`，得到 streamed 5。练习更改 8 字节上限。
* H07 在本机 HTTP 页的浏览器控制台运行 `new WebSocket("ws://127.0.0.1:8080/rooms/public","chat").onmessage=e=>console.log(e.data)`，得到 ready。改成 private 后握手返回 403。

检查入口打印 `H01 H02 H03 H05 H07 OK`。如端口占用，运行时追加 `-- http 8088`。如果出现导入错误，请打开带锁文件的工程，保留同目录的 .xlang 依赖，避免直接运行依赖旧版全局包的单文件。

## H04、W01–W03 用 xweb 写页面和接口

打开 web.xlp 或运行 `./xl.exe run examples/network/web.xlp`。浏览器访问 http://127.0.0.1:8080/ 查看转义后的页面。试试 /colors/a%2Fb、/search?tag=tea&tag=coffee 和 /v1/ready。与 http.xl 对照，观察每个处理器省去了哪些资源管理代码。运行时追加 `-- serve 8088` 可选择端口。

* H04 使用 `curl.exe -d name=tea http://127.0.0.1:8080/form` 获得 JSON。向 /json POST 一份 JSON 文档可读取解析后的响应。
* W01 修改 /colors/{name}，比较相同请求在两个工程中的结果。
* W02 访问 /blocked、/failure 和 /double，观察日志中的 403、500 和 500。检查客户端只收到一个响应。
* W03 修改模板标题中的特殊字符并查看 HTML 源码。默认模板变量按 HTML 文本转义。

按回车停止服务。运行 `./xl.exe run examples/network/web.xlp -- check` 验收全部接口，最后一行应为 H04 W01 W02 W03 OK。
