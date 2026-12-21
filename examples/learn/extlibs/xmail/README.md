# 邮件正文与本机协议

[返回扩展库路线](../README.md)

使用 Windows 或 Linux x64 的 XRT 版扩展包。前五课依赖 `xmail`，后三课还需要对应的 `xsmtp`、`xpop3` 或 `ximap`。四个包均为 1.0.0，使用同一套编译器与扩展。

在仓库根目录运行第一课，命令中的 `xl` 指向配套的命令行工具。

```sh
xl run examples/learn/extlibs/xmail/01_validate_the_sender_address.xl
```

第一行显示 `true`，第二行显示 `false`。把第二个地址改为 `backup@example.test`，两次验证都会通过。

## MIME

- [生成邮件前验证发件人字段](01_validate_the_sender_address.xl)
- [构造邮件并读回自定义头与正文](02_compose_and_read_a_message.xl)
- [将 Base64 正文解码为原始字节](03_decode_mime_base64_as_bytes.xl)
- [往返邮件后找回二进制附件](04_round_trip_a_binary_attachment.xl)
- [给解析器设置原文字节上限](05_set_a_mime_source_size_limit.xl)

`Message.compose()` 生成邮件字节，`Tree.parse()` 创建解析树。读取正文和附件后在 `finally` 里调用 `tree.close()`。Base64 正文课先从已编码的数据读出原始字节，再用附件课练习正反两个方向。核对固定的字段和字节即可复现实验。[RFC 2045 的 MIME 正文编码](https://www.rfc-editor.org/rfc/rfc2045.html)

## 本机邮件会话

直接运行课程文件即可。它会导入同目录的 `loopback_fixture.xl`。程序内部在 `127.0.0.1` 申请临时端口，先启用课堂对端，再启动客户端。所有地址、凭据和报文都是练习用样本，无需外部邮件服务。

- [SMTP 正文中以点开头的行如何出现在网络上](06_submit_dot_prefixed_text_over_smtp.xl)。[RFC 5321 的正文透明传输](https://www.rfc-editor.org/rfc/rfc5321.html#section-4.5.2)
- [POP3 如何区分合法空行和多行响应结束](07_distinguish_pop3_empty_line_from_end.xl)。[RFC 1939 的多行响应](https://www.rfc-editor.org/rfc/rfc1939.html#section-3)
- [IMAP 如何按声明长度分块读取 literal](08_read_an_imap_literal_in_two_chunks.xl)。[RFC 9051 的 literal 语法](https://www.rfc-editor.org/rfc/rfc9051.html#section-4.3)
