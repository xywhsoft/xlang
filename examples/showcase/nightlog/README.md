# 夜巡 · UDP 日志与 HTTP 看板

从仓库根目录在两个终端运行。服务同时绑定 127.0.0.1 的 TCP 和 UDP 端口。用浏览器打开 http://127.0.0.1:8123 ，按严重程度筛选，搜索“电量”或暂停观察。按 Ctrl+C 停止后，复用同一文件可恢复最近 32 条记录。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\nightlog\nightlog.xlp"
$log = Join-Path $env:TEMP ("night-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $app -- serve 8123 $log
~~~

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\nightlog\nightlog.xlp"
& $xl run $app -- log 8123 4 dock low 电量不足
& $xl run $app -- log 8123 6 dock online "返回 2 号泊位"
Invoke-RestMethod http://127.0.0.1:8123/events | ConvertTo-Json -Depth 5
~~~

## 从报文到页面

1. [客户端](client.xl) 发出单个 UTF-8 数据报。采用 Syslog 的教学子集，固定形状为 `<132>1 - localhost dock - low - 电量不足`。优先值为设施号 × 8 加严重级别，范围 0 至 191。客户端使用设施号 16，严重级别从 0 紧急到 7 调试。
2. [解析和存盘](records.xl) 限定主机、应用、事件字段为字母、数字、点、下划线和连字符，长度分别不超过 64、48、32，不能仅为减号。时间、进程号和结构化数据固定填减号。整条最多 1024 字节，不含换行或空字符。消息中的连续空格予以保留。
3. [服务端](main.xl) 将原始行和末序号原子写入本机文件，成功后更新内存。GET /events 最新在前，last 跨重启递增，dropped 仅统计本次进程解析或存盘失败的次数。[页面](web.xl) 每秒请求快照，使用文本节点展示原文。
4. 试着停掉看板再发送消息。submitted 只代表本地提交，UDP 无接收回执，网络中丢失的消息无法统计。每包写一次文件，页面慢请求也可能延迟收包，仅用于本机小流量练习。

## 验证

从仓库根目录运行 `python examples/showcase/verify.py --only nightlog`，浏览器参数见 [总入口](../README.md)。[模型测试](check.xl) 覆盖轮转、快照损坏和写入失败。[网络测试](check_network.py) 从两个 UDP 套接字上报，验证无效字节、重启及[筛选与暂停](check_browser.cjs)。可继续完成[器材借用联调](../LENDING.md)。
