# 用 xlang 练习网络服务

从[网络课程](../network/README.md)学会收发消息后，可以按下表选一个完整应用。所有示例只监听本机回环地址。读代码时，先找到请求在哪一层变成业务数据，再看数据什么时候能算提交成功。

| 想练习的能力 | 可运行项目 | 建议先读 | 动手实验 |
| --- | --- | --- | --- |
| SMTP 会话与多收件人 | [邮灯](maildrop/README.md) · TCP 8122 | [协议状态](maildrop/session.xl)、[邮箱](maildrop/mailbox.xl)、[投递端](maildrop/client.xl) | 在正文里单独写一行句点，再用同一通知号投递两次 |
| JSON-RPC 批次、通知与业务单号 | [借物台](toolcrib/README.md) · HTTP 8121 | [请求分派](toolcrib/rpc.xl)、[借用账本](toolcrib/loans.xl)、[客户端](toolcrib/client.xl) | 在批次中混入没有 id 的通知，检查应答条数和账本变化 |
| UDP 日志与 HTTP 查询 | [夜巡](nightlog/README.md) · UDP 与 HTTP 8123 | [报文解析](nightlog/records.xl)、[双协议循环](nightlog/main.xl)、[页面](nightlog/web.xl) | 交替发送合法和无效报文，观察 last 与 dropped |
| RESP2 分包与流水线 | [仓格](stockroom/README.md) · TCP 8111 | [分帧](stockroom/resp.xl)、[调拨](stockroom/inventory.xl)、[会话](stockroom/main.xl) | 在中文货架名的字节中间断开一次发送，再把两条命令合在一起发送 |
| 同号端口上的两种协议 | [冲线](finishline/README.md) · UDP 与 HTTP 8112 | [计时帧与排名](finishline/race.xl)、[收发循环](finishline/main.xl)、[成绩屏](finishline/web.xl) | 两个计时端重发同一轮，查看并列名次和暂停中的成绩屏 |
| Webhook 可靠投递 | [回邮](outbox/README.md) · HTTP 8113 | [事件存档](outbox/events.xl)、[投递](outbox/delivery.xl)、[接收](outbox/main.xl) | 收件端落盘后丢掉应答，重启后重投并核对事件号 |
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

## 第六期 · 同一笔借用会产生多少条记录

先做[器材借用联调](LENDING.md)。第一次让邮箱离线，再恢复邮箱并原样重试两次。假设三次日志都送达，应能看到一笔借用、一封邮件、三条日志。三种记录使用不同的编号，逐层核对最容易找到重试的位置。

| 从哪里开始 | 可观察的行为 | 建议读的测试 |
| --- | --- | --- |
| RPC 的 id 和账本的 ref | 同一批请求里的通知不占返回位置。请求 id 用于关联应答，业务重试靠稳定的 ref | [两个客户端争借同一器材](toolcrib/check_network.py) |
| 信封和正文 | DATA 阶段的 QUIT 只是正文。即使终止行只差最后一个字节也不应保存，另一个客户端仍能投递 | [原始 TCP 与 smtplib 互操作](maildrop/check_network.py) |
| UDP 的提交与持久化 | 每条有效报文单独编号，重复操作各有一条记录。无效报文不占存档序号，进程重启后丢弃数归零 | [两个 UDP 发送端与看板](nightlog/check_network.py) |

### 再试一次回执丢失

[联调测试](check_lending.py)的 DropReply 在借用服务发回有效结果后关闭客户端连接。关注 [checkout](lending.xl) 的两处提前返回。收不到借用回执时，不能假定相机仍空闲，也不能直接发信。拿到借用回执却没有邮件回执时，应复用原单号和原文。比较[队列交接实验](HANDOVER.md)中会变化的领取票号和保持不变的事件号。

## 第五期 · 三个协议实验与一次联调

先按项目说明启动各服务。下面使用的是教学程序自己的小型协议或协议子集。想直接看自动实验，可从各行最后的网络测试开始，它们会临时编译、随机选端口并在结束后回收测试数据。

### 1. 同一批发送里有几条命令

[仓格的独立客户端](stockroom/check_network.py)先给东架设置 10 件，故意在「东」的 UTF-8 字节中间暂停。另一连接此时查询仍返回未建仓。第一条连接把余下内容和另外两条命令一起发送。

- 在 [Frame.feed](stockroom/resp.xl) 里跟踪 count、size、body。命令何时才会进入 Inventory.execute？
- 第一次 SET NX 返回 +OK，第二次原样执行返回空值，随后 GET 返回 10。流水线只减少等待往返的次数，每个命令仍会独立生效。
- 再看[调拨逻辑](stockroom/inventory.xl)。与先扣减再增加的两次请求相比，一条 TRANSFER 只写一次快照。写入失败，源和目标都不变。

### 2. 数据报与页面为何能用同一端口

[冲线](finishline/main.xl)先绑定 TCP，再取实际端口号绑定 UDP。TCP 连接上的 GET /standings 只读排名，UDP 报文登记成绩。把两端的命令换到另一个端口时，两处都要改。

| 字节偏移 | 长度 | 例值（十六进制） | 含义 |
| --- | --- | --- | --- |
| 0 | 2 | 46 4c | FL |
| 2 | 1 | 01 | 版本 |
| 3 | 1 | 02 | 第 2 轮 |
| 4 | 2 | 01 01 | 257 号 |
| 6 | 4 | 00 01 00 01 | 65537 毫秒 |

[模型测试](finishline/check.xl)用固定字节串核对编码。[独立客户端](finishline/check_network.py)则使用 Python 的大端整数打包。同一轮改动一个字节使时间变化，接收方会回复 conflict。再看[双屏测试](finishline/check_browser.cjs)如何让一屏暂停，另一屏先看到新排名。

### 3. HTTP 200 是否足以完成任务

[回邮网络测试](outbox/check_network.py)先把消息转给真实收件服务，等它保存成功后丢掉回执。中转端第二次返回 503，第三次返回 200 但事件号不匹配。查看[投递逻辑](outbox/delivery.xl)中何时写回 sent，何时保留 queued。重启后重发相同事件，收到 duplicate 即可结束这一笔投递。

### 4. 把 TCP 队列接到 HTTP 收件端

按[联调教程](HANDOVER.md)打开三个终端。先读[工作者](handover.xl)，再查看[独立测试](check_handover.py)的两次领取。对照三种编号，检查任务重领时应复用哪一个。

| 标识 | 由谁确定 | 何时变化 |
| --- | --- | --- |
| 任务 id | 接力的队列文件 | 每次 put 分配新编号 |
| 领取 ticket | 当前服务进程 | 每次 take 重新分配，限原连接使用 |
| 事件 id | 工作者用稳定的队列名与任务 id 组合 | 重投保持不变，新队列应使用新名字 |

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
| 仓格扣减或调拨后没收到回复 | 库存可能已经改变 | 先用 MGET 查询两个余额，不能直接再扣一次 |
| 借物台未返回有效应答 | 账本可能已经更新 | 使用原 ref 查单，保持器材和借用人不变 |
| 邮灯未返回最终 250 | 邮件可能已保存 | 保留信封、通知号和原文，若返回编号冲突需先查信 |
| 夜巡查不到一条上报 | UDP 没有回执，历史也可能已轮转 | 用借用或邮件记录确认业务状态，避免把日志当作唯一凭证 |
| 冲线回执迟到 | 同一号码与轮次只保存一个成绩 | 原样重发，时间不一致时核对计时记录 |
| 回邮接收端已保存但回复丢失 | 重发相同消息会得到重复回执 | 沿用原 id 与内容，确认回执中的编号相符 |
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
# 第六期三个新增应用和联调
& $py -I -B -X utf8 $verify --only maildrop toolcrib nightlog --playwright playwright
& $py -I -B -X utf8 .\examples\showcase\check_lending.py
# 第五期三个新增应用和联调
& $py -I -B -X utf8 $verify --only stockroom finishline outbox --playwright playwright
& $py -I -B -X utf8 .\examples\showcase\check_handover.py
# 第四期三个新增应用
& $py -I -B -X utf8 $verify --only callboard parcel greenhouse
# 无需浏览器的七个服务
& $py -I -B -X utf8 $verify --only dispatch weatherhub greenhouse stockroom outbox maildrop toolcrib
~~~

网络专项共 16 项 33 步，另有两组跨服务联调。验收使用随机端口和独立数据目录。遇到失败，可按相同参数用 --only 加工程目录名单独复测，检查终端首尾输出的 JSON 记录。接力、雨尺、候铃、泊箱、温棚、仓格、冲线、回邮、邮灯、借物台和夜巡均编译独立程序并至少启动两次，检查重启后的业务状态。完整源码见[接力网络测试](dispatch/check_network.py)、[雨尺网络测试](weatherhub/check_network.py)和[本机进程管理](service_check.py)。

所有服务均为本机教学实现。候铃、留席和同页没有账户隔离。泊箱需使用专用文件目录。接力、雨尺和温棚仅供本机客户端，未提供远程传输保护。请使用专门的演示数据，避免直接开放到外网。
