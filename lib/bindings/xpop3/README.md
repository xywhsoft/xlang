# xpop3 离线协议练习

本候选依赖同批安装的 `xmail`。示例只在内存中处理合成数据，无需邮箱、账号或服务器。请使用含两个候选包的隔离编译器，或将 `XLANG_PACKAGE_PATH` 指向仓库的 `lib/bindings`。在当前包目录运行下面的命令。Windows 可将 `xl` 换成配套 `xl.exe` 的路径。

| 顺序 | 命令 | 学习内容 | 预期输出 |
| --- | --- | --- | --- |
| 1 | `xl run examples/reply_line.xl` | 用 XMail 拆行，再从状态行中定位正文 | `4 5` |
| 2 | `xl run examples/mailbox_size.xl` | 区分总量、单封邮件的序号、大小和唯一标识 | `12 4096` |
| 3 | `xl run examples/capability_line.xl` | 查询内置能力并解析未知扩展 | `4 3` |
| 4 | `xl run examples/command_line.xl` | 组装一行命令，核对空格与 CRLF | `LIST 2` |

## 输入与结果

- `Pop3.replyParse` 接受去掉 CRLF 后的完整状态行。服务器返回的 `-ERR` 是合法回复，结果的 `Ok` 为假。行格式错误会抛出带 `xrt.mail` 诊断的异常。
- `statParse` 处理含 `+OK` 的状态行。`listParse` 和 `uidlParse` 各处理多行回复中的一项，邮件序号从 1 开始，数量和字节数用无符号 64 位整数表示。唯一标识长度为 1 至 70 个可打印 ASCII 字节。
- `capabilityParse` 返回名称和参数的范围。`capability` 与 `saslMechanism` 分别查找能力和机制的标记，未知名称返回零。
- 解析器接受 `bytes`、`Buffer` 或 `string`。所有 `ByteRange` 的 `Offset` 与 `Size` 均以字节为单位。解析只在当次调用期间借用输入。要读取范围内的内容，请保留原始输入并避免修改它。
- `command` 用大写动词和可选参数生成一行，含 CRLF 的总长度至多 512 字节。文本参数返回字符串，字节参数返回原样的二进制数据。输出由语言接管，无需手动释放。示例中没有需要关闭的连接。

## 写入调用方缓冲区

[复用命令缓冲区](examples/write_command.xl)先分配 513 个字节，再用 `Pop3.commandWrite` 连续构造两条 LIST 命令。命令的 512 字节上限包括 CRLF，额外的本地结尾零不发送。

省略输出缓冲区时查询字节数。写入前调用 `resize`，当前长度至少为查询值加 1。短写抛出原始异常并保留已有字节。需要同时取得所需长度时，导入 `xmail`，在输出缓冲区之后传入可复用的 `xmail.WriteReport.open()` 实例。检查 `hasSize` 和 `size` 后重试，使用完毕调用 `close()`。

## 开发验收

先用 `tools/stage_xmail_native.py` 安装离线 XMail，再用 `tools/stage_xpop3_native.py` 安装本包。两条命令使用同一组 `--sdk`、`--host-include`、`--xrt`、`--package-root` 参数及各自独立的 `--out` 目录。使用新的隔离目录，保留原有运行树。

- `tools/check_xpop3.py --xl <编译器> --xrt <XRT仓库> --out <新目录>` 检查已安装的两个包。加 `--source` 可验收源码。
- `tools/check_xpop3_host.py` 用相同参数执行上游原始测试，使用新的输出目录。测试入口仅导入 XPOP3，验证传递依赖的初始化。
- `tools/check_xpop3_bench.py --xl <编译器> --linkage static --pairs 11 --warm 1000 --out <新目录>` 比较同一提供者上的 xlang 与手写 C。将链接方式改为 `dynamic` 后另跑一轮。

当前离线候选映射 9/47 个函数。网络客户端等接口待接入。
