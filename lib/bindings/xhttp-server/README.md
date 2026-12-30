# xhttp-server

`import "xhttp-server" as server` 将原生 HTTP/1.1 服务器绑定到已启动的 `NetEngine`。包依赖同版本的 `xhttp`。

示例命令从配套 SDK 根目录运行。

## 先离线学习路由

下面的程序直接使用 XRT 的路径匹配器和路由索引，无需监听端口。

```sh
./xl run extlibs/xhttp-server/examples/route_pattern.xl
./xl run extlibs/xhttp-server/examples/route_index.xl
./xl run extlibs/xhttp-server/examples/route_budget.xl
./xl run extlibs/xhttp-server/examples/route_methods.xl
./xl run extlibs/xhttp-server/examples/route_parameters.xl
./xl run extlibs/xhttp-server/examples/copy_route_parameter.xl
./xl run extlibs/xhttp-server/examples/route_values.xl
./xl run extlibs/xhttp-server/examples/route_input.xl
./xl run extlibs/xhttp-server/examples/preview_routes.xl
```

1. [单个模板](examples/route_pattern.xl) 输出 `lee a%2Fb/c`。`HttpRoute.validate` 返回捕获数。试着把末尾的 `{path...}` 改成 `{path}`，再观察为何没有输出。单段参数只匹配一个非空段，重复斜杠和尾斜杠都有意义。
2. [路由索引](examples/route_index.xl) 输出 `GET /books/latest 11`。`HttpRouter.open` 按值保存配置，`add` 复制方法名和模板。默认上限为 4096 条路由、16384 个节点、4 MiB 文本。`freeze` 成功后可重复查询，继续注册会报错。把请求方法改成 POST，可以观察方法不允许的状态。
3. [路由容量](examples/route_budget.xl) 将 `MaxRoutes` 设为 2。第三次注册被拒绝后，检查路由数量、节点数量和已用文本字节数保持不变。冻结后查询原有的静态路径，依次输出 `limit 2` 和 `latest 10`。试着把上限改成 3，同时调整断言，观察新路由会占用哪些资源。
4. [允许的方法](examples/route_methods.xl) 依次输出 `GET`、`HEAD`、`POST`。试着去掉 GET 注册，再观察 HEAD 是否还在。
5. [按名字读取路由参数](examples/route_parameters.xl) 输出 `matched 7`。只比较值时用 `params.matches(name, value)`，名称区分大小写，值按路径原始字节比较，保留百分号转义。找不到名称时返回 `false`。
6. [把页面对象关联到路由](examples/route_values.xl) 输出 `latest` 和 `book 1`。静态路径 `/books/latest` 优先于 `/books/{id}`。注册时将业务对象传给 `HttpRouteTable::<Page>` 的 `add`，冻结后按方法和路径取得原对象。
7. [检查外部路径](examples/route_input.xl) 输出 `invalid`、`miss`、`match a%2Fb` 和 `HEAD true`。格式错误、合法路径未命中、原始参数以及允许的方法分别处理。把 `%ZZ` 改为合法转义时，先检查容量不足的状态。
8. [预览路由优先级](examples/preview_routes.xl) 在一次回调内建立索引。先注册参数路径，再注册静态路径，仍会优先命中静态路径。输出 `latest 11` 和 `book 10 parameters 1`。

`HttpRouter.scoped(config, preview)` 适合临时构建索引并立即查询。回调接收 `HttpScopedRouter`，支持与 `HttpRouter` 相同的注册、冻结和查询操作。成功时返回 `true`。返回 `false` 会使本次调用失败，抛出的异常会传回调用方。回调结束时索引自动销毁，保存的引用也随之失效，无需调用 `close()`。需要在多次请求间共享索引时，使用 `HttpRouter.open` 并在使用完毕后关闭。

`HttpRoute.tryLookup` 和 `routes.tryMethods` 在输入格式错误时返回 `XHTTP_ROUTE_ERROR` 或 `XHTTP_ROUTER_ERROR`，第二个结果为零。传入路径的原始字节时使用 `tryLookupBytes` 或 `tryMethodsBytes`。路径以斜杠开始，不带查询串或片段，保留百分号编码。模板仍使用字符串。未冻结路由、分配失败和访问函数抛错仍会引发异常。`lookup` 和 `methods` 仍通过异常报告非法输入。

仅比较方法名时，在访问函数中使用 `methods.matches(index, name)`。比较区分大小写，超出范围返回假。需要在回调结束后保留名称时调用 `at` 复制字节。使用 `tools/check_xhttp_server_bench.py --workload route_input` 可对照直接比较和复制后比较的开销。

`routes.visit(method, path, capacity, read)` 同时读取编号、标志和捕获参数，无需复制方法名和模板。只有完整命中时才同步调用 `read`。收到 `XHTTP_ROUTER_MORE` 时第二个返回值是所需容量，可以按此值重试。需要原方法名和模板时使用 `routes.lookup`。小容量的捕获使用局部存储，大容量会申请临时空间。

要在回调结束后使用参数，`params.value(name)` 可以取得独立的字节串。也可以在外层准备一块 `Buffer`，在回调内用 `auto state, needed = params.valueInto(name, output)` 复制到这块内存。名称区分大小写，路径按原始字节复制，不解码百分号转义，也不追加结束符。

| 返回状态 | needed | output 的内容 |
| --- | --- | --- |
| `XHTTP_ROUTE_MATCH` | 已写入的字节数 | 只覆盖开头的这些字节，尾部保持原样 |
| `XHTTP_ROUTE_MORE` | 需要的总字节数 | 保持原样，可在当前回调内扩容重试 |
| `XHTTP_ROUTE_MISS` | 0 | 没有这个参数，保持原样 |

[复制路由参数](examples/copy_route_parameter.xl)用 4 字节的缓冲区读取 `a%2Fb/c`。第一次空间不足，第二次成功，输出 `bytes 7` 和 `escaped true`。把路径中的 `a%2Fb/c` 改为 `abc`，会直接写入 3 字节，输出变成 `bytes 3` 和 `escaped false`。只有缓冲区可以带出回调，`params` 仍会在回调结束时失效。

`params.withParam(name, visit)` 找到参数后同步调用一次访问函数，返回 `true`。否则返回 `false` 并跳过访问。回调中的 `part.size` 是值的字节数，`part.equals(value)` 直接比较。访问 `part.name` 或 `part.value` 时才复制对应的字节。内层回调结束后 `part` 就失效，即便外层的 `params` 仍可使用。

在重复查询的路径中，可以把不依赖外部变量的检查写成具名函数，直接传给 `visit` 和 `withParam`。例如下面的代码检查 `/books/{id}` 捕获的编号。两个回调都在当前调用内结束。

```xl
import "xhttp-server" as http

func checkId(http.HttpRouteParam part)
    assert part.equals("42")
end

func checkBook(http.HttpRouteParams params)
    assert params.withParam("id", checkId)
end

func main(...) as int
    auto routes = http.HttpRouter.open(http.HttpRouter.defaults())
    try
        routes.add("GET", "/books/{id}", c_size(10))
        routes.freeze()
        auto status, count, flags, tag = routes.visit("HEAD", "/books/42", c_size(1), checkBook)
        assert status == http.XHTTP_ROUTER_MATCH and count == 1
        assert flags == http.XHTTP_ROUTER_HEAD_FALLBACK and tag == 10
        println("matched", int(tag))
    finally
        routes.close()
    end
    return 0
end
```

`tools/check_xhttp_server_bench.py --workload route_visit` 在同一张冻结路由表上分别测量预先保存的闭包、直接比较、嵌套访问和复制后比较。C 端都取出 `id` 并与 `42` 比较。测试在内存中执行，不包含网络收发或 WebSocket 握手。用 `--workload route_copy` 对照 `value` 和 `valueInto`。复用输出区可以减少分配。对于很短的值，借用和检查缓冲区也会占用时间。如果只想判断是否相等，直接调用 `matches`。

`routes.probe(method, path)` 只返回状态、捕获数量、标志和路由编号，适合按编号分发、统计或预查。没有参数的命中返回 `XHTTP_ROUTER_MATCH`。有参数的命中返回 `XHTTP_ROUTER_MORE`，编号和标志仍有效。要读取参数时，按返回的数量再调用 `lookup` 并传入访问函数。404 和 405 分别对应 `XHTTP_ROUTER_NOT_FOUND` 和 `XHTTP_ROUTER_METHOD_NOT_ALLOWED`，此时三个数值为零。零也是合法的路由编号，判断命中要看状态。非法路径、非法方法、尚未冻结或已关闭的索引会抛错。

`HttpRoute.lookup(pattern, path, capacity, visit)` 和 `routes.methods(path, capacity, visit)` 返回状态及数量。`routes.lookup(method, path, capacity, visit)` 还返回标志、注册的方法、模板和路由编号。`tag` 仅用作不透明的 `c_size` 编号，默认值为 0。它不持有语言对象。标志可区分 `XHTTP_ROUTER_HEAD_FALLBACK` 和 `XHTTP_ROUTER_ANY_METHOD`。

已经知道请求方法时，用 `tryProbe(method, path)` 按路由编号预查，用 `tryVisit(method, path, capacity, read)` 读取参数。如果路径保存在 `bytes` 中，可直接使用 `tryProbeBytes` 和 `tryVisitBytes`。输入应为不带查询串的原始路径，`/books/a%2Fb` 里的参数仍是 `a%2Fb`。这些接口不返回方法名和模板副本。[按原始路径分发](examples/route_input.xl)演示了 HEAD 回退到 GET 后按需分配捕获槽的过程。

- 非法路径返回 `XHTTP_ROUTER_ERROR`，数量、标志和编号均为零。非法方法、未冻结、已关闭、分配失败与访问函数抛错仍按异常处理。
- `MORE` 时保留数量、标志和编号。只有 `MATCH` 才调用访问函数，参数视图仅在访问期间有效。
- 运行 `tools/check_xhttp_server_bench.py --workload route_bytes` 对照手写 C 的预查和按编号分发。两组输入都在计时前准备好。

需要关联对象时，使用 `HttpRouteTable::<T>(HttpRouter.defaults())`。登记时调用 `add(method, pattern, value)`，全部登记完成后调用 `freeze()`。`probe`、`visit`、`lookup` 以及以上四种 `try` 分发接口的最后一个结果是 `T?`，其他结果和 `HttpRouter` 相同。`MATCH` 和 `MORE` 都能取得登记值。没有匹配项、方法不允许或返回路径错误时，登记值为 `null`。根据状态判断是否命中。方法枚举仍用 `methods`。

表在 xlang 数组中保留业务值，传给 XRT 的只有内部编号。重复注册或分配失败会撤销新增值。关闭表会释放表持有的引用，已经取出的对象仍然有效。在创建表的线程用 `finally` 关闭它。可用 `tools/check_xhttp_server_bench.py --workload values` 分别测量对象查询和带参访问，均不计入建表时间。

- 容量默认是 0。容量不足返回对应的 `MORE` 和所需数量，不调用访问函数。索引仍返回命中信息。路径不存在返回 `XHTTP_ROUTER_NOT_FOUND`，方法不允许返回 `XHTTP_ROUTER_METHOD_NOT_ALLOWED`。无效模板、非法路径和分配失败抛出错误。
- 完整命中时才同步调用可选的 `visit`。参数的 `nameAt`、`valueAt` 和方法列表的 `at` 从 0 开始计数，越界返回 `null`。按名称查询的 `value` 区分大小写。两个视图都在回调结束时失效，读出的字节和返回的方法名、模板可以继续使用。
- 容量不超过 8 时描述符使用栈空间，更大的请求会临时分配数组。索引属于创建线程，使用 `finally` 调用 `close()`。要在 HTTP 服务里注册请求处理函数，请继续学习 `HttpServerRouter`。

## 离线处理静态资源请求

这四步只处理路径和 HTTP 协议字段，不会访问磁盘或启动服务。

```sh
./xl run extlibs/xhttp-server/examples/static_path.xl
./xl run extlibs/xhttp-server/examples/static_buffer.xl
./xl run extlibs/xhttp-server/examples/static_range.xl
./xl run extlibs/xhttp-server/examples/static_response.xl
```

1. [映射路径](examples/static_path.xl) 输出 `icons/blue sky.svg`。`HttpStaticPath.defaults()` 返回根挂载点和可移植文件名标志。挂载点按解码后的完整路径段匹配，未命中时 `matched` 为假，`path()` 返回 `null`。命中后先用 `clear()` 释放结果再复用对象，最后用 `close()` 关闭对象。
2. [复用缓冲区](examples/static_buffer.xl) 输出 `app.js`。`measure` 返回状态、相对路径的字节数和原路径是否有尾斜杠。用 `writeInto` 写入时需要多留一个字节。命中时传入空缓冲区或容量不足，`writeInto` 会抛错。`tryWriteInto` 返回匹配状态、路径字节数、尾斜杠标记和是否写入。若已匹配但未写入，原字节保持不变，将缓冲区长度调整到路径字节数加一后重试。未匹配时不会写入。
3. [计算范围](examples/static_range.xl) 输出 `206 2 4 3`。试着把 `bytes=2-4` 改为 `bytes=8-20`，观察结尾如何裁剪。范围缓冲区要容纳配置中的 `MaxRanges` 个原生记录。仅使用结果中前 `RangeCount` 条，单条大小和读取方法由 `xhttp.ByteRanges` 提供。
4. [构造响应字段](examples/static_response.xl) 输出 `bytes 2-4/10`。测量和构建使用同一份计划、范围记录、实体信息和配置。多个区间需要指定 `boundary`。在同步回调中读取状态、正文长度和字段，结束后只保留复制出的字节。工作区独立于范围缓冲区，构建期间不要改写。`build` 遇到空间不足会抛错。`tryBuild` 返回是否构建成功及所需工作区字节数。空间不足时工作区保持原样，回调不会执行。无效参数和回调异常仍会抛出。

## 本机服务

```sh
./xl run extlibs/xhttp-server/examples/serve_over_loopback.xl
./xl run extlibs/xhttp-server/examples/inspect_peer.xl
./xl run extlibs/xhttp-server/examples/abort_one_connection.xl
./xl run extlibs/xhttp-server/examples/retry_file_body.xl
./xl run extlibs/xhttp-server/examples/serve_file_preview.xl
./xl run extlibs/xhttp-server/examples/negotiate_reply.xl
./xl run extlibs/xhttp-server/examples/switch_virtual_host.xl
./xl run extlibs/xhttp-server/examples/read_multipart_file.xl
./xl run extlibs/xhttp-server/examples/route_over_loopback.xl
./xl run extlibs/xhttp-server/examples/check_units_in_middleware.xl
./xl run extlibs/xhttp-server/examples/send_early_hints.xl
./xl run extlibs/xhttp-server/examples/choose_response_storage.xl
./xl run extlibs/xhttp-server/examples/serve_https_over_loopback.xl
./xl run extlibs/xhttp-server/examples/route_https_over_loopback.xl
./xl run extlibs/xhttp-server/examples/stream_upload_over_loopback.xl
```

五个示例均在回环地址绑定动态端口，依次输出 `200 hello`、`200 blue`、`200 secure`、`200 blue` 和 `200 streamed`。HTTPS 示例使用配套公开教学证书，只用于本机练习。

## 启动与等待

### 接收上传和处理未匹配的请求

[分块上传](examples/stream_upload.xl)用 `HttpServerEvents.open(request, headers, body, notice, shutdown)` 配置回调。五个参数都可以省略。[只订阅连接通知](examples/observe_default_reply.xl)展示如何用 `open(notice=...)` 统计连接，同时保留 XRT 的默认响应。不传 `request` 时，普通服务返回 404，路由表保留默认的未命中和方法处理，虚拟主机表对未知主机返回 421。传入 `request` 则可自定义回退行为。

将这组回调传给 `HttpServer.startEvents`，请求到达时依次执行以下操作。

1. `headers` 根据请求头选择正文策略。可以用 `connection.setRequestBodyLimit` 限制正文大小。省略该回调时默认缓冲。
2. 返回 `XHTTP_SERVER_BODY_STREAM` 后，`body` 按块接收数据。回调中可用 `chunk.size` 统计长度，需要保存时调用 `chunk.copy()`。正文分块边界可能与发送时不同。
3. `request` 处理完整请求。流式模式下用 `request.bodyBytes` 读取总长度，正文不会再次缓冲。

[自定义缺省路由](examples/default_route.xl)中，`router.startEvents` 先尝试匹配路径，未匹配时调用传入的请求处理器。已匹配的路由如果没有自己的请求头或正文回调，也会继承服务级的对应回调。需要缓冲的路径应显式返回 `XHTTP_SERVER_BODY_BUFFER`。虚拟主机同样支持 `startEvents`。保留 XRT 默认的 404、405 和 OPTIONS 行为时直接使用 `start`。

`notice` 收到 `HTTP_SERVICE_OPEN`、`HTTP_SERVICE_CLOSE` 或 `HTTP_SERVICE_ERROR`。监听器报错时 `event.connection()` 可能为空。使用 `event.raiseCause()` 查看错误。通知对象、连接视图和正文块只在当前回调内有效。工作线程可能并发调用处理器，共享数据需要同步。

[观察正文限额错误](examples/inspect_failure.xl)在本机对 3 字节的请求应用 2 字节限额，客户端收到 413，监听器本身仍可用。通知用 `event.error`，服务控制对象、连接和连接信息视图用 `error()`。没有错误时得到 `null`。读取 `HttpServiceError` 的 `kind`、`code`、`systemCode`、`line`，或用 `domain()`、`operation()`、`message()`、`data()`、`file()` 取出文本。`cause()` 可沿错误链继续查询，直到返回 `null`。错误和深层原因的视图都只在当前回调内有效，取出的数值和文本可以保存。

服务对象和独立连接引用可调用 `withError(visit)`。有错误时同步调用一次并返回 `true`，没有时跳过访问函数并返回 `false`。访问函数抛出的异常向调用方传播。服务错误指监听器的终止原因，单个请求的解析错误应从对应通知或连接读取。

服务会保留自己的回调引用。启动后可以关闭事件对象，或用它继续启动其他服务，最终由每个服务各自触发一次 `shutdown`。HTTPS 使用 `startEventsTls`，多端点使用 `startManyEvents` 和 `startManyEventsTls`。参见[作用域与回退测试](test/service_events_contract.xl)和[失败恢复测试](test/service_events_failures.xl)。

### 监听多个地址

[多地址监听范例](examples/serve_two_addresses.xl)把两个回环地址放入 `NetAddressList`，用 `startMany` 启动一个服务。端口填 0，由系统分配端口。将 `config.SharedPort` 设为 `true` 后，两个地址共用同一端口，客户端依次收到 `public` 和 `staff`。按列表中的地址顺序从 0 编号，通过 `connection.endpoint` 区分入口，使用 `service.localPort(index)` 查询实际端口。

`HttpServer`、已冻结的路由表和虚拟主机都提供 `startMany` 和 `startManyTls`。HTTPS 版本对列表内的地址使用同一个 TLS 上下文。可以通过 `AcceptQueueLimit` 调整接受队列上限。`ReusePort` 选择原生端口复用模式，支持情况取决于系统。[监听测试](test/endpoints_contract.xl)验证五个端点共享端口，以及后续绑定失败后前面端点的释放。

从 `HttpServer.defaults()` 取得配置，再调整 `config.Listen`。传入单个地址或 `NetAddressList` 时，启动函数会把这份配置复制给每个地址。保留默认地址选项可沿用 Windows 的独占绑定与 Linux 的地址复用。

需要逐个设置时，参照[按地址分配工作线程](examples/serve_worker_addresses.xl)。用 `HttpListenerList.open()` 创建列表，每次 `add(address, listener)` 都复制地址和当前的 `HttpListenConfig`。可从 `config.Listen` 取得初值。列表传给 `startMany`、`startManyTls`、`startManyEvents` 或 `startManyEventsTls` 时，逐项设置取代 `config.Listen`，服务级配置和 TLS 上下文仍然共用。空列表会抛错，启动完成后可以立即关闭列表。

- `config.AcceptQueueLimit` 限制整个服务的接受队列。`config.Listen.AcceptQueueLimit`、`AcceptConcurrency`、`Backlog` 分别控制单个监听器的队列、并发接受数和系统监听队列。
- 默认按 `XNET_ACCEPT_ROUND_ROBIN` 分发连接。设为 `XNET_ACCEPT_LOCAL` 时，由 `Affinity` 对工作线程总数取余选择线程。见[指定处理线程](examples/listener_options.xl)。
- `config.Listen.ReusePort` 只设置监听器的端口选项。`config.ReusePort` 选择服务级端口复用模式，此时 XRT 为每个工作线程创建监听器，覆盖线程选择、分发、独占和端口复用设置。
- `config.Listen.Stream` 控制读取模式、缓冲区、写入水位和 TCP 选项。内核收发缓冲区大小为 0 时继承引擎值。`KeepAlive` 控制 TCP 保活。HTTP 空闲超时使用 `config.IdleTimeout`。

[参数测试](test/listener_options_contract.xl)覆盖默认值、无效选项和修正后重新启动。[配置性能对照](bench/listen_workload.xl)使用 `tools/check_xhttp_server_bench.py --workload listen`，分别比较默认值构造与字段修改、两个监听器和五个监听器的配置。手写 C 使用栈数组，xlang 包含列表创建、扩容和关闭，不含网络和回调开销。

- `HttpServer.start(engine, address, config, request, shutdown)` 启动一个明文端点。由 `HttpServer.defaults()` 取得原生 HTTP 配置和毫秒超时。`localPort()` 查询实际绑定端口，`stats()` 取得原生统计快照。
- `HttpServer.startTls(engine, address, config, context, request, shutdown)` 启动 HTTPS 端点。第二个重载在 `context` 后接收 `TlsStreamOptions`，可设置握手和关闭超时。显式 ALPN 使用 `http/1.1`；空列表保留无 ALPN 的配置。
- `request` 在连接 Worker 执行。回调参数在回调结束时失效。`header(name)` 读取请求头，未找到时返回 `null`。缓冲请求的 `body()` 返回独立字节。`reply(status, contentType, body, headers)` 接收以空行结束的 HTTP 字段块，例如 `"Cache-Control: no-store\r\n\r\n"`。请求处理抛出错误时，绑定会尝试发送 500，连接已提交响应或无法发送时会中止连接。
- 在请求回调内，`connection.tls()` 给出借用的 TLS 流视图。可读取协商后的版本、密码套件和 ALPN，也可查看 TLS 状态、可读字节数、待发字节数和错误。服务器保留原生握手配置；证书选择器与会话票据查询的调用状态随服务器关停释放。
- 在完整请求回调中调用 `request.retain()`，直接取得 `xhttp.HttpServerRequest`。[请求保留范例](examples/retain_request.xl)在停止服务和引擎后按序读取请求头。引用保留原请求，工作线程仍可能继续写入未完成的正文和尾字段。跨线程读取前要等待请求完成，并同步发布引用。用完后调用 `close()`。
- `connection.server().retain()` 和 `runtime.retain()` 都能在回调里取得独立的 `HttpServer`。持有 `HttpConnectionRef` 的线程可通过 `retainServer()` 取得服务。各自调用 `close()` 释放引用。
- 接收方预先创建 `HttpRequestSlot`，处理器用 `request.retainInto(slot)` 放入一个原生请求引用。接收方用 `slot.take()` 取得 `xhttp.HttpServerRequest`，可以在服务器关闭后查询请求。空槽返回 `null`，已占用的槽保留现有请求。`tools/check_xhttp_server_bench.py --workload request` 在完整请求回调里对照直接保留与创建槽、发布和取出。两组都查询请求头数量并释放引用。
- 关停时先 `drain()` 排空或 `abort()` 中止，再等待 `waitAsync()`，最后释放服务器和引擎。取消其中一个等待只影响该等待。`close()` 释放当前句柄；`retain()` 增加一份独立原生引用。

## 按路径分发请求

[路径参数示例](examples/route_over_loopback.xl) 用 `HttpServerRouter.defaults()` 取得路由数、节点数和字节数上限，再用 `HttpServerRouter.open(config)` 创建路由表。

1. 调用 `router.route("GET", "/colors/{name}", handler)` 注册完整请求处理函数。原生路由表复制方法和路径模板。重复注册或达到限额时抛出错误，已注册的路由保持可用。
2. 调用 `router.freeze()` 后才能用 `router.start(engine, address, config)` 启动明文服务器。冻结后不能再注册路由。服务运行期间持有路由表引用，启动成功后可以关闭应用端的路由表。
3. 在处理函数中用 `params.value("name")` 读取原始路径段。名称区分大小写，缺失返回 `null`。例如 `/colors/a%2Fb?x=1` 对应字节 `b"a%2Fb"`。参数视图只在回调内有效。

原生分发器处理未匹配的路径、方法不匹配和自动 OPTIONS 响应。路由处理函数抛出异常时，若尚未提交响应，服务端返回 500。已提交的响应不能替换，此时连接将中止。

## 为路由表启用 HTTPS

[HTTPS 路由示例](examples/route_https_over_loopback.xl) 保留了同一条颜色路由。冻结路由表后调用 `router.startTls(engine, address, config, context)`，客户端使用 `TlsStream` 验证证书，再发送 HTTP/1.1 请求。需要指定握手或关闭超时时，在 `context` 后传入 `TlsStreamOptions`，时间单位为毫秒。

服务器在启动时保存证书、握手参数和协议列表。证书选择器与会话票据查询回调由每个运行中的服务单独持有，直到服务最终关停。失败启动会释放本次取得的引用，原路由表仍可重试。路由表本身不持有 TLS 配置。

## 分阶段接收上传

[分块上传示例](examples/stream_upload_over_loopback.xl) 用 `router.routeEvents("POST", "/upload/{name}", finish, headers=choose, body=receive)` 注册处理函数。完整请求处理函数 `finish` 必填，其他回调可选。

1. `headers` 在读完请求头时选择策略。默认的 `XHTTP_SERVER_BODY_BUFFER` 会保留正文。`XHTTP_SERVER_BODY_STREAM` 把片段逐次交给 `body`。`XHTTP_SERVER_BODY_DISCARD` 只统计字节数。`XHTTP_SERVER_BODY_REJECT` 拒绝上传，应用可先发送拒绝响应。此时可在 `headers` 内用 `connection.setRequestBodyLimit(n)` 限制本次正文，单位为字节，零表示只接受空正文。
2. `body` 通过 `chunk.size` 读取片段长度。需要保留字节时调用 `chunk.copy()`。返回 `false` 终止请求。暂停时当前片段已被接受，`connection.pauseRequestBody()` 暂停后续片段，`connection.requestBodyPaused` 可查询状态。可在回调内调用 `connection.resumeRequestBody()` 安排恢复，重复恢复安全。暂停期间正文空闲超时仍生效。
3. 完整请求到达时，`finish` 可以读 `request.bodyBytes` 并发送响应。流式和丢弃模式不会额外保存整份正文。回调里的 `connection.server()`、`connection.request()`、路径参数和正文片段都只在本次回调内有效。保存引用不能延长有效期。
4. 可用 `release` 回调回收路由共享的应用状态。注册成功后，路由表最后一次释放时调用一次。注册失败由调用方处理，不触发 `release`。同一路由可以同时处理多个请求，应用应将每次上传的状态分开。

## 按 Host 选择站点

[在线切换站点](examples/switch_virtual_host.xl) 用一个回环监听端口连续访问同一主机。先发布蓝色版本，服务启动后用 `setHost` 换成绿色版本，再移除专属站点，第三次请求落到默认站点。`sites.stats().Hosts` 只统计登记的主机名，是否设置了默认站点可以查 `HasDefault`。

[离线选择站点](examples/select_virtual_host.xl) 演示如何注册、替换和删除主机名。先冻结路由，再用 `sites.setHost(name, router)` 发布。站点表持有独立引用，`setDefault` 用于处理没有专属路由的主机名。调用 `remove` 后，已开始分发的请求仍使用原有路由，后续请求重新查表。

- `lookup(host)` 区分专属站点、默认站点和未找到。传入访问函数后，可读取 `HttpMatchedRouter.count`，需要离开回调后继续用路由时，在回调中调用 `retain()`，在同一线程用完后关闭新句柄。
- [HTTPS 站点](examples/serve_virtual_host_tls.xl) 演示如何启动 HTTPS 并访问路径参数。主机路由依据 HTTP Host 选择。TLS 证书和协议在启动时配置。明文服务使用 `sites.start`。
- [对照测试](bench/mux_workload.xl) 可用 `tools/check_xhttp_server_bench.py --workload mux` 运行。它分别测量统计、仅查找、带访问函数的查找和保留后释放站点表。

## 编写同步中间件

[检查温度单位](examples/check_units_in_middleware.xl) 用同一个路由处理三次请求。遇到未知单位时，中间件直接返回 400。收到 `/room/c` 或 `/room/f` 时，调用一次 `step.proceed()`。下游分别回复 `20 C` 和 `68 F`。

在 `freeze()` 前调用 `router.use(handler, release)`。请求按注册顺序经过中间件，返回时顺序相反。需要下游继续处理时，在当前回调内调用一次 `next.proceed()` 并返回它的结果。若要提前结束，先回复并返回成功。请勿保存 `next` 或跨线程使用。注册成功后，最后一个路由所有者释放时才会调用可选的 `release`。失败时不会调用它。

可直接用 `get`、`post`、`put`、`patch`、`delete` 和 `any` 注册处理函数。它们和 `route` 都让路由表持有闭包。[中间件测试](test/mux_contract.xl) 在请求处理中更换站点，校验执行顺序和旧路由的生存期。[显式分发测试](test/dispatch_contract.xl) 展示如何在完整请求回调中用当前线程的冻结路由调用 `router.dispatch(connection)`，以及用 `respond` 发送自定义响应。通常可以直接启动路由或站点表。

## 观察连接与发送响应

`connection.withLocal` 和 `withRemote` 提供地址族、端口、作用域和 IP 字节。`connection.worker()`、`tcp()` 和 `service.withNetwork` 只提供当前作用域内的观察视图。需要稍后查看连接时，先在调用线程创建 `HttpConnectionSlot.open()`，在请求中调用 `connection.retainInto(slot)`。槽只接受一次移交。稍后通过 `slot.withConnection` 查看状态、端点、统计和错误，最后关闭槽。[保留连接范例](examples/retain_connection.xl)展示网络引擎关闭后的状态和地址查询。

[把连接交给两个观察者](examples/relay_connection.xl)演示回调结束后的交接。用 `held = inbox.retain()` 取得独立的 `HttpConnectionRef`，再调用 `held.retainInto(first)` 和 `held.retainInto(second)`。成功时，每个槽独立持有一份原生引用。重复发布到已经占用的槽会返回 `false`，槽内原有的连接和调用方的引用都不变。已经关闭的引用或槽不可再用。

发送方负责关闭 `held` 和 `inbox`，接收方各自关闭自己的槽。范例先后输出 `first 0`、`second 0`，表示两个观察者都能在服务停止后读到同一监听端点。关闭一个槽只释放其中的引用。调用 `closeConnection()` 或 `abortConnection()` 会影响同一条连接上的所有观察者。

在仓库根目录运行以下命令。编译器旁需安装与当前源码匹配的 XHTTP 和 XHTTP-Server。测试使用回环连接，准备连接和创建槽的时间不计入结果。

```powershell
python tools/check_xhttp_server_bench.py --xl "$sdk/xl.exe" --out "$reports/relay" --workload relay --linkage static --pairs 7 --warm 128
```

| 场景 | 计时范围 | 预期结果 |
| --- | --- | --- |
| `publish` | 从数组读取空槽并发布，整批计时 | 每次返回真 |
| `occupied` | 从数组读取已占用的槽并尝试发布，整批计时 | 每次返回假，保留原引用 |
| `local-publish` | 先取得空槽，逐次计时 | 每次返回真 |
| `local-occupied` | 先取得已占用的槽，逐次计时 | 每次返回假，保留原引用 |

旧版 935 预览包在 Windows x64 上的逐次计时与手写 C 一样没有 XRT 分配。把数组取值纳入计时后，旧版每次操作会多分配一次。新版编译器对类型明确的槽数组调用 `xl6ArrayReadForeignViewV1`，需要配套的运行库。逐次计时包括更多次时钟读取，请在同一场景内对照 C 和 xlang。

[下标读取测试](test/indexed_handoff.xl)在工作线程退出后调用 `held.retainInto(slots[-1])`。读取数组元素会保留槽本身。清空数组后，先前取出的槽仍然可用。两个下标指向同一个槽时，关闭其中一个别名会让另一个别名也失效。发布到不同槽中的连接引用可以独立关闭。

使用新版 SDK 时，可在源码仓库根目录运行以下检查。命令会重新编译静态和动态两种程序并清理临时目录。每个场景运行 7 对进程，检查首次调用和随后 128 轮中的每一次分配及重新分配计数。再次检查同一份记录时省略 `--xl`。

```powershell
python -B tools/check_xhttp_server_relay.py --xl "$sdk/xl.exe" --records "$reports/relay-pairs"
```

[在其他线程读取连接状态](examples/observe_connection.xl)使用 `slot.status()`，一次取得 `HttpConnectionStatus`。先判断 `Present`。未发布时它为假，其他字段没有含义。发布后，`State` 是读取时的协议阶段，`Endpoint` 是从零开始的端点序号，`Secure` 表示是否使用 TLS。已结束的连接仍有 `Present == true`，且 `State == http.XHTTP_CONN_CLOSED`。状态副本可以在槽关闭后继续使用。需要独立控制连接时再调用 `slot.retain()`。

[请求与传输统计](examples/request_transport.xl)发送一条 54 字节的明文请求。引擎退出后，程序依次打印 `requests 1`、`received 54` 和 `wait errors 0`。三个数字分别来自 HTTP 服务、TCP 连接和网络工作线程。

- 请求回调中，使用 `connection.tcpStats()` 取得 TCP 流的累计收发字节、缓冲区和读写状态。HTTPS 的底层计数包含握手和加密数据。长连接复用时，计数也包括此前的请求。
- `connection.workerStats()` 返回当前工作线程的事件、计时器和队列统计，同一线程上的其他连接也会影响计数。这两个统计方法按值返回，结果可在回调结束后读取。
- 需要同时查询地址或写入额度时，先取 `connection.tcp()` 并检查是否为 `null`。底层流只在所属线程上可见且可能已断开，此时直接调用 `tcpStats()` 会抛出异常。流视图可调用 `localAddress()`、`remoteAddress()`、`stats()` 和 `error()`，也可读取 `writeLimit`、`pending` 和 `writable`。TCP 和 TLS 返回的错误视图遵循同一回调期限。
- [连接测试](test/wire_contract.xl)检查视图过期和统计值保存，[HTTPS 测试](test/service_tls_contract.xl)检查直连与路由服务上的两层流状态。[性能对照](bench/transport_workload.xl)比较直接读统计值和先获取视图再读统计值的耗时。

需要独立持有时，可在回调中调用 `connection.retain()`，或在发布完成后调用 `slot.retain()`。空槽会抛错。`HttpConnectionRef.retain()` 会再增加一个独立引用。把同一个引用赋给其他变量只会产生别名。每个独立引用用 `close()` 释放，所有别名同时失效。要主动关闭连接，请调用 `closeConnection()` 或 `abortConnection()`。保留连接不会延长请求参数的有效期。发送回复仍需使用工作线程回调中的连接。

[从应用线程恢复上传](examples/resume_upload.xl)在第一个正文块到达时保留连接、暂停交付，再通知应用线程。应用线程可以查询 `slot.requestBodyPaused`，用 `slot.resumeRequestBody()` 让原工作线程继续交付。暂停期间正文空闲超时仍然生效。空槽上的操作返回 `false`。恢复已关闭的连接会抛出状态错误。

要停止连接，用 `slot.closeConnection()` 排空已受理的响应，或用 `slot.abortConnection()` 丢弃发送队列。最后调用 `slot.close()` 释放自己的引用。仅释放引用不会主动关闭连接。

[中止一条连接](examples/abort_one_connection.xl) 演示 `conn.abort()` 和 `service.abort()` 的作用范围。前者在请求回调中终止当前连接，随后新连接仍能访问服务。后者停止整个服务，关闭引用前等待 `waitAsync()` 完成。正常停机并等待已有请求处理完毕时使用 `drain()`。

[检查连接对端](examples/inspect_peer.xl) 用 `conn.server()` 在辅助函数中取得所属服务，检查服务和连接错误、当前请求状态及监听端口，再用 `remoteAddress()` 复制客户端地址。回环客户端核对服务返回的 `127.0.0.1`。地址来自 TCP 连接，经过反向代理时可能指向代理。

[监听地址范例](examples/listener_address.xl)用 `service.localAddress(index)` 按值取得地址。默认索引为 0。服务控制对象也支持这一方法。连接和保留的连接信息提供 `localAddress()` 和 `remoteAddress()`。返回的 `HttpAddress` 包含地址族、主机字节序的端口、作用域和 16 个地址字节。IPv4 使用前 4 字节，IPv6 使用全部 16 字节。值可以保留到服务关闭后，见 [IPv4 和 IPv6 回环测试](test/address_contract.xl)。

[监听统计范例](examples/listener_stats.xl)启动一个回环端点，先打印 `open 1 1`，再等待服务和引擎退出，打印 `closed 1 0`。第一个数是已关闭的监听器数，第二个数是接受的 TCP 连接数。

- 只看一次时，用 `service.networkStats()` 或请求回调中的 `runtime.networkStats()` 直接取得统计值。计数器分别采样。端点数对应配置的地址，监听器数在端口复用时可能更大。HTTP 请求数量由 `service.stats()` 提供。
- 多次查询时，用 `service.retainNetwork()` 取得独立引用。回调中的 `runtime.retainNetwork()` 也可保留到回调结束后。引用可读 `state`、`endpointCount`、`listenerCount`、`localAddress(index)` 和 `stats()`。另一个调用方需要独立关闭时，使用 `retain()` 再取一份引用。
- 用完调用 `close()` 只归还这一份引用。停止监听仍由 HTTP 服务负责，要等关停完成请使用 `drain()` 和 `waitAsync()`。只在同步回调内读地址和统计时，还可使用 `service.withNetwork`。其参数在回调结束后失效。

[引用与关停测试](test/network_contract.xl)覆盖分配失败重试、非法端点、请求内取引用和引擎退出后读取。[性能对照](bench/network_workload.xl)按同一组字段比较 `snapshot`、`read`、`retain` 和 `borrow` 四种调用。

服务和回调中的服务控制对象都可用 `withLocal(index, visit)` 查询指定监听地址。地址视图只在访问函数内有效，可用 `ip()` 复制地址字节。参见[地址与连接控制测试](test/connection_control_contract.xl)。

[分段响应](examples/send_response_parts.xl) 用三段字节发出一条完整的 HTTP/1 响应。原始响应需要应用自行处理状态行、报头、消息长度和连接关闭语义。建议日常请求直接用 `reply`。以下操作都需要检查返回的网络状态。

- `respondRaw` 复制整段字节。`respondRawRef` 保留非空的不可变字节。`server.respondRawRefs` 接收非空数组，略过空段。前八个非空段的描述符保存在栈上，遇到第九个非空段时才申请堆内存。申请失败或发送被拒时会撤销已保留的全部引用，可以用原数组重试。
- `respondRaw(wire, flags=0)` 复制完整的响应。传入 `NetBytes` 时还可用 `size` 和 `offset` 指定字节范围。[复用网络字节块](examples/send_prepared_response.xl)跳过四字节前缀，连续发送同一条带二进制正文的响应。默认 `size=-1` 表示取到末尾，超出剩余长度时截到末尾。起点越界、长度小于 -1 或选中范围为空都会失败。调用后原对象仍可使用。此路径省去 `toBytes()` 的中间复制，XRT 仍复制一次。
- `respondRawRange(wire, offset, size)` 从不可变字节中选取一条完整报文。`respondRawParts(head, body, offset, size)` 在一次调用中提交完整的响应头和正文区间。[按区间返回 206](examples/send_response_range.xl)演示固定区间的响应头如何与实际正文对应。示例使用从 0 开始的字节偏移，长度必须大于 0。若只发响应头，直接使用 `respondRawRef(head)`。
- 两个区间方法均不复制正文。提交前检查范围，提交失败后可复用原值。成功时发送队列保留原始字节对象直至发送结束或连接关闭。若源对象很大，即使只发送很短的一段，整块存储也会保留。
- `respondRawTake` 仅在成功时移交 `Buffer` 的存储。所有别名同时看到已清空的缓冲区，可再次写入。失败时原字节和容量不变。
- `respondRawBody` 的 `HttpBody` 包含完整报文。`replyBody` 只需要正文，状态码和内容类型另传。`inform` 接收临时的 `HttpReply`，例如先发 103，再发送最终响应。这些对象在创建线程用 `finally` 关闭。Worker 在本次分发返回后处理延迟释放，停止时还会检查剩余的清理工作。

[选择响应存储方式](examples/choose_response_storage.xl) 分别用不可变字节、可移交的 `Buffer` 和 `HttpBody` 返回同一条报文。客户端逐字节核对包含零字节的正文，成功时输出 `ref take body`。移交成功后，范例通过别名在缓冲区中写入 `next`，已排队的报文仍保留原始内容。
- [预加载提示](examples/send_early_hints.xl) 在最终回复之前，用 103 和 `Link` 提示客户端预加载样式表。客户端在同一个缓冲区中验证两份响应的顺序，输出 `103 /app.css` 和 `200 ready`。范例只检查提示，没有下载样式表。
- [连接契约](test/wire_contract.xl) 覆盖作用域失效、重复捕获、保留引用、发送失败回滚和两阶段响应。`connection.respond(reply)` 可提交最终的 `HttpReply`，提交后仍由调用方关闭对象。

## 用 Future 延后提交响应

[队列范例](../../../examples/network/async.xl) 在回调内调用 ReplyQueue.submit。成功后由 XRT 把唯一的响应权交给 Future，不能再同步回复。排队容量为 1 到 4096，单项文本上限 256 KiB，提交失败时由调用方选择过载响应。队列只复制文本，禁止保留借用连接。消费者取出 ReplyJob 后检查 cancelled，调用 reply 或 events 一次，并在 finally 关闭。events 返回独立生产端，使用 sendEvent、finish 和 close。客户端断开和请求超时走 XRT 的取消路径。关闭未提交的任务或队列会取消剩余承诺。关停顺序为停止接入、等待或中止请求、释放路由、关闭队列、关闭引擎。

## 发送服务端事件

[配置事件响应](examples/configure_event_reply.xl)从 `openEventReply(config)` 取得状态码为 200 的 `HttpReply` 和独立的 `HttpBodyStream`。可在 `connection.respond(reply)` 前编辑响应头。返回的两个对象由调用方分别关闭。需要默认队列时调用 `openEventReply()`。

从 `xhttp.HttpBodyStream.defaults()` 开始，按需要调整 `MaxBytes` 和 `MaxChunks`。创建事件流时会保存配置快照。如果单条事件编码后超过字节上限，会抛出限制错误。暂时没有剩余容量时返回 `XHTTP_BODY_STREAM_AGAIN`，等队列释放空间后重试。可参考[配置快照与分块读取](test/event_reply_contract.xl)。

[本机 SSE 范例](examples/send_server_events.xl) 将连接的回复权交给 `ReplyQueue`。主线程从任务取得生产端，发送一条心跳注释和一条带类型、编号、数据及重连间隔的事件。预期输出 `update 17 ready`。使用 `job.events(config)` 可更改队列上限。该方法立即提交响应，需要自定义响应头时可选择前面的 `openEventReply`。[延迟响应测试](test/event_reply_job.xl)验证配置无效时原任务仍可重试。

`sendComment(stream, text)` 写入注释。`sendEvent(stream, text)` 只发送数据。带标志的重载使用 `xhttp.XHTTP_SSE_EVENT_*` 位掩码选择字段，重连间隔以毫秒为单位。队列满时会返回 `xhttp.XHTTP_BODY_STREAM_AGAIN`，待消费端释放空间后重试。结束生产时先 `finish()` 再 `close()`。[离线测试](test/sse_contract.xl) 验证换行、背压和关闭结果。

[性能用例](bench/sse_workload.xl) 通过 `tools/check_xhttp_server_bench.py --workload sse` 在同一独立程序中交替测量手写 C 和 xlang。测量区间只包括发送循环，编码结果在计时后逐块核对。

## 将范围计划转换为响应

[范围响应范例](examples/build_range_reply.xl) 把十个字节中的第 2 至第 4 字节作为 206 响应返回。在 `HttpStaticResponse.build` 的访问函数内调用 `response.reply(body)`。需要发送正文时，传入正文的已知长度必须精确匹配 `response.bodyLength`。对于 HEAD 等无需发送正文的请求，调用 `response.reply()`。成功后可释放原正文，离开访问函数后仍能使用新响应。在创建线程用 `finally` 关闭它。

## 协商响应压缩

[根据请求压缩响应](examples/negotiate_reply.xl) 直接把回调中的请求传给 `HttpReplyCompression.compress`。同一服务依次返回 gzip、原文和 406。允许发送时用 `conn.respond` 提交协商后的响应，再分别关闭它和原始响应。客户端检查 `Vary`、压缩标记和原文。

[压缩范例](examples/compress_reply.xl) 在本地解析客户端的编码偏好并生成 gzip 响应。使用 `HttpReplyCompression.defaults()` 可取得默认配置，默认下限为 1024 字节，优先使用 gzip。将 `EagerLimit` 设为 0 可使用流式变换。输入响应始终由调用方管理。

`HttpReplyCompression.compress` 返回协商状态和可空的独立响应。可传入 `HttpAcceptEncoding`、方法名、响应及配置。也可直接传入回调中的 `HttpRequestView` 或已保留的 `xhttp.HttpServerRequest`、响应及配置，让服务端合并请求中的所有 Accept-Encoding 字段。

| 状态 | 处理方式 |
| --- | --- |
| `XHTTP_REPLY_COMPRESS_APPLIED` | 提交编码后的新响应，之后关闭它。 |
| `XHTTP_REPLY_COMPRESS_IDENTITY` | 提交带有协商字段的未压缩副本，之后关闭它。 |
| `XHTTP_REPLY_COMPRESS_SKIP` | 没有输出对象，可使用原响应。 |
| `XHTTP_REPLY_COMPRESS_NOT_ACCEPTABLE` | 没有输出对象，按应用策略处理，例如回复 406。 |

配置无效或原生调用失败会抛出异常。高频调用可在上述参数末尾再传入一个至少有一字节长度的 `Buffer`，改用 `HttpReplyCompression.encode` 接收可空响应，成功后立刻用 `HttpReplyCompression.status(buffer)` 读取状态。每次成功都会覆盖首字节，不要并发共用同一缓冲区。[分配对照](bench/compress_workload.xl) 可用 `tools/check_xhttp_server_bench.py --workload compress` 运行。

## 从目录根读取静态资源

[读取多段文件正文](examples/read_multipart_file.xl) 只读十个字节中的第 0～1 和第 7～8 字节。一种方式用 `takeMultipart` 直接取得正文，另一种先用 `takeFile` 取得文件源，再由文件源生成正文。两次分别打开文件，因为 `retain()` 共享同一份文件，只能移交一次。正文接管后关闭原引用，再读出两段并比较边界和内容。

[读取范围正文](examples/open_static_file.xl) 创建临时目录和六字节文件，用标准库的 `TaskPool` 和 `FileRoot` 打开资源。调用 `HttpStaticFile.open` 会在当前线程同步打开文件，适合放在请求回调外。打开后即可关闭目录根。读正文和异步关闭文件仍需要任务池，请在释放资源、读者、正文和相关响应后再关闭并等待任务池。可复用的[读取示例](examples/read_file_body.xl) 演示如何处理 `XHTTP_BODY_AGAIN` 和数据片段。

- `info()` 返回同一文件句柄的元数据副本。`representation()` 返回条件请求需要的事实记录、ETag 字节和弱标志。取走文件后仍能查看这些快照。
- `takeBody()` 取完整正文，带偏移与长度的重载只读指定区间。`takeMultipart` 使用 `xhttp.ByteRanges.resolveInto` 写入的范围记录和实际数量。构造失败后可修正参数再试。所有通过 `retain()` 得到的引用共享一次移交机会。
- `takeFile()` 将底层文件移入专用的 `HttpFileSource`，可指定读取粒度或生成多段正文。如果没有继续移交，关闭它也会启动异步文件关闭。请在 `finally` 内关闭各个句柄。
- 已有本地文件且不需要静态资源的响应元数据时，用 `HttpFileSource.open(pool, path)` 直接打开应用指定的文件，或用 `HttpFileSource.open(pool, root, relativePath)` 限制目录。两者在当前线程同步打开普通文件，从同一个句柄读取大小再移交给任务池。网络回调需要异步打开文件时，使用文件 Future 或静态站点。
- `source.takeBody()` 采用整个文件，`source.takeBody(offset, length)` 采用给定区间，第三个配置参数可调整读取粒度。`source.takeMultipart(ranges, count, type, boundary)` 采用多个区间。区间和配置错误可修正后重试。成功后只有正文持有文件，来源的所有别名都不能再次移交。先关闭正文和来源，再等待池退出。
- 已知区间且无需保留来源时，用 `HttpFileSource.openBody(pool, root, path)` 直接生成整文件正文，或再传 `offset, length` 生成单段。多段使用 `HttpFileSource.openMultipart(pool, root, path, ranges, count, type, boundary)`。两者要求 `FileRoot`，在当前线程打开文件，按同一文件的实际大小验证范围。成功后可释放目录和区间数组。构造失败会关闭临时文件，原路径仍可重试。

[直接读取区间](examples/read_root_range.xl)演示在读取正文前关闭目录。[回归测试](test/root_body.xl)覆盖文件末尾、空文件、失败回收和停池。性能对照里的 `body_range` 与 `body_parts` 统计一步创建正文的成本。

[多段读取](examples/adopt_file_body.xl)演示在读取正文前释放目录和来源。[文件来源测试](test/file_source.xl)检查打开、移交、内存分配失败、空文件及停池。[性能对照](bench/source_workload.xl)通过 `tools/check_xhttp_server_bench.py --workload source` 分别测量直接打开和经静态资源转交的准备成本。计时包括打开、生成正文、检查长度和发起关闭，排除读取内容与等待池退出。
- `reply(request, path, plan, ...)` 按实际请求和文件生成响应。可接受回调内的请求视图或已保留的请求。用 `HttpStaticFile.replyDefaults()` 取得默认计划和三个可选文本字段。需要先检查范围、条件请求和错误行为时，可参考[完整测试](test/file_contract.xl)和[关闭与失败重试测试](test/file_failures.xl)。

`tools/check_xhttp_server_bench.py --workload file` 使用同一已打开文件比较长度、元数据、验证器和保留引用的开销。计时区间不包含目录创建和文件读写。

## 异步准备文件正文和响应

[文件就绪后重试](examples/retry_file_body.xl) 使用 `HttpFileBodyFuture.open` 读取完整文件。第一次等待正常结束，但文件尚未生成，任务状态为失败。写入文件后重新提交，取得正文并关闭 Future，再分块读取到文件尾。示例核对包含零字节的完整内容。

[异步读取](examples/read_file_future.xl) 通过 `HttpFileBodyFuture.rangeOf` 准备指定范围，再从 Future 取得独立的正文引用。调用 `open` 可选择完整文件。`HttpFileReplyFuture.open` 和 `rangeOf` 还接受状态码、内容类型，返回的 Future 通过 `result()` 生成可单独修改的响应副本。正文不可重放，即使取得多个引用也只能打开一次。

等待时用 `waitFor` 检查超时，随后检查 `state` 或调用 `raiseCause`。只有成功状态才能读取结果。取消可能和完成竞争，调用 `cancel()` 后应检查实际终态。结果、Future 和读者各自关闭，最后关闭并等待任务池。[测试](test/file_future_contract.xl) 覆盖文件缺失、区间越界、在单工作线程上排队后取消和过早读取结果。

[异步提交文件响应](examples/submit_file_reply.xl) 演示 `connection.respondFuture(pending)`。完整请求的 Worker 可以直接提交 `HttpFileReplyFuture.open`、`rangeOf` 或 `HttpStaticSite.reply` 的结果。提交成功后由连接持有 Future 的独立引用，调用方在 `finally` 中关闭自己的句柄即可。请勿等待文件任务或重复提交最终响应。已关闭的句柄及重复提交会引发异常。文件任务失败时由 XRT 生成 500 响应。此入口接受返回 Reply 的任务，不能传入只返回 Body 的任务。

[只发送文件预览](examples/serve_file_preview.xl) 固定公开文件中的三个字节。`/preview` 使用 `sendFileRange` 直接提交，`/queued` 先用 `HttpFileReplyFuture.rangeOf` 构造任务，再把任务交给连接。两个地址提供的都是独立资源，返回 200。本例不处理客户端的 `Range` 请求。

[文件回环服务](examples/send_file_over_loopback.xl) 演示 `connection.sendFile`。它和 `sendFileRange` 都在当前完整请求的 Worker 上提交响应，返回成功表示已受理。后续不能再次提交最终响应。范围版本仅发送指定字节，不推断 Range 或自动设置 Content-Range。仅传入应用选择的文件路径，按请求选择目录内文件时使用有目录根约束的接口。

[已完成 Future 的对照](bench/future_workload.xl)可用 `tools/check_xhttp_server_bench.py --workload future` 运行，分别计量状态读取、零超时等待、保留再释放正文。磁盘操作在计时前完成。

## 在目录根内提供静态站点

[配置静态站点](examples/static_defaults.xl)从 `HttpStaticServeConfig()` 读取原生默认值。可修改 `prefix`、`flags`、`plan`、`contentType`、`cacheControl`、`boundary` 和有序的 `indexes`。在启动前调用 `config.apply(mount)`。成功后挂载对象独立保存文本和首页列表。随后修改配置对象不会影响已经应用的配置，重新应用失败时保留原配置。传入空首页数组会停用目录首页查找。

需要直接读取默认值时，`HttpStaticMount.defaults()` 依次返回挂载路径、标志、范围策略、可空的媒体类型、缓存策略、分隔符和首页数。用 `HttpStaticMount.defaultIndex(i)` 读取第 i 个首页文件名的字节副本，越界返回 `null`。只使用原生默认值的站点直接调用 `open` 即可。

[回环首页](examples/serve_static_site.xl)用标准库 `FileRoot` 创建 `HttpStaticMount`。挂载对象独立打开根目录，调用者随后可以关闭原目录。默认从 `/` 提供文件，目录请求查找 `index.html`。若需指定前缀、范围策略、内容类型、缓存策略、多范围边界或首页顺序，请在启动前调用 `configure`。[自定义首页](examples/open_site_index.xl)从第二个候选文件读取 3 个字节。配置文本和文件名在调用时复制，传空数组即可关闭首页查找。

调用 `start` 后，挂载对象持有专用任务池。`site()` 返回可交给回调的入口。它提供以下操作。

- `serve(connection)` 在当前完整请求的 Worker 上提交唯一最终响应，成功只表示已受理。
- `reply(request)` 生成异步响应。挂载前缀不匹配或文件不存在时可得到状态码 404 的正常响应。
- `openFile(path)` 按目录内相对文件名直接打开，跳过 URL 映射和首页查找。缺失文件会使 Future 失败。用 `waitFor` 等待终态，调用 `raiseCause` 检查异常。成功后 `result()` 返回独立持有的 `HttpStaticFile`，各别名共享一次性移交状态。

先停止接收请求，关闭读者、正文、文件及 Future，再关闭站点入口和挂载对象。`tryStop()` 第一次调用即拒绝新提交，任务或文件引用仍在使用时返回 false，可在释放后重试。`close()` 通过运行时安全点处理未完成的释放。站点入口不会延长挂载对象的生命周期。

[配置测试](test/site_contract.xl)和[停池测试](test/site_lifetime.xl)覆盖配置快照、别名和迟到提交。[性能对照](bench/mount_workload.xl)用 `tools/check_xhttp_server_bench.py --workload mount` 比较已完成的打开任务，计时不含文件读取。

### 复用应用任务池

[共享任务池](examples/share_static_pool.xl)在同一个 `TaskPool` 上同时打开文件、按请求生成范围响应。用 `HttpStaticMount.open(directory)` 保留独立目录根，应用配置后，可直接调用 `mount.openFile(pool, path)` 和 `mount.reply(pool, request)`。这两个入口在挂载对象的所属线程上使用，无需调用 `start`。两者分别返回 `HttpStaticFileFuture` 和 `HttpFileReplyFuture`。提交完成时 XRT 已复制路径或保留请求及配置，后续重新配置不会改变先前的响应。

只查询文件长度时可在成功的 `HttpStaticFileFuture` 上调用 `resultSize()`。需要响应状态码时调用 `HttpFileReplyFuture.resultStatus()`，包括正常生成的 404。两者按值返回，不增加文件引用，也不复制响应或正文。任务尚未完成、失败、取消或句柄已关闭时会抛出异常。仍可调用 `result()` 取得独立文件或响应。

- `tryDrain()` 回收已结束任务的保护引用，仍有未完成任务时返回 false。调用者持有的 Future 和结果仍然有效。取消请求也要等到任务进入终态。
- `drain()` 等待所有已提交的外部任务并释放保护引用。任务本身的错误由对应的 Future 报告。请在能等待的调用线程使用，避免占用执行这些任务的 Worker。
- 在 `finally` 中关闭自己持有的文件、响应、正文和 Future，调用 `mount.drain()` 后再关闭挂载对象，最后关闭并等待应用任务池。未回收的成功任务仍能持有异步文件，会阻止池退出。长时间运行的应用也可以在每批任务完成时调用 `tryDrain()`。
- `tryStop()` 立即拒绝新任务，未完成时可以稍后重试。挂载对象不会关闭应用任务池。调用 `start` 切换到专用池前，先等外部任务全部结束。启用专用池后，通过 `site()` 提交。

[队列测试](test/shared_static_pool.xl)覆盖满队列、取消、配置快照、提前关闭句柄及任务池复用。用 `tools/check_xhttp_server_bench.py --workload pooled` 比较同一程序内的 xlang 和手写 C。计时包含提交、等待、读取并释放结果，不含启动池、创建目录及解析请求。

### 网络回调共用应用任务池

[静态首页服务](examples/serve_shared_site.xl)演示两个网络 Worker 如何把文件工作提交给已有的应用任务池。

1. 在所属线程创建挂载对象，设置目录和响应策略，调用 `mount.startShared()` 冻结配置。这个模式不会创建或接管任务池。挂载对象仍由创建线程管理。
2. 在启动服务前取得 `site = mount.site()`。回调捕获站点入口和已启动的 `TaskPool`，调用 `site.serve(pool, connection)` 提交完整请求的最终响应。需要自己提交时使用 `site.reply(pool, request)` 返回的 Future。还可以用 `site.openFile(pool, path)` 打开目录中的文件。三者均只在提交时借用池。不能混用专用池重载，也不能再经挂载对象直接提交。
3. 主线程可定期调用 `mount.tryDrain()` 回收终态任务。`tryStop()` 关闭入口，尚有提交或未完成任务时返回 false。先等待网络服务停止，关闭自己持有的 Future、正文和文件，再执行 `mount.drain()` 和 `mount.close()`。最后由应用负责关闭并等待任务池。阻塞排空要求已停止提交，请勿在 Worker 内等待同一个池。

[排队与停服测试](test/shared_site.xl)在应用任务池暂停执行时并发提交 24 个请求，检查 200、206、404、取消和停止后的拒绝。`--workload pooled` 的 `site_size` 和 `site_status` 分别测量通过站点入口提交文件与响应任务、等待、取值及关闭的成本。

## 切换到自定义协议

[明文回显](examples/upgrade_echo.xl)先返回 101，再通过同一条 TCP 连接收发数据。[TLS 回显](examples/upgrade_echo_tls.xl)使用公开教学证书和结构化响应。两个程序都只访问本机回环。

[中止未知命令](examples/abort_unknown_command.xl)在完整请求回调中创建一个临时路由，用 `routes.dispatch(connection)` 把 `GET /command` 交给升级处理函数。普通路由服务可以直接用 `routes.start`，无需为每个请求建表。客户端等到 101 响应头结束再发送 `?`。这个单字节协议只接受 `Q`，其他命令触发 `event.abort()`。升级后不再返回 HTTP 错误页。客户端等到连接关闭，程序输出 `101 aborted`。

`HttpTunnelEvent.send(buffer, size=-1, offset=0)` 可以直接发送接收缓冲区里的有效字节。偏移按字节计算，长度为 -1 时发送剩余部分，正数超过末尾时截到末尾。返回值包括状态和实际接收的字节数。TLS 可能只接受部分数据，重试时按已发送数量向后移动偏移。缓冲区只在调用期间借用，TCP 仍会复制数据，TLS 仍会编码记录。

正式协议需要先验证请求方法、目标和双方可接受的协议名称。

完整请求的回调中可以选择一种提交方式。成功返回 `XNET_RESULT_OK` 只表示已受理，不能再提交第二个最终响应。

| 方法 | 响应输入 |
| --- | --- |
| `connection.upgrade(reply, events)` | 冻结已有的 `xhttp.HttpReply`，调用者仍负责关闭原响应。 |
| `connection.upgradeRaw(bytes, events)` | 复制完整响应字节，包括状态行和头部终止符。 |
| `connection.upgradeBody(body, events)` | 从已知长度的非空 `xhttp.HttpBody` 创建并移交完整的隧道响应计划。正文要包含完整的线上响应。 |

同步拒绝时不会调用处理函数。成功接管后的事件都在原 Worker 上执行，`HttpTunnelEvent` 仅在本次回调内有效。需要跨回调的协议状态可放在处理函数捕获的对象中。

- `HTTP_TUNNEL_OPEN` 表示已接管 TCP 或 TLS。检查 `tls`、`buffered` 和当前 `available`，立即读取已有数据。握手后已缓存的数据可能早于第一个 READ 事件。
- `HTTP_TUNNEL_READ` 时用 `readInto` 读取到已调整长度的 `Buffer`。只使用本次返回的有效字节。一次读取可以少于一条消息，也可以跨越多条消息。
- `send` 返回状态和已写字节数。范例只发送 5 个字节。大数据发送应保存未写部分，遇到短写或 `XNET_RESULT_AGAIN` 时等待 `HTTP_TUNNEL_WRITABLE` 再继续。TCP 支持高水位通知，TCP 和 TLS 均支持 DRAIN。
- 对端结束发送时会收到 END。调用 `close` 请求排空关闭，`abort` 立即中止当前传输。CLOSE 表示连接已关闭，FAILED 表示交接失败，均可通过 `result` 和 `raiseCause` 查询原因。
- HTTP 服务的等待范围只到完成交接。应用需另行等待升级连接的 CLOSE 事件，最后再停止网络引擎。

[TCP 测试](test/upgrade_contract.xl)覆盖普通请求拒绝升级、预读数据、重复中止和关闭通知。[TLS 测试](test/upgrade_tls_contract.xl)在 HTTP 服务排空后继续收发。用 `tools/check_xhttp_server_bench.py --workload tunnel` 比较已升级空闲 TCP 连接的可读字节查询和空读取，计时不包含握手与协议切换。

用 `tools/check_xhttp_server_bench.py --workload retained` 测量连接关闭后的暂停状态查询、服务排空后的监听地址访问、保留连接的状态查询和每次重新保留再释放引用的成本。建立连接、传输和排空都在计时区间外。

## 检查语言入口到原生调用的路径

运行 `python tools/check_xhttp_surface.py --package lib/bindings/xhttp-server --sdk <匹配的头文件目录> --out paths.json`。工具依据 `tools/check_xhttp_server_surface.py` 的清单，按上游函数名统计 141 个入口。

| 状态 | 数量 | 检查内容 |
| --- | ---: | --- |
| `mapped` | 115 | 已映射的语言入口可以到达对应原生函数。 |
| `limited` | 15 | 支持部分调用方式，具体限制见清单。 |
| `internal` | 3 | 绑定在内部完成初始化。 |
| `equivalent` | 8 | 路由快捷方法和中间件通过带释放通知的入口注册，保留 xlang 闭包。 |

`paths` 记录前三类的调用路径。例如，`HttpRouteTable.tryVisitBytes` 通过内部索引调用 `HttpRouter.tryVisitBytes`。`equivalent` 记录注册时实际使用的替代路径。

`related` 单列后续操作。例如，`HttpConnection.request` 取得请求，`HttpRequestView.retain` 为已有请求增加引用。两条路径分别检查，保留引用不计作再次取得请求。运行行为见[路由分发](test/dispatch_contract.xl)和[中间件生命周期](test/mux_contract.xl)测试。
