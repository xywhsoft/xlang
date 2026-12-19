# 用 xlang 写网络服务

先在 Windows SDK 目录打开终端。每个工程的正常入口可供浏览器或另一个终端连接，检查入口使用随机回环端口，完成断言后自动关闭。教学服务只绑定本机。源码仓库维护者先在仓库根目录运行 `python tools/network_sdk.py --check`，随后进入 `release/win_x64`。工具给示例工程安装私有依赖并记录摘要，保留旧项目使用的全局库。可用 `--out` 指定全新目录。

## N01–N05 传输

```powershell
./xl.exe run examples/network/transport.xl
./xl.exe run examples/network/transport.xl -- serve tcp 8081
```

第一条打印 `N01 N02 N03 N04 N05 OK`。第二条持续接收客户端，Ctrl+C 停止。将 tcp 替换成下列模式练习。自动检查中的客户端可作为独立客户端代码的起点。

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

## N05–N08、H06、H08 与任务清单

* N05 在 transport.xl 的 broadcast 中，两个 TCP 客户端共享一条广播。修改接收顺序，观察每个流独立收取的内容。
* N06–N08 运行 `./xl.exe run examples/network/async.xlp`。有意占满一个队列槽，再访问慢接口得到 503，健康检查仍能及时返回。同一连接连续发送慢请求与健康检查，响应按请求顺序送达。客户端断开或超时收到 504 后，迟到的提交都会被拒绝。最后一次测试在请求处理过程中开始排空，收到完整回复后才等待引擎退出。
* H08 同一工程通过真实 HTTP/1.1 连接接收两个 SSE 事件。第一个事件读取成功后才生产第二个。预期输出 N06 N07 N08 H08 OK。
* H06 运行 `./xl.exe run examples/network/tasks.xlp`，另开终端执行 `curl.exe -i -H "Range: bytes=2-4" http://127.0.0.1:8082/download`。应返回 206 和 234。练习请求超出文件长度的区间。
* W04–W05 任务服务使用当前工作目录的 tasks.sqlite。测试入口 `./xl.exe run examples/network/tasks.xlp -- check` 使用独立内存库，成功打印 H06 W04 W05 OK。交互模式按 Ctrl+C 请求退出。

在 PowerShell 中填入本次启动打印的临时 key，按以下顺序操作。登录返回一个配套的请求令牌。应用只保留一个本机操作员会话，再次登录会撤销旧会话。

```powershell
$base = "http://127.0.0.1:8082"
$login = Invoke-RestMethod "$base/login" -Method Post -Body @{key=$key} -SessionVariable browser
$headers = @{"X-CSRF-Token"=$login.csrf}
Invoke-RestMethod "$base/tasks" -Method Post -WebSession $browser -Headers $headers -Body @{title="learn xlang"}
Invoke-RestMethod "$base/tasks" -WebSession $browser
Invoke-RestMethod "$base/logout" -Method Post -WebSession $browser -Headers $headers
```

以上是本机教学配置。接口使用明文回环 HTTP，登录口令显示在本机终端，请勿直接对公网开放。

## W06 两个虚拟主机

打开 xs.xlp 或运行 `./xl.exe run examples/network/xs.xlp`，按回车停止。HTTP 监听 8080，教学 HTTPS 监听 8443。同一 HTTP 端口下，访问 localhost 返回 home，指定 Host 为 api.localhost 返回 JSON，未知主机返回 421。使用 `curl.exe -H "Host: api.localhost" http://127.0.0.1:8080/` 试验。追加 `-- settings.json` 读取自定义配置，例如 `{"port":8090,"workers":2,"timeout":5000}`。追加 `-- check` 验证配置拒绝、HTTP、TLS、TCP 和 UDP，预期 W06 OK。

## W08 一个可安装的 xadmin 博客

打开 blog.xlp 或运行 `./xl.exe run examples/network/blog.xlp`，访问 http://127.0.0.1:8083/admin ，按 Ctrl+C 请求停止。首次启动在当前工作目录创建 xadmin-blog.sqlite，仅显示一次 admin、author 两把随机密钥，请私下保存。操作员登录会替换当前会话。作者可编辑自己的草稿，管理员可以管理全部文章、发布、下架和查看审计日志。编辑已发布内容会转回草稿。公开页面为 /，公开数据为 /api/articles。追加 `-- serve 8093` 可换端口。

在“管理协作者”中输入新账号名并选择作者或只读审阅者。新账号的密钥只在创建成功时返回一次。停用协作者会禁止再次登录。此范例共用一份后台文章列表，所有登录者可以审阅草稿及附件，作者只能修改自己的草稿。每篇草稿可上传一个 1 至 32768 字节的附件，替换后以新文件为准。附件存入 SQLite，发布后公众才可下载，文章下架后公开链接返回 404。

使用 `./xl.exe run examples/network/blog.xlp -- check` 在独立临时目录完成安装、第一版教学库升级、登录、创建与停用账号、权限拒绝、草稿、附件、发布、转义、下架、日志、注销和重开数据库检查。升级保留原有两个角色的密钥摘要。旧文章没有署名，统一归到原有 author 账号。预期 W08 OK。这个样例使用新建的教学库，与 C 版 xadmin 现有数据库、插件及账号相互独立。不要导入真实站点数据。

## W07 可信动态模块与失败回退

在 SDK 目录运行以下命令。只选用自己维护的本地代码，动态模块与服务进程共享权限。示例使用本机 TCC 及嵌入式编译器。

```powershell
./xl.exe run examples/network/reload.xlp -- check
./xl.exe run examples/network/reload.xlp -- watch examples/network/increment.xl
```

第一条命令验证初始化失败、编译失败、导出缺失、HTTP keep-alive 和 WebSocket 跨版本通信，最终打印 W07 OK。第二条命令启动 8084 端口并观察指定文件。另开终端运行 `curl.exe http://127.0.0.1:8084/answer`。在自己的副本中修改 increment.xl 的加数并保存，使用新的 curl 进程查看结果。故意将初始化返回值改成 0，观察更新被拒绝。浏览器可能复用旧连接，已有连接继续使用建立时的版本。按 Ctrl+C 请求停止。

省略 watch 和文件名可在交互控制台输入 .xl 或 .c 文件路径，空行退出。ABI 1 要求导出 int xs_init(int) 和 int xs_handle(int)，前者接受 1 时返回 1，后者执行短小的同步计算。不要向这个入口提交远程或来历不明的源文件。
