# xlang Web 应用框架与网络服务范例建设提案

## 五批实现与运行入口

[网络服务实战](../examples/network/README.md)收录 N01–N08、H01–H08、W01–W08 共 24 个主题。仓库根目录运行 `python tools/network_sdk.py --check` 可将示例和锁定依赖安装到本机 SDK 并执行回环验证。安装保留原有全局扩展包，依赖放在示例目录内。请在 SDK 中打开带有锁文件的工程。

| 批次 | 现在可以运行的工程 | 实现位置 |
| --- | --- | --- |
| 1 | [TCP、UDP、TLS](../examples/network/transport.xl) 和 [原生 HTTP、HTTPS、上传与 WS](../examples/network/http.xl) | [SDK 安装与验证](../tools/network_sdk.py) |
| 2 | [xweb 应用](../examples/network/web.xl) | [xweb](../lib/bindings/xweb/README.md) |
| 3 | [异步、排空与 SSE](../examples/network/async.xl) 及 [任务清单](../examples/network/tasks.xl) | [响应队列](../lib/bindings/xhttp-server/native/deferred.c) |
| 4 | [虚拟主机](../examples/network/xs.xl) 和 [博客](../examples/network/blog.xl) | [静态宿主](../lib/bindings/xs/README.md) 和 [后台](../examples/network/admin.xl) |
| 5 | [切换与回退](../examples/network/reload.xl)、博客协作与附件 | [动态模块](../lib/bindings/xs.reload/README.md)、[账号](../examples/network/accounts.xl)、[附件](../examples/network/attachments.xl) |

当前宿主使用本机回环地址与单一教学 TLS 身份。重载模块使用可信本机 TCC 和示例标量 ABI。博客采用独立 SQLite 教学库和单活动会话。现有 C 站点、数据、插件、调度及生产配置迁移需要独立验收。以下保留最初的设计、接口草图与实施顺序，实际调用方式以对应范例为准。

[xs 2.0 设计](xs2生产级重构设计.md)保留原有范围。下文结合 C 版 xs3、xadmin 迁移开发线和当前 xlang 绑定，提出新的分工。

## 1. 用户可以从三个入口开始

| 我要做什么 | 从哪里开始 | 最终拿到什么 |
| --- | --- | --- |
| 写一个 API、网站或嵌入工具的本地服务 | 在普通 .xlp 工程导入 `xweb` | 可直接运行和编译的应用，自行决定端口、配置和部署方式 |
| 同机管理多个站点、TCP/UDP 服务和可重载模块 | 用 `xs` 宿主装配服务，或在自己的程序里调用其宿主库 | 一个配置入口，多协议和多站点共享生命周期管理 |
| 做带后台的网站 | 从 `xadmin` 完整工程起步，按需启用会员、内容和插件 | 能安装、登录、分配权限、管理内容和独立升级的网站 |

建议首先交付 `xweb`。一个写 API 的开发者只需认识请求、响应和路由。想深入理解网络的开发者可以从 `NetEngine` 或协议库直接开始。两条路线在范例里用相同请求和输出相互对照。

### 分层与依赖

```text
网站 / 博客 / 业务系统
    ├─ xadmin 可选模块及页面 ──→ xweb
    └─ 自己的路由和业务代码 ──→ xweb

xweb 应用定义 ──→ 独立入口 或 xs.web 适配器
独立入口       ──→ xhttp-server / xws-server
xs.web 适配器  ──→ xs 宿主 + 同一 HTTP 路由与响应实现
xs 其他服务    ──→ TCP / UDP / TLS / 其他协议绑定
所有网络路径   ──→ xlang 网络运行时与 XRT
```

两个入口共享一份应用注册函数、路由定义、处理器和测试。独立入口创建并关闭引擎和监听器。托管入口由 xs 管理引擎与监听器，应用只登记路由和生命周期钩子。每个端口只有一个监听器所有者。普通服务无须安装后台，TCP 服务无须依赖 Web 框架。

| 交付物 | 应负责 | 边界 |
| --- | --- | --- |
| XRT、标准库、协议绑定 | I/O、TLS、HTTP 编解码、路由匹配、流控、WebSocket、资源生命周期 | 协议问题在对应层修复，保留底层 API |
| `xweb` 官方扩展包 | 请求上下文、路由组、中间件、参数校验、响应、错误处理、测试客户端 | 复用原生匹配器，用户可以取得回调期的底层视图 |
| `xs` 宿主库及可执行工程 | 配置校验、服务装配、虚拟主机、证书选择、资源上限、重载、排空、停机 | 允许直接托管协议处理器，路由和会话策略由应用决定 |
| `xadmin` 应用工程及可选模块 | 安装、后台账号、权限、菜单、审计、会员、附件、CMS、计划任务和插件 | 通用会话机制可以复用，后台与会员的登录策略、数据库和页面由应用维护 |

建议框架和应用逻辑主要用 xlang 编写。已有原生能力通过绑定复用。只有网络库确实缺少的通用能力才下沉到 XRT。先维持一个易安装的 `xweb` 包，等第二个应用也需要独立使用某个组件时再拆包。

## 2. 第一个可交付功能

先实现一个能用浏览器访问、能被自动测试、能编译成独立程序的服务。下面是期望的接口草图，暂不能直接运行。

```xl
import xweb

func routes(xweb.App app)
    app.get("/hello/{name}", func(xweb.Context ctx)
        ctx.text("你好，" + ctx.param("name"))
    end)
end

auto app = xweb.App()
routes(app)
app.listen("127.0.0.1", 8080)
```

把同一个 `routes` 放进独立模块后，测试入口和托管入口都调用它。先做同步短请求，支持文本、JSON、状态码、请求头、查询参数和有上限的正文。首个示例只依赖 `xweb` 及其传递依赖。

### 从现有实现继续

- [路由示例](../lib/bindings/xhttp-server/examples/route_over_loopback.xl)已经用 `HttpServerRouter.route`、`freeze`、`start` 完成了真实请求。让框架把路由组展开并注册到这张表。冲突在启动前报出两处定义，保留底层的 404、405、Allow、HEAD 和 OPTIONS 行为并做对照测试。
- 参数同时提供原始字节与明确的文本解码接口。先按原始路径划分段，再解码参数一次。测试中文、空值、重复查询键、非法转义和 `a%2Fb`。表单、Cookie、multipart 和静态文件范围处理使用已有协议能力。
- 中间件按注册顺序进入，按相反顺序退出，允许提前返回。错误处理和请求日志覆盖提前返回、异常和正常响应。每个请求只能提交一次最终响应。未提交时的异常统一转换为 500，已提交后按协议终止，禁止追加第二个响应。
- [分段上传](../lib/bindings/xhttp-server/examples/stream_upload_over_loopback.xl)用 `routeEvents` 在读正文前决定拒绝、缓冲或流式处理。每个请求独立保存上传状态，覆盖取消、超限和清理。[房间示例](../lib/bindings/xws-server/examples/route_by_room.xl)说明 HTTP 与 WebSocket 可共用路由表。

### 数据库之前必须验证的异步响应

当前 [HttpConnection](../lib/bindings/xhttp-server/src/server.xl) 采用回调期借用。复制请求数据只延长数据的寿命，响应仍需要独立的提交权限。建议先核对上游 `xhttp-server` 的 Reply、Future 和文件响应接口，补齐 xlang 绑定。

1. 回调内提取业务所需数据，取得可独立持有、只能完成一次的响应对象。禁止把借用的连接、参数或正文片段交给后台任务。
2. 用有界任务队列处理阻塞数据库和磁盘工作。队列满时及时返回过载结果。经协议库允许的线程或调度入口提交，保留同一连接上的响应顺序。
3. 用慢查询、客户端断开、超时、重复提交、停机和同连接连续请求做回归。确认慢请求期间其他连接的健康检查可完成，取消后没有遗留任务或重复释放。
4. 在以上用例通过后再提供异步处理器、SQLite CRUD、SSE 和大文件下载。上传的分块接收与响应的异步提交分开验收。

## 3. xs 和 xadmin 如何进入 xlang

### xs 保留部署工具的定位

C 版 `xserver/README.md` 和 `src/sdk/xsbase.h` 把协议回调、宿主配置和代际生命周期分开。建议 xlang 版保留这三个特征。业务层使用有类型的 HTTP、流连接和数据报处理器。旧 xs 2.0 方案中的统一 handler frame 仅在确有 C 互操作需求时用作版本化适配边界。C 版现有 `XS_HttpReq` 和提案中的 frame 不是同一 ABI，兼容性须单独验证。

**第一步可以直接部署。** 把独立编译的 xlang 应用绑定到本地端口，现有 C 版 xs3 通过独立站点或路径反代。这样能够先验证真实网站的请求、上传、长连接和停止行为。开发机直接运行应用，无需先部署 xs。迁移期间按站点切回旧服务，避免两个实现并发写同一份业务数据。

**第二步让 xlang 自己装配服务。** 提供普通 `.xlp` 宿主工程与可复用库。先实现 HTTP、HTTPS、虚拟主机、TCP、UDP、配置检查、就绪通知和优雅停止。保留常用配置含义，列出兼容字段和明确拒绝的选项。WebSocket 先走已验证的 HTTP 路由升级。独立 WS、XRUDP、MQTT、代理、守卫和打包部署按使用需求逐项验收。

**第三步增加可选的动态宿主。** 先验证[编译包注入](compiled-host-packages.md)能否让可信模块复用宿主已加载的同版绑定和回调。对单个监听端点验证候选版本编译、初始化、一次切换、新连接进入新版本、旧 keep-alive 和 WS 继续使用旧版本。所有在途响应、任务和连接释放后才能回收旧版本。候选失败时原服务保持可用。启动定时任务等外部副作用放在发布之后，旧代停止领取新任务。

当前[跨平台构建](clang-targets.md)明确限制 Clang AOT 中的嵌入式编译器。首版将静态应用、带运行时编译的宿主分别构建和验收。独立程序可以用进程重启或代理切换升级。不能把进程替换标成进程内热重载。

### xadmin 同时交付可运行工程和可复用模块

`x-admin/README.md` 将根目录标为新版迁移开发线，`dev/v1` 是旧版基线。先以开发线的功能、页面和测试为参考，线上兼容另做核对。当前 `modules/protocol.h` 包含安装、路由、请求锁与异步交接，`main.c` 管理初始化和逆序停机。迁移按用户能完成的业务流程推进。

| 顺序 | 完成的流程 | 可复用部分与验收 |
| --- | --- | --- |
| A | 全新安装 → 建立管理员 → 登录 → 权限菜单 → 退出 | 临时数据库、版本迁移、会话失效、越权拒绝、审计记录，重启后可继续使用 |
| B | 新建草稿 → 编辑 → 发布 → 公开阅读 → 下架 | 同一文章模块提供 HTML 和 JSON，公开端不能读取草稿。先做单作者博客 |
| C | 增加作者 → 分配角色 → 上传附件 → 查看操作记录 | 将后台账号、前台会员和资源权限分开，检查不同角色对同一数据的访问 |
| D | 启用内容模型、计划任务和插件 → 升级 → 停用 | 复用页面和数据前先对照路由、字段、时间单位和迁移脚本。验证任务只执行一次、插件卸载前释放引用 |

建议抽出 `xweb` 能通用的模板、表单、Cookie、会话存储接口和错误处理。管理员登录期限、会员身份、菜单、审计字段和内容模型留在 xadmin。按请求保存用户与事务，避免把 C 版的全局请求锁照搬进新框架。第二个后台用同一套模块搭建，验证换业务时不用复制整个站点。

## 4. 网络服务范例与框架同步交付

让读者按任务找例子。建议新增 `examples/network/` 作为网络服务总入口，复用 [learn](../examples/learn/README.md) 和绑定里的已验证片段，面向用户的工程随 SDK 一起交付。下面是首批 24 个教学主题，已有案例优先改编或直接引用。每一行可以由多个独立小程序或一个递进工程承担。

| 路线 | 编号 | 四个主题 | 读者完成后能做什么 |
| --- | --- | --- | --- |
| 网络原理与服务 | N01–N04 | TCP 回显、长度前缀分帧、UDP 请求应答、TLS 客户端与服务端 | 自己写一对客户端与服务端，处理半包、粘包和超时 |
| 网络原理与服务 | N05–N08 | 多连接广播、慢客户端与背压、异步取消、优雅停机 | 写一个能长期运行、能退出并释放端口的服务 |
| HTTP 与实时通信 | H01–H04 | 最小 HTTP 服务、路径与方法路由、HTTPS 路由、表单与 JSON | 用浏览器或命令行访问真实服务，观察 404 和 405 |
| HTTP 与实时通信 | H05–H08 | 流式上传、静态文件与 Range、WebSocket 房间、SSE 进度推送 | 上传后下载文件，观察消息、断线和取消 |
| Web 应用与部署 | W01–W04 | xweb 第一个网站、中间件日志、模板页面、SQLite 任务清单 API | 对照原生路由版和 xweb 版，做出有存储的应用 |
| Web 应用与部署 | W05–W08 | 登录与权限、xs 多站点、更新失败回退、xadmin 博客 | 发布文章并验证公开页，练习部署与升级 |

第二批从真实使用场景继续扩展。HTTP 客户端覆盖连接复用、重试、流式下载和取消。其他协议优先做 MQTT 发布订阅、RPC 请求与通知、XRUDP 消息、XTP 流。涉及外部服务的例子同时提供本地测试对端和可选的真实服务步骤。

### 一份服务代码，两种运行入口

| 文件 | 作用 |
| --- | --- |
| `service.xl` | 注册服务、读取实际监听端口、停止和等待退出，两个入口共同调用 |
| `main.xl` 或 `app.xlp` | 面向人，默认只监听本机，打印访问地址和停止方式，允许覆盖端口 |
| `check.xl` | 面向自动验收，使用系统分配端口，等待就绪，发请求并断言，限时结束 |
| `client.xl` | TCP、UDP、WS 等需要对端的主题提供独立客户端 |
| `README.md` | 写明依赖、IDE 操作、启动命令、访问方法、预期输出、常见错误、练习和下一课 |

例如 H02 和 W01 都提供 `GET /colors/blue`，都返回 `200 blue`，使用同一份外部行为测试。H02 展示引擎、路由表、连接与排空。W01 只展示业务处理器。用户可以随时追到框架内部究竟省去了哪些工作。

开发机允许用源码绑定定位问题。发布验收从干净 SDK 开始，清除开发路径影响，按说明恢复锁定依赖，确认 IDE、命令行和测试使用同一套包。无需仓库源码、全局环境变量、固定测试端口或公众网络。Windows、Linux 分别记录检查、链接和实际运行结果，缺少执行环境时明确标注。涉及 HTTPS 的范例使用仅供本地教学的证书。

## 5. 起点与交付顺序

### 本地验证记录

本次用 Windows x64 的 xlang 0.8.0，在仓库根目录运行以下 8 个既有范例，均以 0 退出。表内文件相对于对应目录。这里只验证回环行为，未做 Linux、外部服务、并发压力或长期稳定性测试。

| 目录 | 程序 | 输出，按行排列 |
| --- | --- | --- |
| [标准库网络](../examples/learn/stdlib/09-network/) | `02_loopback_tcp.xl`、`03_loopback_udp.xl` | 各输出 `tea` |
| [标准库 HTTP](../examples/learn/stdlib/10-http/) | `04_loopback_exchange.xl` | `/tea`、`200`、`ready` |
| [标准库 WebSocket](../examples/learn/stdlib/11-websocket/) | `05_loopback_echo.xl` | `101`、`tea` |
| [标准库 TLS](../examples/learn/stdlib/21-tls/) | `04_exchange_over_verified_loopback.xl` | `ready`、`tea` |
| [HTTP 服务端](../lib/bindings/xhttp-server/examples/) | `route_over_loopback.xl`、`stream_upload_over_loopback.xl` | 分别输出 `200 blue` 和 `200 streamed` |
| [WebSocket 服务端](../lib/bindings/xws-server/examples/) | `route_by_room.xl` | `403 101 ready` |

前五个直接运行。后三个使用源码绑定，复查命令如下。

```powershell
$xl = ".\release\win_x64\xl.exe"
& $xl run lib/bindings/xhttp-server/examples/route_over_loopback.xl --extlibs lib/bindings
& $xl run lib/bindings/xhttp-server/examples/stream_upload_over_loopback.xl --extlibs lib/bindings
& $xl run lib/bindings/xws-server/examples/route_by_room.xl --extlibs lib/bindings
```

本机默认 SDK 对上述 HTTP 路由例执行 `xl check` 时缺少导出符号，对房间例执行检查时找不到 `xws-server`。两者指定源码绑定后均通过。首批需要统一 `xhttp`、`xhttp-server`、`xws`、`xws-server` 的版本、原生依赖和安装来源。确认旧工程选择旧接口时仍可复现原构建，避免只替换单个目录。

### 建议排期

| 批次 | 工程成果 | 同批范例与验收 |
| --- | --- | --- |
| 1 | 配套服务端包和网络总入口，开发者可以直接运行常驻服务 | N01–N04、H01–H03、H05、H07。先把 H02 做成完整样板，验证两种入口和独立 SDK |
| 2 | xweb 同步接口、模板、错误处理、中间件和测试工具。同步验证响应句柄的可行性 | H04、W01–W03。同一个客户端验证底层与高层结果 |
| 3 | 异步响应、并发控制、文件、SSE、SQLite 及会话 | N05–N08、H06、H08、W04–W05。交付带登录的任务清单，验证断开和资源回收 |
| 4 | xs 静态装配与 xadmin 最小博客。保留现有 C 版 xs 反代部署路径 | W06、W08。两个站点并存，后台发布后公开页能读取同一篇文章 |
| 5 | 动态模块、版本切换与失败回退，随后迁移更多后台模块 | W07。故意让新版本初始化失败，旧服务仍能响应。成功切换后旧连接自然结束 |

首个里程碑以“第一次使用 xlang 的人，从 SDK 打开一个工程，启动服务，浏览器收到响应，改动处理器，再用自动测试确认改动”为准。后续用同一条路径验收框架、宿主和后台，每次新增能力都配有可复现的用户范例。
