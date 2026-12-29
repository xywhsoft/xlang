# 用 xlang 练习网络服务

从[网络课程](../network/README.md)学会收发消息后，可以按下表选一个完整应用。所有示例只监听本机回环地址。读代码时，先找到请求在哪一层变成业务数据，再看数据什么时候能算提交成功。

| 想练习的能力 | 可运行项目 | 建议先读 | 动手实验 |
| --- | --- | --- | --- |
| SSE 实时推送与重连 | [候铃](callboard/README.md) · 8101 | [订阅和广播](callboard/main.xl)、[事件记录](callboard/counter.xl)、[EventSource](callboard/web.xl) | 开两个窗口，断开一个订阅再用 Last-Event-ID 接续 |
| HTTP 分段上传和范围下载 | [泊箱](parcel/README.md) · 8102 | [请求处理](parcel/main.xl)、[分段与区间](parcel/storage.xl)、[浏览器续传](parcel/web.xl) | 暂停后刷新续传，再下载文件中间三字节 |
| MQTT 发布和订阅 | [温棚](greenhouse/README.md) · 8103 | [代理](greenhouse/broker.xl)、[主题与保留值](greenhouse/topics.xl)、[设备客户端](greenhouse/client.xl) | 先发布后订阅，比较保留消息与实时消息 |
| UDP 数据报、确认与乱序 | [雨尺](weatherhub/README.md) · UDP 8096 | [发送与接收](weatherhub/main.xl)、[序号与窗口](weatherhub/gauges.xl) | 依次上报 1、3、3、2，检查只累计两份 |
| TCP 长连接、分帧与重投 | [接力](dispatch/README.md) · TCP 8095 | [连接循环](dispatch/server.xl)、[任务租约](dispatch/queue.xl)、[客户端](dispatch/client.xl) | 取出任务后断开，再由另一连接完成 |
| HTTP 静态响应、缓存与大文件 | [纸舟](press/README.md) · 8098，[拾影](photodesk/README.md) · 8097 | [共享预览服务](preview.xl) | 用 HEAD 取得 ETag，再做条件 GET |
| HTTP 写入、冲突与事务 | [留席](seat/README.md) · 8094 | [xs 主机与 xweb 路由](seat/main.xl)、[预约事务](seat/reservations.xl) | 两人预约同一天、同一座位、同一时段 |
| WebSocket 升级、广播与冲突 | [同页](board/README.md) · 8093 | [升级与消息组装](board/main.xl)、[版本核对](board/cards.xl) | 两个窗口领取同一待办，再用旧版本编辑 |
| 多角色内容系统和公开 API | [沿岸](journal/README.md) · 8090 | [路由](journal/routes.xl)、[发布快照](journal/posts.xl) | 发布后再次编辑，比较公开版与编辑部草稿 |

另外，[墨页的流式模型夹具](assistant/check_stream.xl)会先只发一个字，等客户端观察到增量，再发送其余部分。可用它练习 SSE 读取、中途取消和工具确认。它只在助手测试期间启动，不需要模型账号。

## 从基础课跟读一次请求

下面的编号沿用网络课程。基础课示范一种收发方式，标杆项目继续追踪同一份数据直到写入、回复或拒绝。课程运行命令使用 SDK 目录，本页实验使用仓库根目录。

| 已学课程 | 在标杆工程中跟读 | 可验证的结果 |
| --- | --- | --- |
| [N02 帧边界](../network/transport.xl) | 接力的 Connection.step 先找换行，再由 execute 解码。对照长度前缀帧，想一想中文字符读到一半时哪层应该等待 | [分包测试](dispatch/check_network.py)把「山」拆在两个 TCP 写入中，另一连接在后半段发出前仍取不到任务 |
| [N03 数据报](../network/transport.xl) | 雨尺从 packet.remote 取回包地址，Hub.handle 用 station 归档。比较客户端换端口和传感器换站名的区别 | [双发送端测试](weatherhub/check_network.py)按相反顺序接收回执，重启后从新端口重发仍能识别重复 |
| [H04 读取 JSON](../network/web.xl) 和 [W04–W05 任务服务](../network/tasks.xl) | 留席从 change 进入 Calendar.update，沿 BEGIN IMMEDIATE、reserve、COMMIT 查看同一单号和同一座位分别在哪一步检查 | [争用测试](seat/check_browser.cjs)同时发两个不同单号，只有一方得到 201，取消后重放原单得到 410 |
| [H06 按区间读取](../network/tasks.xl) | 纸舟和拾影的 Site.handle 用 ETag 判断当前副本是否可复用。对照课程中的 Range 读取，区分已有完整副本和只需要一段内容的请求 | [缓存测试](preview_check.cjs)检查命中标签时返回 304。预览服务不实现 Range |
| [H07 WebSocket](../network/http.xl) | 同页从 Inbox.accept 到 Room.receive，再到 Board.change，分别处理消息组装、会话和卡片版本 | [协作测试](board/check_browser.cjs)检查领取后的两个窗口以及旧版本编辑 |
| [W08 博客](../network/blog.xl) | 沿岸读 /api/articles/{id} 时传入 publicOnly，跟踪同一篇文章的公开版与新草稿 | [访客测试](journal/check_browser.cjs)核对公开版内容，并确认下架后同一地址返回 404 |

## 第四期的三次断线实验

下面三个实验都可以在本机完成。先按各自 README 启动服务，再观察 **哪部分状态由服务端保存、哪部分需要客户端提供**。

### 1. 候铃的屏幕漏掉了两次变化

从[H08 的两个 SSE 事件](../network/async.xl)继续。开一份新队列，连续取两张号，再叫下一位。重新连接并声明自己只收到过编号 1。

~~~powershell
curl.exe -N -H "Last-Event-ID: 1" http://127.0.0.1:8101/events
~~~

预期依次看到编号 2 和 3。编号 3 表示已发 2 张、叫到 1 号、仍有 1 人等待。服务保持连接，每五秒一行注释心跳，按 Ctrl+C 退出。事件编号按每次成功变更递增，叫号和取号都会推进它。若断线时间太长，最近 32 条记录不足以补齐，服务返回最新快照。[双订阅测试](callboard/check_network.py)还会验证旧版本重复取号被拒绝。

### 2. 泊箱的客户端没收到写入回执

从[H06 区间下载](../network/tasks.xl)继续。按[泊箱终端步骤](parcel/README.md)发送 abc，假设此时连接中断。再次发送相同的偏移 0 和 abc，随后 HEAD 仍会报告 Upload-Offset 为 3。若换成同长度的 abd，服务器返回 409。继续从偏移 3 写入 def 后，请求 `Range: bytes=1-3` 得到 bcd。

[HTTP 公共代码](local_http.xl)处理请求头、长度上限和分批发送。候铃保留订阅连接并不断发送小事件，泊箱每次普通请求完成后关闭连接。[分段测试](parcel/check_network.py)使用包含零字节的文件，在落盘和继续传输之间重启服务。

### 3. 温棚的屏幕在传感器离线后才接入

从[N02 TCP 分帧](../network/transport.xl)继续。按[温棚步骤](greenhouse/README.md)发布 north 温度 215，等待 PUBACK 后关闭发布端。此时订阅 `house/+/temp` 仍能收到 215。再清除这条保留消息，新的订阅端将等到下一次实际发布。查看 [MQTT 互操作测试](greenhouse/check_network.py)中 0x30 和 0x31 的区别，二者分别对应本例的实时推送和新订阅时发送的保留读数。

温棚使用 MQTT 的保留值，适合新显示屏查询最新状态。需要逐条补发时可对照候铃的事件编号。若原始输入走 UDP，可对照雨尺的序号与缺测数，历史查询只包含真实收到的读数。

## UDP 入门实验只需两个终端

使用仓库中的完整 Windows x64 SDK，从仓库根目录打开两个 PowerShell 窗口。雨尺和接力都直接使用网络标准库。演示使用新文件，退出后保留数据，按 Ctrl+C 停止服务。

**窗口一** 启动雨量采集器。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$rain = ".\examples\showcase\weatherhub\weatherhub.xlp"
$state = Join-Path $env:TEMP ("weather-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $rain -- serve 8096 $state
~~~

**窗口二** 依次发送四个包，最后查询北站。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$rain = ".\examples\showcase\weatherhub\weatherhub.xlp"
& $xl run $rain -- sample 8096 north 1 45
& $xl run $rain -- sample 8096 north 3 56
& $xl run $rain -- sample 8096 north 3 56
& $xl run $rain -- sample 8096 north 2 10
& $xl run $rain -- read 8096 north
~~~

预期状态依次为 accepted、accepted、duplicate、late。第四次命令以 3 退出，表示迟到数据未写入。查询返回 received 为 2、gaps 为 1、total10 为 101。保持 $state 不变重启采集器，再发序号 3，仍不会重复累计。

## 网络中断后如何判断该不该重试

| 情况 | 示例行为 | 客户端下一步 |
| --- | --- | --- |
| 屏幕短暂掉线 | 候铃回看最近 32 条事件 | EventSource 重连时带上最后收到的事件编号 |
| 文件分段提交后断开 | 泊箱记录已保存字节数与前缀摘要 | 核对本地前缀，确认一致再从偏移处继续 |
| MQTT 显示器重新上线 | 温棚按主题保留最近一次保留发布 | 重新订阅并识别保留位，勿将其当作新采样 |
| 换座时另一窗口抢先占座 | 留席在同一事务中申请新座位并保留冲突时的旧预约 | 刷新座位，再选其他空位 |
| 预约已写入，HTTP 回包丢失 | 留席按预约单号和原始内容识别重复提交 | 原样重发，若收到 410，旧预约已取消 |
| 提交任务后没收到编号 | 接力的 put 每次新建一项 | 先 list 核对，再决定是否补交 |
| 消费者未确认就断开 | 接力释放租约，任务可再次投递 | 按任务 id 识别重复工作，在领取任务的同一连接上确认 |
| UDP 回执未到 | 雨尺允许相同序号与读数重发 | 保留序号，收到 late 后先查询站点状态 |
| 编辑时其他人移动了卡片 | 同页保留本地草稿并拒绝旧版本 | 根据新快照重新打开卡片，人工合并改动 |

## 检查 HTTP 缓存

按[纸舟步骤](press/README.md)生成手册并运行 serve，再在另一个窗口执行以下命令。第二个请求返回 304，响应没有正文。关闭进程、修改手册并重启后，可以用旧标签验证新内容返回 200。

~~~powershell
$url = "http://127.0.0.1:8098/"
$head = Invoke-WebRequest $url -Method Head -UseBasicParsing
$etag = $head.Headers["ETag"]
$client = New-Object System.Net.WebClient
try {
    $client.Headers["If-None-Match"] = $etag
    try { $null = $client.DownloadData($url); "200" }
    catch [System.Net.WebException] { if ($null -eq $_.Exception.Response) { throw }; [int]$_.Exception.Response.StatusCode }
} finally { $client.Dispose() }
~~~

## 复现和调试

沿岸和留席共用[网络教学工程的锁定依赖](journal/README.md)，其他服务不需要安装这组包。温棚使用随 SDK 安装的 xmqtt。浏览器测试需要 Node.js、Playwright 和本机 Chrome 或 Edge。请按各工程文档准备图像、Markdown 扩展。命令中的 playwright 可以换成模块的绝对路径。

~~~powershell
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
$verify = ".\examples\showcase\verify.py"
& $py -I -B -X utf8 $verify --network --playwright playwright
# 第四期三个新增应用
& $py -I -B -X utf8 $verify --only callboard parcel greenhouse
# 无需浏览器的三个服务
& $py -I -B -X utf8 $verify --only dispatch weatherhub greenhouse
~~~

网络专项共 10 项 21 步。验收使用随机端口和独立数据目录。遇到失败，可按相同参数用 --only 加工程目录名单独复测，检查终端首尾输出的 JSON 记录。接力、雨尺、候铃、泊箱和温棚均编译独立程序并启动两次，检查重启后的业务状态。完整源码见[接力网络测试](dispatch/check_network.py)、[雨尺网络测试](weatherhub/check_network.py)和[本机进程管理](service_check.py)。

所有服务均为本机教学实现。候铃、留席和同页没有账户隔离。泊箱需使用专用文件目录。接力、雨尺和温棚仅供本机客户端，未提供远程传输保护。请使用专门的演示数据，避免直接开放到外网。
