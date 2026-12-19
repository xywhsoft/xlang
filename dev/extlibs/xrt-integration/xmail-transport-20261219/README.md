# XMail 传输宿主回归

在仓库根目录运行。`$xl` 需指向包含绝对截止时间接口的候选编译器，旁边有对应的动态库和 `include/xrt.h`。测试输出写到新目录，以保留已有证据。

```powershell
$xl = "build/xrt25/net19/win/xl.exe"
$out = Join-Path $env:TEMP ("xmail-transport-" + [guid]::NewGuid())
python tools/check_xmail_transport.py --xl $xl --out $out
```

脚本核对固定版本的 `xmail.h`、SDK 声明和编译器声明，原样运行[之前的查询用例](../xmail-transport-link-20261214/main.xl)。三个结果应均为 `true`，不存在的符号仍须查不到。然后从 `main.xl.in` 生成带本机临时端口的程序，分别运行 JIT 与独立 AOT。两次都检查服务端收到的原始字节，独立 AOT 还核对输入清单。程序只使用 IPv4 回环地址，无需邮箱或外网。

[原生测试代码](mailprobe/native/probe.c)在调用期间借用语言层引擎和解析器。先检查非法端口和已过期的截止时间。实际收发共用一个截止时间，每次最多读取 3 字节、写入 4 字节。服务端发出 `220 ready`，收到 `EHLO test` 后返回 `250 ok` 并结束写入。客户端关闭传输，随后释放借用，语言层关闭并等待两个资源。

`transport 0` 表示通过。失败时，1–4 对应资源访问和进入执行范围，5–7 对应配置和过期检查，8–12 依次对应拨号、读欢迎语、写请求、读回复和关闭。该用例只覆盖明文传输和符号解析，不计入邮件协议客户端的公开接口覆盖率。
