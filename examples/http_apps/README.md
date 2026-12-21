# HTTP 应用范例

这 6 个程序使用 XRT 版 `xhttp`、`xhttp-client`、`xhttp-policy` 和 `xhttp-server`。前三个程序只需要 `xhttp`，可以完全离线运行。后三个程序自行监听 IPv4 回环地址的临时端口，结束时关闭服务和网络引擎。它们不需要公网连接或额外的服务进程。

在仓库根目录运行以下命令。请使用已配好这些包的 `xl`。

```sh
xl run examples/http_apps/stdlib_url.xl
xl run examples/http_apps/stdlib_query.xl
xl run examples/http_apps/url_batch_builder.xl
xl run examples/http_apps/stdlib_http_client.xl
xl run examples/http_apps/stdlib_http_server.xl
xl run examples/http_apps/stdlib_http_server_app.xl
```

## 从地址到请求

1. [拆分地址](stdlib_url.xl) 输出 `url=ok`。观察 `hostText()` 和 `target()` 如何排除用户信息和片段。省略 HTTPS 端口和显式写出 `:443` 得到的实际端口相同，`hasPort` 与 `portIsDefault` 可以区分两种写法。
2. [构造和读取查询串](stdlib_query.xl) 输出 `query=ok`。使用 `QueryParams` 保留插入顺序和同名参数。读第二个 `lang` 时把出现次数索引指定为 1。
3. [批量生成搜索链接](url_batch_builder.xl) 输出 `https://example.com/app/api/search?keyword=xlang+demo6&page=1`。修改搜索词，观察空格、加号、中文和 `&` 如何编码。只对参数值做编码，避免重复转义整条链接。

## 从一次响应到多个站点

4. [流式接收响应](stdlib_http_client.xl) 输出 `200 11 stream-body`。正文回调先保存字节，完成回调再移交响应并通知主线程。收到的块数由网络决定，不能假定一个块恰好对应一个字符或一个完整消息。
5. [注册 GET 和 POST 路由](stdlib_http_server.xl) 读取路径参数和查询参数，再接收表单。观察缺省用户名 `guest`、表单空格解码和发送错误媒体类型时的 415 响应。
6. [在同一端口发布多个站点](stdlib_http_server_app.xl) 依次访问默认站点、专用站点、替换后的站点和移除后的默认站点。`Host` 只用作请求头，TCP 连接始终指向本机临时端口。

这组程序沿用旧版 `http_apps` 的脚本名，使用有类型的请求、路由和回调。旧脚本中的上传、压缩、取消、握手升级等场景有独立的包内范例，分别位于 `extlibs/xhttp-server/examples` 和 `extlibs/xhttp-client/examples`。完整的逐课练习从 [HTTP 扩展](../learn/extlibs/xhttp/README.md) 开始。

## C 对照范例

下面四个程序在配套 SDK 的根目录运行。把它们和同目录的 `http_example.h` 放在一起，保留 `examples/http_apps` 与 `extlibs` 的相对位置。

```sh
./xl run examples/http_apps/stdlib_url_c.c
./xl run examples/http_apps/stdlib_query_c.c
./xl run examples/http_apps/stdlib_http_client_c.c
./xl run examples/http_apps/stdlib_http_server_c.c
```

前两个程序分别打印 `url=ok` 和 `query=ok`。后两个在回环地址启动服务，并逐项打印检查结果。客户端演示流式响应和取消，服务端演示路由、表单、分片上传等。最后一行 `engine_close=ok` 表示客户端、服务端和网络引擎都已退出。主线程在 `xrtNetEngineTryDestroy` 返回忙时保留引用，稍后重试。

## 回归检查

在仓库中用以下命令逐个核对输出、编译依赖和独立程序的动态库导入。检查需要 `objdump` 和新的输出目录。将 `--xl` 的参数改成配套编译器路径。

```sh
python tools/check_xrt_http_apps.py --xl release/win_x64/xl.exe --out build/http-apps
python tools/check_xrt_http_c.py --xl release/win_x64/xl.exe --out build/http-c
```
