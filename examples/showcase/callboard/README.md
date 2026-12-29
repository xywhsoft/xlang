# 候铃 · 实时叫号大厅

在仓库根目录用完整的 Windows x64 SDK 启动。打开两个浏览器窗口访问 http://127.0.0.1:8101/，第一个点「取一张号」，第二个点「叫下一位」。两边同步显示当前号码、等待人数与已发号码。Ctrl+C 停止，使用同一文件重启继续。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$q = Join-Path $env:TEMP ("tickets-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run .\examples\showcase\callboard\callboard.xlp -- serve 8101 $q
~~~

## 跟踪一次叫号

在另一个终端运行以下命令，观察每次点击产生的新行。断开后，把 1 改成最后看到的事件编号重连。

~~~powershell
curl.exe -N http://127.0.0.1:8101/events
curl.exe -N -H "Last-Event-ID: 1" http://127.0.0.1:8101/events
~~~

[页面](web.xl)使用 EventSource。首次连接立即获得最新快照。浏览器自动重连时带上 Last-Event-ID，[服务端](main.xl)补发遗漏的完整视图，超出最近 32 条记录时只发最新状态。每 5 秒发送注释心跳，积压发送过多的窗口会断开并重新连接。

GET /status 返回 id、issued、called、waiting。POST /issue 和 /next 发送空正文与 X-Revision 请求头，其值取自刚读取的 id。提交前先核对版本，最多 100 人等待，最多发到 999999 号。成功时[队列](counter.xl)先原子保存再广播。旧版本、满队或空队叫号均返回 409 和当前状态。如果回执丢失，先查状态，无法从公共队列判断某张号属于谁。

## 验收和边界

~~~powershell
& $xl run .\examples\showcase\callboard\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\callboard\check_network.py
~~~

[模型测试](check.xl)检查满队、日志淘汰、损坏文件和写入回滚。[网络测试](check_network.py)验证两个持续订阅、旧版本拒绝、断线补发和重启。另设 SHOWCASE_PLAYWRIGHT 为 Playwright 模块的绝对路径、XCDP_BROWSER 为 Chrome 路径时会运行[双窗口检查](check_browser.cjs)。

只监听本机，最多 24 个订阅。每次普通 HTTP 连接处理一个请求。请求头读取有超时，慢客户端可能延迟其他连接。没有访客身份或窗口权限划分，仅用于可信本机演示。

## 第五期 · 跟踪手上的号码

在任意大厅窗口填入取到的号码，页面根据 SSE 推送自动显示前面仍在等候的人数、请到服务台或已经叫过。当前正办理的人不计入等候数。独立终端可查询 GET /tickets/003，状态为 waiting、calling、passed，未发号返回 404 和 unknown。查询不会改变版本，也不能证明号码归属。

## 第六期 · 重载后继续跟号

大厅按当前顺序号倒推最近五次叫号，方便短暂离开的人核对。跟踪号保存在当前标签页的 sessionStorage，重载会用最新 SSE 快照重新计算位置。清空输入即可取消跟踪。若浏览器禁用存储仍可实时查看。
