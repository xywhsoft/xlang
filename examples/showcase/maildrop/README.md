# 邮灯 · 本机 SMTP 收件箱

用于调试发信程序。服务只监听 IPv4 回环，只有 @lab.test 演示域的信封地址会被接受，收件内容仅保存在本机。没有向外投递的实现。

## 试投通知

仓库根目录第一个终端执行以下命令。记下 $mail 的值，第二个终端用它查看信箱。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\maildrop\maildrop.xlp"
$mail = Join-Path $env:TEMP ("mail-" + [guid]::NewGuid().ToString("N") + ".json")
$mail
& $xl run $app -- serve 8122 $mail
~~~

另一个终端使用下列命令，再在第一个终端按 Ctrl+C 停止服务并用原文件重启。

~~~powershell
$xl = ".\release\win_x64\xl.exe"
$app = ".\examples\showcase\maildrop\maildrop.xlp"
& $xl run $app -- send 8122 desk@lab.test N17 ".相机已归还"
& $xl run $app -- send 8122 desk@lab.test N17 ".相机已归还"
$mail = Read-Host "请输入第一终端显示的邮箱路径"
& $xl run $app -- inbox $mail
~~~

两次回执分别为 250 stored 和 250 already stored。只有一封信，正文开头的句点仍在。更换内容但沿用 N17 会得到 554。收件箱命令只读磁盘，读到的是最近一次原子写入的快照。

## 跟踪一封信

- [连接循环](main.xl)为每个会话独立保存尚未收全的行，严格识别 CRLF。单行最多 998 字节，最多 16 条连接，60 秒无输入时关闭。
- [会话状态机](session.xl)处理 EHLO、HELO、MAIL FROM、RCPT TO、DATA、RSET、NOOP、QUIT。最多 8 个不同收件人。地址本地部分为 1 至 32 位小写字母、数字、下划线或连字符。单独一行句点结束 DATA；发送方为行首句点再加一个句点，接收时去掉一个。
- [邮箱](mailbox.xl)保存发件人、有序收件人列表和换行为 LF 的 UTF-8 原文。单封含邮件头最多 8192 字节，最多 64 封。可选的 X-Notice-Id 是本例用于防重的邮件头。没有此字段的信件每次都会登记。相同编号必须与原信封和内容一致，才可返回重复回执。
- [投递端](client.xl)逐次等候回复，写入成功才视为投递成功。没有完整回执时可以用同一编号和原文重试。此 SMTP 子集不提供 TLS、登录、转发、附件解码或通用邮件地址解析。请使用演示数据，每个邮箱只开一个写入进程。

## 验收

~~~powershell
& $xl run .\examples\showcase\maildrop\check.xl
$py = ".\release\win_x64\toolchains\apk\python\python.exe"
& $py -I -B -X utf8 .\examples\showcase\maildrop\check_network.py
~~~

[模型测试](check.xl)检查正文超限、重置和写入失败。[网络测试](check_network.py)让一个客户端停在终止符最后一个字节前，另一个用 Python smtplib 完成多收件人投递。重启后用 xlang 客户端重发，检查未完成邮件没有入库。
