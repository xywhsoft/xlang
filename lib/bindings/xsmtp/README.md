# xsmtp 离线回复与命令

使用配套的 `xmail` 和 `xsmtp` 候选包。初学时可以把 `XLANG_PACKAGE_PATH` 指向仓库的 `lib/bindings`，在本目录运行以下命令。也可以指定装有这两个包的隔离编译器，Windows 下使用 `xl.exe`。这些练习仅处理内存中的文本和字节，无需服务器、账号或网络连接。

| 顺序 | 运行命令 | 练习内容 | 预期输出 |
| --- | --- | --- | --- |
| 1 | `xl run examples/reply_line.xl` | 读取状态码和正文位置 | `250 4 5` |
| 2 | `xl run examples/reply_sequence.xl` | 接收多行回复，判断何时结束 | `250 2` |
| 3 | `xl run examples/capabilities.xl` | 从 SIZE 读取限制，保留已有能力 | `4096` |
| 4 | `xl run examples/command_line.xl` | 检查路径、组装命令并核对行尾 | `EHLO example.org` |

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

## 开发验收

在新的隔离安装目录先执行 `tools/stage_xmail_native.py`，再执行 `tools/stage_xsmtp_native.py`。两条命令共用 `--sdk`、`--host-include`、`--xrt`、`--package-root`，分别指定新的 `--out` 目录。保留原有运行树。

- `tools/check_xsmtp.py --xl <编译器> --xrt <XRT仓库> --out <新目录>` 运行安装包测试。加 `--source` 可测试源码。
- `tools/check_xsmtp_host.py` 使用相同参数和新的输出目录，在静态和动态模式分别运行上游测试。
- `tools/check_xsmtp_bench.py --xl <编译器> --linkage static --pairs 11 --warm 1000 --out <新目录>` 运行同库手写 C 对照。动态模式改用 `--linkage dynamic` 和新的输出目录。

当前离线候选映射 9/43 个函数。网络客户端和邮件提交等接口待接入。
