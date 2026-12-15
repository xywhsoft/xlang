# ximap 离线响应与命令

使用配套的 `xmail` 和 `ximap` 候选包。初学时可以把 `XLANG_PACKAGE_PATH` 指向仓库的 `lib/bindings`，在本目录运行以下命令。也可以指定装有这两个包的隔离编译器，Windows 下使用 `xl.exe`。这些练习仅处理内存中的文本和字节，无需服务器、账号或网络连接。

| 顺序 | 运行命令 | 练习内容 | 预期输出 |
| --- | --- | --- | --- |
| 1 | `xl run examples/reply_line.xl` | 从完成响应中定位标签和正文 | `2 6 4` |
| 2 | `xl run examples/message_count.xl` | 从未标记响应中提取邮件数 | `23` |
| 3 | `xl run examples/literal_marker.xl` | 区分标记长度和后续数据长度 | `12 6` |
| 4 | `xl run examples/capabilities.xl` | 逐个读取能力名并查表 | 依次打印 `IMAP4rev1`、`IDLE`、`MOVE` |
| 5 | `xl run examples/command_line.xl` | 引用含空格的邮箱名并组成一行 | `A1 SELECT "Project Notes"` |

## 按输入层次解析

`Imap.responseParse` 接收不带 CRLF 的一行。检查 `Kind` 区分带标签、未标记和继续响应。检查 `Status` 识别 OK、NO、BAD 等状态。比如 `A1 NO denied` 是合法响应，状态是 `XIMAP_STATUS_NO`。

- `literalParse` 检查整行末尾。标记为 `~{12+}` 时，后续数据有 12 字节，支持二进制且无需等待继续响应。
- `codeParse` 检查状态后的文本。传入 `[UIDNEXT 7] ready` 时，`Name`、`Arguments`、`Text` 分别指向 UIDNEXT、7、ready。
- `numberParse` 检查未标记响应的文本，例如 `23 EXISTS`。数字用无符号 64 位整数表示。

后三个函数返回状态和结果。导入 `xmail` 后，用 `XMAIL_NEXT_ITEM` 判断是否找到内容，`XMAIL_NEXT_END` 表示没有匹配项。格式错误和越界会抛出带上游诊断的 `Error`。

## 原始字节与游标

解析函数接受 `bytes`、`Buffer` 或 `string`。`ByteRange` 按本次输入记录字节偏移和长度，输入由调用方保管。比如解析 `+` 时，`Tag.Present` 为假，`Text.Present` 为真且 `Text.Size` 为零。示例使用 ASCII 方便按下标切片，解析含多字节字符的回复时要保留原始字节。

`atomCursorInit` 和 `atomNext` 用于遍历由空格分隔的词。游标只保存位置和结束标志，每次都传入同一份未修改的输入。错误不会改变旧游标。初次读到 END 时也应保存新游标。`capability` 对未知能力返回零。

## 组装命令

`atomValid` 检查单个词，`sequenceSetValid` 检查序号集合，例如 `1,3:9,*`。`quote` 转义双引号和反斜杠，对控制字符报错。`command` 接受标签、命令、可选参数和行长限制。默认上限为 65536 字节，包含末尾的 CRLF。字节串参数可保留非 UTF-8 内容。两个函数的返回值均由语言管理。

## 开发验收

在新的隔离安装目录先执行 `tools/stage_xmail_native.py`，再执行 `tools/stage_ximap_native.py`。两条命令共用 `--sdk`、`--host-include`、`--xrt`、`--package-root`，分别指定新的 `--out` 目录。保留原有运行树。

- `tools/check_ximap.py --xl <编译器> --xrt <XRT仓库> --out <新目录>` 运行安装包测试。加 `--source` 可测试源码。
- `tools/check_ximap_host.py` 使用相同参数和新的输出目录，在静态和动态模式分别运行上游测试。
- `tools/check_ximap_bench.py --xl <编译器> --linkage static --pairs 11 --warm 1000 --out <新目录>` 运行同库手写 C 对照。动态模式改用 `--linkage dynamic` 和新的输出目录。

当前离线候选映射 11 个函数。写入外部缓冲区的 `xrtImapQuoteWrite` 和 `xrtImapCommandWrite` 仅在原生层可用。结构化数据、邮件正文和网络客户端等接口仍待接入。
