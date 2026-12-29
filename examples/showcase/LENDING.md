# 器材借用联调 · 哪一步可以重试

一台相机借给小禾，服务台要收到一封通知。借用服务、邮件服务和日志服务各自保存数据。先让邮箱离线，观察工作人员能否在不重复借出的前提下补发通知。

## 一条命令跑完

从仓库根目录执行。脚本编译三个独立服务和一个 xlang 客户端，用随机回环端口与独立数据文件，结束时自动清理。不需要外部邮箱、浏览器或网络账号。

~~~powershell
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\check_lending.py
~~~

[验收脚本](check_lending.py)会让第一个借用单在邮箱离线时登记，重启后重复投递，再试同号不同人、不同单争借、归还后重放。最后模拟第二个单号已入账但 RPC 应答丢失，检查未取得回执时不会提前发信。

## 手动重现

1. 在三个终端分别准备[借物台](toolcrib/README.md)、[夜巡](nightlog/README.md)和[邮灯](maildrop/README.md)的启动命令。使用三个全新的数据文件，每个文件只开一个写入进程。先只启动前两个，默认示例端口分别是 8121、8123、8122。打开 http://127.0.0.1:8123 ，搜索 lending。
2. 在第四个终端从仓库根目录执行下列命令。确认 8122 没有其他程序监听。运行结果为 pending，查询 B17 可以看到 active 为 true。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$client = ".\examples\showcase\lending.xl"
$desk = ".\examples\showcase\toolcrib\toolcrib.xlp"
& $xl run $client -- 8121 8122 8123 B17 camera 小禾
$LASTEXITCODE
& $xl run $desk -- get 8121 B17
~~~

3. 启动邮灯，在第四个终端原样执行两次。两次均为 notified，detail 依次为 `250 stored` 和 `250 already stored`。在邮箱路径提示处粘贴邮灯终端打印的文件名，查看唯一一封发给 desk@lab.test 的通知。

~~~powershell
& $xl run $client -- 8121 8122 8123 B17 camera 小禾
& $xl run $client -- 8121 8122 8123 B17 camera 小禾
$mail = Read-Host "请输入本次邮灯数据文件的绝对路径"
& $xl run .\examples\showcase\maildrop\maildrop.xlp -- inbox $mail
~~~

4. 尝试用 B18 借出同一台相机，应收到 rejected。归还 B17，再执行旧命令，应收到 closed。最后用 B18 重新借出，核对邮件数量和夜巡事件顺序。各服务终端按 Ctrl+C 停止。

~~~powershell
& $xl run $client -- 8121 8122 8123 B18 camera 小溪
& $xl run $desk -- close 8121 B17
& $xl run $client -- 8121 8122 8123 B17 camera 小禾
& $xl run $client -- 8121 8122 8123 B18 camera 小溪
~~~

## 怎样解读结果

| 状态 | 退出码 | 已知事实与下一步 |
| --- | --- | --- |
| unknown | 4 | 未取得有效的借用应答。用原单号查询或重投，不能推断入账失败 |
| rejected / closed | 2 | 服务拒绝本次请求或原单已归还。检查占用和原单内容，不发信 |
| pending | 3 | 已确认借用，通知回执未确认。查邮箱、容量和编号冲突，排除问题后用原参数重试 |
| notified | 0 | 邮灯确认已保存或此前已经保存。无需再次投递 |

跟读 [lending.xl](lending.xl) 的 checkout。先由 [RPC 客户端](toolcrib/client.xl)核对请求 id，账本用 ref 判断是否同一笔借用。再由 [SMTP 客户端](maildrop/client.xl)写入固定通知号 `loan-B17` 和稳定正文。最后经 [UDP 客户端](nightlog/client.xl)提交操作结果。日志里每次重试可以各有一条，邮箱里同一通知只保存一次。logSubmitted 仅代表本机提交，不能证明夜巡已收到。

本例需要操作者保留单号、器材和借用人并主动重试。三个服务没有共享事务，通知仅描述借出时的事实。如果还需要持久化待投记录，可继续看[回邮](outbox/README.md)和[队列交接](HANDOVER.md)。
