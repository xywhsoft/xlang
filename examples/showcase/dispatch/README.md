# 接力 · TCP 任务队列

一个进程维护待办与回执，多个长连接分别提交、领取和确认任务。xlang 客户端演示文本字符统计。服务只传递文本，不执行收到的指令。默认只监听 127.0.0.1，适合单机实验。

## 两个终端试用

从仓库根目录启动，使用带网络标准库的 Windows x64 SDK。默认数据文件为当前目录的 dispatch.json。可以像下面这样指定自己的新路径。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\dispatch\dispatch.xlp"
$jobs = Join-Path $env:TEMP ("dispatch-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $app -- serve 8095 $jobs
~~~

在第二个窗口执行以下命令，先把任务退回队列，再领取并完成。按 Ctrl+C 停止服务，使用同一文件重启可查到回执。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\dispatch\dispatch.xlp"
& $xl run $app -- put 8095 "山间小路"
& $xl run $app -- retry 8095
& $xl run $app -- list 8095
& $xl run $app -- work 8095
& $xl run $app -- list 8095
~~~

## 协议

每个请求和响应各占一行 UTF-8 JSON，末尾发送 LF。正文内换行按 JSON 转义。单行请求上限 2048 字节。服务按连接缓存字节，收到 LF 后才解码。一次读取可得到半行或多行。错误 JSON 会返回 error，超过长度上限会关闭该连接。

~~~json
{"op":"put","text":"山间小路"}
{"op":"take"}
{"op":"done","id":1,"ticket":1,"result":"字符数 4"}
{"op":"list"}
~~~

- put 接受 1 至 240 字的文本，返回递增 id。没有生产者去重，提交后未收到响应请先 list 核对。
- take 从队头选择首个空闲任务，返回 id、text、ticket、leaseMs，缺少任务时返回 empty。每条连接最多持有一份任务。
- done 必须在原连接的 30 秒租约内带回 id、ticket 和 1 至 120 字的结果。主动退回改用 retry 并省略 result。重复确认、跨连接确认或票号过期会收到 stale ticket。
- list 返回 items，状态为 ready、leased 或 done。每次命令前释放过期任务，发现连接关闭时立即释放其持有的任务。进程重启后未完成任务都重新可取。若工作已完成但未确认，任务可能再次投递，实际业务应按 id 去重。

[服务端](server.xl)用 TcpServer.tryAccept 和有界轮询驱动最多 32 条连接。空闲 120 秒或积压发送超过 256 KiB 时关闭连接。[队列](queue.xl)先原子写入再提交内存结果，保留最多 64 条待办和 20 份回执。每个文件仅供一个服务进程使用。这里选用单线程调度和小型快照，未提供多机容错和身份认证。

## 回归

~~~powershell
& $xl run .\examples\showcase\dispatch\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\dispatch\check_network.py
~~~

模型测试用可控时间验证到期边界、断线、写入回滚、回执上限和损坏文件保留。网络测试在临时目录编译 EXE，使用两个 TCP 客户端在中文字符中间分包、合并多行、测试超长请求和跨连接确认。随后断开消费者，验证任务重新发放，重启同一服务再用 xlang 客户端完成剩余任务。

## 长任务续租

在领取任务的同一条连接上发送 `{"op":"renew","id":1,"ticket":1}`，使用实际返回的 id 和 ticket。成功后从服务端处理时起重新计时 30 秒，同一时刻重复续租不会叠加时间。`work` 在处理前演示一次。长任务可以每 10 秒续租，超时、过期或断线后先停止提交结果。续租不影响断线释放和重投。

## 第五期 · 撤销尚未派出的任务

先 put 一个任务，记下 id，然后用 cancel 8095 1 撤销编号 1。服务只允许删除 ready 任务，正在租用或已有回执时会拒绝，释放租约后可重试。用 list 核对结果。删除写入成功后才答复，重启不会复用旧编号。和其他操作一样，演示环境不区分发布者身份。

还可以运行[接力与回邮联调](../HANDOVER.md)，观察队列重新派发任务后，接收端如何识别已经保存的事件。

## 第六期 · 查看队列积压

执行 `dispatch stats 8095`，观察 `ready`、`leased`、`done`（只计仍保留的历史）。`next` 是下一件可领取任务的编号，`expiresMs` 是最近一份租约距到期的毫秒数，缺项均为 0。查询会先释放到期租约，不申请任务。可让一个连接领取，再从另一终端观察断开前后的变化。
