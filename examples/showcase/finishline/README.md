# 冲线 · 计时器与成绩屏

计时器通过 UDP 上报完赛时间。HTTP 客户端读取排名。两个端口号相同，传输协议不同。所有地址都在本机，不需要创建数据库。

## 运行与观察

在仓库根目录运行下列命令，再打开 http://127.0.0.1:8112/ 。窗口可分别暂停、继续刷新。若想换一场比赛，先用 Ctrl+C 停止进程，再换一个 JSON 文件。每个文件只供一场比赛的一个服务实例使用。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$race = ".\examples\showcase\finishline\finishline.xlp"
$file = Join-Path $env:TEMP ("race-" + [guid]::NewGuid().ToString("N") + ".json")
& $xl run $race -- serve 8112 $file
~~~

另开终端，依次发送号码、轮次、毫秒数。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$race = ".\examples\showcase\finishline\finishline.xlp"
& $xl run $race -- finish 8112 301 1 13000
& $xl run $race -- finish 8112 302 2 10200
& $xl run $race -- finish 8112 303 1 10200
curl.exe http://127.0.0.1:8112/standings
& $xl run $race -- finish 8112 301 2 9801
~~~

前三次的名次是 1、1、3。最后 301 号跑出 9.801 秒，跃居第一。再发同一条应答 duplicate；把时间改成 9800 则是 conflict，退出码 3。已经提交的轮次不能覆盖。用同一个文件重启后仍然如此。

## 从一份报文读到屏幕

- [计时格式](race.xl)固定 10 字节。前两字节是 ASCII 的 FL，随后各一字节版本 1、轮次 1 到 3，再放两字节号码 1 到 9999 和四字节用时 1 到 86400000 毫秒，均为无符号大端序。可接收乱序轮次，最多 64 人。
- [服务与客户端](main.xl)先原子保存，再向数据报来源回送 JSON。超时后最多发送三次相同帧。号码和轮次共同确定一笔成绩。终端负责计时，服务不测量网络延迟。
- [成绩屏](web.xl)每秒请求一次 /standings，取各人最快时间，并列时按号码升序展示。断线保留原表并自动重试。教学用单循环串行处理，缓慢的 HTTP 连接会延迟其他请求，不适合正式计时。

## 验收

~~~powershell
& $xl run .\examples\showcase\finishline\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\finishline\check_network.py
~~~

[模型回归](check.xl)核对字节顺序、并列名次及写入失败。[网络回归](check_network.py)用两个 Python 套接字交叉收发，验证短包、冲突和重启。用总目录的统一验收命令还会运行[双屏回归](check_browser.cjs)，用实际 xlang 计时端更新成绩并比较暂停前后两个窗口。

## 第六期 · 跟踪选手分轮成绩

在排行榜输入选手号码，查看三轮用时以及与当前最快成绩的差距。`/standings` 的 `rounds` 按轮次排列，0 表示该轮未登记，`gapMs` 为落后毫秒数，并列第一均为 0。暂停刷新时保留当前快照。
