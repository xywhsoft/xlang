# 联调实验 · 取走一份任务，投递一次通知

用[接力](dispatch/README.md)存放未交付的物流通知，用[回邮](outbox/README.md)接收并保存。第三个进程是[单次投递工作者](handover.xl)。这个实验复用两个现有工程，只依赖本机回环连接，不另计标杆工程数。

## 开三个终端

都在仓库根目录运行。第一个启动 TCP 队列，第二个启动 HTTP 收件端。端口可改，请同步修改第三个终端的参数。

~~~powershell
# 终端 1
$q = Join-Path $env:TEMP ("tasks-" + [guid]::NewGuid().ToString("N") + ".json")
.\release\win_x64\xl.exe run .\examples\showcase\dispatch\dispatch.xlp -- serve 8095 $q
~~~

~~~powershell
# 终端 2
$inbox = Join-Path $env:TEMP ("receipts-" + [guid]::NewGuid().ToString("N") + ".json")
.\release\win_x64\xl.exe run .\examples\showcase\outbox\outbox.xlp -- serve 8113 $inbox
~~~

~~~powershell
# 终端 3
$xl = ".\release\win_x64\xl.exe"
$queue = ".\examples\showcase\dispatch\dispatch.xlp"
$worker = ".\examples\showcase\handover.xl"
& $xl run $queue -- put 8095 "山路 7 号到站"
& $xl run $worker -- 8095 8113 north
& $xl run $queue -- list 8095
curl.exe http://127.0.0.1:8113/events
~~~

新队列的首个任务编号为 1。队列里可看到 done 和结果 north-1，收件端只有一条对应的 received。再次运行工作者会输出 empty。保留同一个队列文件时也保留队列名 north；另建文件从 1 开始编号时，为它分配一个从未使用过的新名字。

## 观察断线前后的两种编号

1. 在终端 2 用 Ctrl+C 暂停收件端。终端 3 再 put 一条不同的消息，并运行工作者。收到 queued 和 retry，退出码为 3。用 list 确认任务回到 ready。若连接在回复队列前中断，租约还可以通过断开连接或到期释放。
2. 终端 2 用原来的 $inbox 重启，终端 3 再运行同一条工作者命令。领取票号 ticket 随重领变化，事件号由队列名和持久化任务编号组成，始终相同。
3. 接收方对相同事件号和相同内容返回重复回执。工作者核对回执后才通过原连接发送 done。若同号内容冲突，工作者返回 rejected 和退出码 4，释放任务，留待人工检查。此时需核对消息来源，避免持续重试或随意改号。

[网络测试](check_handover.py)会在两个真实服务间丢弃第一份成功回执，检查任务重领后只出现一条对应通知，再注入编号冲突，最后重启两个服务并核账。

~~~powershell
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\check_handover.py
~~~

本例直接使用队列作为待投递记录，每次领取只发一个 HTTP 请求。回邮独立的 flush 命令则使用自己的发件箱。收件人日志能去掉相同事件的重复记录。若将来增加扣库存等外部副作用，还需要单独处理这些操作与持久化的原子性。
