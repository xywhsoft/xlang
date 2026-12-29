# 雨尺 · UDP 多站雨量采集

采集多个站点的**分段新增雨量**。每份报告独立成一个 UDP 数据报。采集器按站点记录最后一个序号、接收数、跳过的序号数、累计量和最近六次有效读数。可用于学习无连接传输中的重复、乱序、丢包和应答。

## 启动和上报

在仓库根目录启动，监听地址固定为 127.0.0.1。按 Ctrl+C 停止。重启时传回相同的快照路径。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\weatherhub\weatherhub.xlp"
$data = Join-Path $env:TEMP ("rain-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $app -- serve 8096 $data
~~~

在第二个终端模拟两个站点。数值单位为 0.1 毫米，45 表示 4.5 毫米。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\weatherhub\weatherhub.xlp"
& $xl run $app -- sample 8096 north 1 45
& $xl run $app -- sample 8096 south 1 0
& $xl run $app -- sample 8096 north 3 56
& $xl run $app -- sample 8096 north 3 56
& $xl run $app -- sample 8096 north 2 10
& $xl run $app -- read 8096 north
& $xl run $app -- list 8096
~~~

北站只累计两次，共 10.1 毫米。重复的序号 3 返回 duplicate，迟到的序号 2 返回 late，均不改变统计。迟到包的命令行退出码为 3。gaps 为 1，表示曾跳过一个序号。南站独立累计。

## 数据报格式

每个请求使用不超过 1024 字节的 UTF-8 JSON。下列三行各是一次独立发送。站点名使用 1 至 16 位英文字母、数字、连字符或下划线，区分大小写，最多 24 个站点。seq 从 1 起，最大十亿。mm10 为 0 至 5000 的整数。

~~~json
{"op":"sample","station":"north","seq":1,"mm10":45}
{"op":"read","station":"north"}
{"op":"list"}
~~~

- [接收端和发送端](main.xl)分别用 udp.bind 和 udp.connect。客户端每次最多尝试三次，每次等待 1500 毫秒，重发沿用原读数和序号。只给本次报文的来源回复。
- [统计器](gauges.xl)对每站只接受比已存序号大的读数。相同序号不同数值报错。旧包不补录，gaps 是历史跳号数。设备重置时需恢复序号或分配新站名。丢失的读数未知，累计量只含实际接收值。
- recent 按接收顺序列出至多六个有效读数，window10 为其总和。达到 100 时将演示标志 alert 设为真。窗口按样本数计算，不对应固定时长。这个演示阈值没有气象预警用途。
- 单进程独占一个快照。先写入新文件内容并原子替换，再回复 accepted。快照损坏时拒绝启动。适合可信本机的小规模演示，无设备认证和远程部署配置。

## 验证

~~~powershell
& $xl run .\examples\showcase\weatherhub\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\weatherhub\check_network.py
~~~

模型验证滚动窗口淘汰、异常数值、未知站点、重复与迟到、写入失败和损坏快照。独立进程测试编译服务和客户端，使用两个真实 UDP 端口分别检查回执，验证无效数据报不会污染快照，并在服务重启后重新上报。临时目录自动清理。

## 查询最近几次雨量

在第二个终端执行 `& $xl run .\examples\showcase\weatherhub\weatherhub.xlp -- history 8096 north 3`。请求 `{"op":"history","station":"north","count":3}` 返回最近三份有效读数，按接收顺序从早到晚列出 values10、合计 sum10 和峰值 peak10，单位为 0.1 毫米。count 允许 1 到 6，没有足够样本时按实际数量返回。gaps 是该站累计缺测数，缺测没有被当作零雨量。

## 第五期 · 一次查询多站异常

在客户端运行 alerts 8096 100。wet 列出最近最多六份有效读数合计至少 10.0 毫米的站名，gaps 列出历史序号存在缺测的站名。同一站可能同时出现。参数单位是 0.1 毫米，范围 1 到 30000，不会修改采集状态。测试包含 24 个最长站名全部命中两类的报文大小检查。

## 第六期 · 比较前后三次雨量

`weatherhub trend 8096 west` 将最近六次有效读数分成两组，依次给出 `first10`、`last10` 和差值 `delta10`（0.1 毫米），方向为 up、steady 或 down。样本不足时返回 pending 和还需条数 need。`gaps` 是本站累计缺号数，缺号不补零，分组按到达的有效样本计算，不能据此推断等时段降雨强度。
