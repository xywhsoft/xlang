# xsmtp 命令、会话与邮件提交

安装配套的 `xmail` 和 `xsmtp` 后，在 SDK 根目录运行以下命令。前七课无需服务器。从第八课起，各课在本机回环地址上开一个临时端口，收发双方都由范例创建，无需账号。

| 顺序 | 运行命令 | 练习内容 | 预期输出 |
| --- | --- | --- | --- |
| 1 | `./xl run extlibs/xsmtp/examples/reply_line.xl` | 读取状态码和正文位置 | `250 4 5` |
| 2 | `./xl run extlibs/xsmtp/examples/reply_sequence.xl` | 接收多行回复，判断何时结束 | `250 2` |
| 3 | `./xl run extlibs/xsmtp/examples/capabilities.xl` | 从 SIZE 读取限制，保留已有能力 | `4096` |
| 4 | `./xl run extlibs/xsmtp/examples/command_line.xl` | 检查路径、组装命令并核对行尾 | `EHLO example.org` |
| 5 | `./xl run extlibs/xsmtp/examples/write_command.xl` | 复用调用方缓冲区 | `wire bytes 18` |
| 6 | `./xl run extlibs/xsmtp/examples/client_settings.xl` | 校验端口、EHLO 名称与回复上限 | `25 100` |
| 7 | `./xl run extlibs/xsmtp/examples/auth_settings.xl` | 选择认证方法并检查输入 | `SMTP auth settings checked` |
| 8 | `./xl run extlibs/xsmtp/examples/send_local_message.xl` | 收发邮件，核对行首点号与最终回复 | `250 queued` |
| 9 | `./xl run extlibs/xsmtp/examples/read_local_replies.xl` | 接收多行回复并在下一条命令后继续读取 | `214 2 250` |
| 10 | `./xl run extlibs/xsmtp/examples/stream_local_data.xl` | 重设信封，跨块写入 CRLF 与行首的点 | `250 queued` |
| 11 | `./xl run extlibs/xsmtp/examples/chunk_local_data.xl` | 检查 CHUNKING，按块长度发送并标记末块 | `250 accepted` |
| 12 | `./xl run extlibs/xsmtp/examples/submit_local_envelope.xl` | 同一封邮件分别使用默认和显式信封，核对密送地址 | `queued redirected` |
| 13 | `./xl run extlibs/xsmtp/examples/check_local_policy.xl` | 在本机明文连接上演示默认认证限制 | `false 250` |
| 14 | `./xl run extlibs/xsmtp/examples/cancel_local_auth.xl` | 收到继续提示后只发送取消符，读取回复后断开 | `334 501` |

## 一行回复与整组回复

`Smtp.replyLineParse` 接收去掉 CRLF 的一行。回复码范围为 100 至 599。第 4 个字节是连字符时，`Continued` 为真，其后应继续读取同码行。第 4 个字节是空格时，当前回复结束。合法的 4xx 或 5xx 回复仍然返回解析结果。

先用 `Smtp.replyParserInit()` 初始化状态。默认允许 100 行，显式传零也使用该默认值。每次调用 `replyRead` 会得到下一状态与当前行。请用成功返回的状态继续读取，保留旧状态可在输入错误后重试。返回的 `Done` 为真时不能再追加。读取下一组回复前重新初始化。

## 能力与原始输入

- 解析方法接受 `bytes`、`Buffer` 或 `string`。返回的 `ByteRange` 用偏移和长度定位字节。范围不持有原始输入，调用结束后没有原生指针留在结果中。
- `capabilityParse` 处理一行 EHLO 能力文本。`capabilityAdd` 接收解析结果、相同的原始输入、已有的能力位和大小限制，返回新的两个值。保留原始输入，避免修改或混用等长的另一行。合并时会核对所有区段都在输入内，无法据此识别内容是否相同。
- `capability` 将已知名称映射为 64 位标记。未知名称返回零。`SIZE` 的数值用无符号 64 位整数表示。

## 路径与命令

`pathValid` 检查不带尖括号的路径，是否允许空路径由第二个参数控制。该函数只检查上游约定的字符限制，不保证邮箱存在。`command` 返回含 CRLF 的文本或字节串，最长 512 字节。字节参数可包含非 UTF-8 数据。输出由语言接管，这些练习不需要手动释放资源。

## 写入调用方缓冲区

[准备 EHLO 命令](examples/write_command.xl)使用 `Smtp.commandWrite` 先查长度再写入，输出 `wire bytes 18`。命令包括 CRLF，发送时排除缓冲区末尾的零。

省略输出缓冲区时查询字节数。写入前调用 `resize`，当前长度至少为查询值加 1。短写抛出原始异常并保留已有字节。需要同时取得所需长度时，导入 `xmail`，在输出缓冲区之后传入可复用的 `xmail.WriteReport.open()` 实例。检查 `hasSize` 和 `size` 后重试，使用完毕调用 `close()`。

## 从配置到关闭会话

- 先看[客户端配置](examples/client_settings.xl)和[本地发送](examples/send_local_message.xl)。`clientConfigInit()` 返回可复制的选项，默认端口 25，允许 EHLO 失败时回退到 HELO。`clientConfigValid` 只校验参数。握手时会使用已经启动的 `NetEngine` 和 `NetResolver`。
- `Client.open` 的前四个参数依次为引擎、解析器、主机、配置。后面可以传 EHLO 名、超时毫秒数、`TlsClientContext` 和 `CancellationToken`。默认名称为 `localhost`，默认超时为 5000 毫秒。导入 `concurrent` 后可用 `CancellationSource().token`。会话按顺序使用，在同一客户端上完成一次操作再进行下一次。
- 连接真实邮箱时请按服务商要求指定端口，并将 `cfg.Net.Security` 设为 `mail.XMAIL_SECURITY_TLS` 或 `mail.XMAIL_SECURITY_STARTTLS`，传入可验证服务器身份的 TLS 上下文。[直接 TLS](test/session_tls.xl)和 [STARTTLS](test/session_starttls.xl)使用本机测试证书。升级后重新 EHLO，能力位和大小上限以新回复为准。
- [认证配置](examples/auth_settings.xl)演示 `authConfigInit` 和 `authConfigValid`。`client.auth(options, username, secret)` 默认禁止明文传输凭据。`authLine` 是手动处理认证交换的低层接口。不要在源码或日志里保存真实凭据。
- `command`、`receive` 和 `lastReply` 返回独立的 `Reply`。用 `code` 读取状态码，`lines` 读取行数，`text()` 读取最后一行的原始正文。服务器返回的内容可能不是 UTF-8。后续命令不会改写已经取得的回复，用完调用 `reply.release()`。
- 正常结束时发送 `client.quit()`，异常时可调用 `abort()`。始终在 `finally` 中调用 `client.release()`，最后再关闭引擎。`close()` 关闭连接，`release()` 释放客户端对象。

## 选择发送方式

[提交测试](test/session_submit.xl)提供了可以直接运行的示例。用 `import "xmail" as mail` 创建 `mail.Message`，用 `import "xsmtp" as smtp` 引入提交接口。

- `smtp.Submit.message(client, msg)` 按消息的发件人、收件人、抄送和密送构造信封。密送地址参加 RCPT 交换，发出的正文不包含 Bcc 头。
- `smtp.Submit.envelope(client, msg, reversePath, parameters, recipients, recipientParameters)` 单独指定回退地址、MAIL 参数和收件人。两个收件人数组等长，每个无需参数的收件人也要对应一个空字符串。
- [分段发送测试](test/session_wire.xl)展示了手写 `mail`、`rcpt` 后调用 `data` 或 `dataBegin/dataWrite/dataEnd` 的流程。使用 BDAT 前检查服务器的 CHUNKING 能力，按实际字节数传递每块长度和末块标记。`reset()` 可清除当前事务。

## 开发验收

在新的隔离安装目录先执行 `tools/stage_xmail_native.py`，再执行 `tools/stage_xsmtp_native.py`。两条命令共用 `--sdk`、`--host-include`、`--xrt`、`--package-root`，分别指定新的 `--out` 目录。保留原有运行树。

- `tools/check_xsmtp.py --xl <编译器> --xrt <XRT仓库> --out <新目录>` 运行安装包测试。加 `--source` 可测试源码。
- `tools/check_xsmtp_host.py` 使用相同参数和新的输出目录，在静态和动态模式分别运行上游测试。
- `tools/check_xsmtp_bench.py --xl <编译器> --linkage static --pairs 11 --warm 1000 --out <新目录>` 运行同库手写 C 对照。动态模式改用 `--linkage dynamic` 和新的输出目录。
- 增加 `--workload session` 比较初始化、认证参数校验和本机 NOOP。使用 `tools/generate_xsmtp_submit.py` 检查提交接口与 XMail 消息字段的一致性。

当前候选映射 43/43 个函数。请配套使用同一版本的 XMail 和宿主 SDK。离线代码按需排除会话适配器。
