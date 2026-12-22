# xpop3 读取邮件与管理会话

本候选依赖同批安装的 `xmail`。前七课在本机校验数据，从第八课起每个示例都会在本机临时端口启动独立的教学服务器。无需邮箱或账号。安装两个包后，在 SDK 根目录运行下面的命令。

| 顺序 | 命令 | 学习内容 | 预期输出 |
| --- | --- | --- | --- |
| 1 | `./xl run extlibs/xpop3/examples/reply_line.xl` | 用 XMail 拆行，再从状态行中定位正文 | `4 5` |
| 2 | `./xl run extlibs/xpop3/examples/mailbox_size.xl` | 区分总量、单封邮件的序号、大小和唯一标识 | `12 4096` |
| 3 | `./xl run extlibs/xpop3/examples/capability_line.xl` | 查询内置能力并解析未知扩展 | `4 3` |
| 4 | `./xl run extlibs/xpop3/examples/command_line.xl` | 组装一行命令，核对空格与 CRLF | `LIST 2` |
| 5 | `./xl run extlibs/xpop3/examples/write_command.xl` | 复用命令缓冲区 | 分两行输出 `LIST 1` 和 `LIST 2` |
| 6 | `./xl run extlibs/xpop3/examples/client_settings.xl` | 校验端口与能力协商选项 | `110 true` |
| 7 | `./xl run extlibs/xpop3/examples/auth_settings.xl` | 检查认证参数和方法 | `POP3 auth settings checked` |
| 8 | `./xl run extlibs/xpop3/examples/read_local_message.xl` | 登录本机服务器，读取邮件 | `1 23` |
| 9 | `./xl run extlibs/xpop3/examples/list_local_mailbox.xl` | 用 LIST 统计大小，用 UIDL 核对邮件标识 | `2 book-B 38` |
| 10 | `./xl run extlibs/xpop3/examples/preview_local_message.xl` | 对照整块与逐行预览，区分空行、结束标记与点转义 | `3 .hello` |
| 11 | `./xl run extlibs/xpop3/examples/stream_local_message.xl` | 用回调统计邮件头和整封邮件的字节数，再读取 MIME 树 | `15 23 1` |
| 12 | `./xl run extlibs/xpop3/examples/reset_local_mailbox.xl` | 在合成信箱撤销删除标记，复查邮件后放弃事务 | `welcome 1 23` |
| 13 | `./xl run extlibs/xpop3/examples/cancel_local_auth.xl` | 仅发送取消符结束协商，保留两次命令的独立回复 | `cancelled unsupported` |

## 输入与结果

- `Pop3.replyParse` 接受去掉 CRLF 后的完整状态行。服务器返回的 `-ERR` 是合法回复，结果的 `Ok` 为假。行格式错误会抛出带 `xrt.mail` 诊断的异常。
- `statParse` 处理含 `+OK` 的状态行。`listParse` 和 `uidlParse` 各处理多行回复中的一项，邮件序号从 1 开始，数量和字节数用无符号 64 位整数表示。唯一标识长度为 1 至 70 个可打印 ASCII 字节。
- `capabilityParse` 返回名称和参数的范围。`capability` 与 `saslMechanism` 分别查找能力和机制的标记，未知名称返回零。
- 解析器接受 `bytes`、`Buffer` 或 `string`。所有 `ByteRange` 的 `Offset` 与 `Size` 均以字节为单位。解析只在当次调用期间借用输入。要读取范围内的内容，请保留原始输入并避免修改它。
- `command` 用大写动词和可选参数生成一行，含 CRLF 的总长度至多 512 字节。文本参数返回字符串，字节参数返回原样的二进制数据。输出由语言接管，无需手动释放。前五个示例无需连接。

## 写入调用方缓冲区

[复用命令缓冲区](examples/write_command.xl)先分配 513 个字节，再用 `Pop3.commandWrite` 连续构造两条 LIST 命令。命令的 512 字节上限包括 CRLF，额外的本地结尾零不发送。

省略输出缓冲区时查询字节数。写入前调用 `resize`，当前长度至少为查询值加 1。短写抛出原始异常并保留已有字节。需要同时取得所需长度时，导入 `xmail`，在输出缓冲区之后传入可复用的 `xmail.WriteReport.open()` 实例。检查 `hasSize` 和 `size` 后重试，使用完毕调用 `close()`。

## 登录与退出

[本机收信](examples/read_local_message.xl)中，`clientConfigInit()` 默认选择 110 端口和 CAPA 能力协商。`Client.open(engine, resolver, host, cfg)` 返回客户端。可以在配置之后依次传入超时毫秒数、TLS 上下文和取消令牌。省略超时时使用 5000 毫秒。会话按顺序使用，客户端释放后再关闭引擎。

- 示例使用本机临时服务器和虚构口令。`login` 的第三个参数决定是否允许明文认证。连接真实邮箱时请关闭此选项，设置服务商要求的端口，使用验证服务器身份的 TLS 上下文。
- `cfg.Net.Security` 可设为 `mail.XMAIL_SECURITY_TLS` 或 `mail.XMAIL_SECURITY_STARTTLS`。参见[直接 TLS](test/session_tls.xl)和 [STLS](test/session_stls.xl)。STLS 升级要求开启 `ReadCapabilities`，升级成功后会重新发送 CAPA。
- `authConfigInit()` 默认选择 PLAIN，禁止明文传输凭据。也可选择 USER/PASS、XOAUTH2 或 OAUTHBEARER。不要在代码或日志里保存真实口令。
- `delete` 标记邮件待删除，`reset` 撤销删除标记。`quit` 会请求服务器提交更改并退出。需要放弃事务时使用 `abort`。在 `finally` 中调用 `release` 释放客户端。`lastReply`、`command` 和 `receive` 返回独立的状态行副本，读取 `ok`、`source()` 或 `text()` 后用 `release` 释放。

## 选择读取方式

[回环测试](test/session_wire.xl)逐条核对了请求内容。`stat` 返回邮件总数和总字节数。`list` 返回指定序号和大小，`uidl` 返回序号和唯一标识。序号从 1 开始。

- `listAll`、`uidlAll`、`retr` 和 `top` 会进入多行读取状态。循环调用 `next()`，返回 `XMAIL_NEXT_ITEM` 时使用本行字节，空行也是有效内容。`XMAIL_NEXT_END` 和空值表示回复结束，此时可发送下一条命令。
- `retrBytes` 或 `topBytes` 直接返回字节，自动还原行首的点和 CRLF。`retrTree` 返回可独立使用的 XMail MIME 树，使用后调用 `close()`。
- `retrWrite` 或 `topWrite` 通过同步回调逐块交付字节。块仅在回调内有效，需要保留内容时调用 `copy()`。字节上限为零时使用 64 MiB 默认值。超出预算或回调拒收会中止尚未完成的多行传输，请查看[失败路径](test/session_failures.xl)。

## 开发验收

先用 `tools/stage_xmail_native.py` 安装配套的 XMail，再用 `tools/stage_xpop3_native.py` 安装本包。两条命令使用同一组 `--sdk`、`--host-include`、`--xrt`、`--package-root` 参数及各自独立的 `--out` 目录。使用新的隔离目录，保留原有运行树。

- `tools/check_xpop3.py --xl <编译器> --xrt <XRT仓库> --out <新目录>` 检查已安装的两个包。加 `--source` 可验收源码。
- `tools/check_xpop3_host.py` 用相同参数执行上游原始测试，使用新的输出目录。测试入口仅导入 XPOP3，验证传递依赖的初始化。
- `tools/check_xpop3_bench.py --xl <编译器> --linkage static --pairs 11 --warm 1000 --out <新目录>` 比较同一提供者上的 xlang 与手写 C。将链接方式改为 `dynamic` 后另跑一轮。

增加 `--workload session` 可比较配置初始化、认证参数校验和本机 STAT。候选映射 47/47 个函数。请使用同一版本的 XMail、XPOP3 和宿主 SDK。
