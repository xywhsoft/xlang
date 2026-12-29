# 回邮 · 物流 Webhook 投递

发货端先把通知写到本地文件，再通过 HTTP 投递给独立的收件服务。收件方把事件号和消息一起保存，允许发送方在回执丢失后重投。程序只访问本机回环端口。

## 两个终端

在仓库根目录的第一个终端启动收件服务。Ctrl+C 停止，再次执行最后一行可恢复原收件箱。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\outbox\outbox.xlp"
$inbox = Join-Path $env:TEMP ("received-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $app -- serve 8113 $inbox
~~~

在第二个终端建立独立的发件箱，入队、投递并核对。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\outbox\outbox.xlp"
$queue = Join-Path $env:TEMP ("outgoing-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $app -- put $queue p17 包裹已到站
& $xl run $app -- flush 8113 $queue
& $xl run $app -- list $queue
curl.exe http://127.0.0.1:8113/events
~~~

观察发件箱的 sent 和收件箱的 received。停止收件端，换 p18 再做一次 put、flush。三次尝试后仍是 queued，退出码 3 表示有未完成事件。重启收件端后再次 flush 即可。每次 flush 只处理一轮，没有后台定时器。

## 跟读一次失败重投

1. [事件日志](events.xl)以 1 至 40 位英文字母、数字、连字符或下划线组成的 id 去重。message 非空且最长 240 字。每个文件至多 128 条，只供一个写入进程使用。两类文件的格式标记不同。
2. [收件端](main.xl)接收 POST /hooks/shipment，正文如 {"id":"p17","message":"包裹已到站"}。写入成功返回 201，重复提交相同消息返回 200，同号不同内容返回 409，满箱返回 503。GET /events 读取收件记录。
3. [发件端](delivery.xl)只接受 200 或 201 且带正确 id 和 accepted 或 duplicate 的 JSON 回执。超时、网络中断、408、429、5xx 或无法核对的回执会重试，间隔 200 和 400 毫秒。其他状态转为 rejected。确认接收方已修复问题时可执行 retry 发件箱路径 事件号，再手动 flush。内容变化应使用新事件号。
4. 这是可重复投递与收件去重的教学实现。进程可能在对方保存后、本地记账前退出。attempts 只统计已写回的尝试次数。不要将日志去重等同于外部业务操作只会执行一次。程序没有身份认证、归档或跨进程锁。

## 验收

~~~powershell
& $xl run .\examples\showcase\outbox\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\outbox\check_network.py
~~~

[模型测试](check.xl)检查禁止的状态转换、错误文件和落盘失败。[网络测试](check_network.py)在两个真实 xlang 进程之间加一层本机中转，先转发并丢弃回执，再依次返回 503 和错误编号。重启后验证发件方收到重复回执、收件箱仍然只有一条对应记录，再检查冲突不自动重试。

还可以运行[接力与回邮联调](../HANDOVER.md)，观察队列重新派发任务后，接收端如何识别已经保存的事件。

## 第六期 · 只投递一条通知

`flush PORT OUTBOX p19` 只尝试该编号。`remaining` 与退出码 3 只针对选中项，`events` 仍给出全队列。编号不存在返回 2。拒收记录需先 `retry OUTBOX ID`，单条刷新也不会跳过这条规则。省略编号保持原有全量行为。
