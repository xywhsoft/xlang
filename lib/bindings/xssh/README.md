# xssh 线格式

这个候选包采用 XRT 的 xssh 合并头。原生层含 586 个公开函数，当前面向 xlang 的接口覆盖 WIRE 的 31 个函数。其他模块仍在接入。只需本机数据即可运行以下示例。

| 顺序 | 运行命令 | 观察结果 |
| --- | --- | --- |
| 1 | `xl run examples/name_choice.xl` | `blue` 是按首选列表顺序找到的第一个共同名称 |
| 2 | `xl run examples/banner_retry.xl` | `8 12 22` 分别是起点、长度和包含换行的总消费量 |
| 3 | `xl run examples/wire_roundtrip.xl` | `42 5 3` 分别是标记、正文起点和长度，NUL 保留在正文里 |
| 4 | `xl run examples/signed_integer.xl` | `2` 是 −129 编码后的补码字节数，长度前缀另占四字节 |

安装匹配的包后进入其目录执行命令。在源码目录试用时把 `XLANG_PACKAGE_PATH` 设为仓库的 `lib/bindings` 绝对路径。

## 读写游标

`WireReader` 在每次调用时借用 `bytes` 或 `Buffer`。`WireWriter` 把 `Buffer` 的当前长度作为容量，先调用 `resize` 准备空间。两者的 `init` 返回原生布尔值和初始位置。省略位置时默认从零开始。每次读写把原生状态码放在首位，把下一位置放在末位。检查 `XSSH_OK` 后再使用输出字段。空间不足会返回 `XSSH_ERROR_SPACE`。输入不足会返回 `XSSH_NEED_MORE`，保留已有字节并从返回的原位置重试。

`WireRange.Offset` 和 `Size` 是从零开始的字节位置和长度。范围对应本次输入，名称匹配时对应首选列表。它不持有缓冲区或指针。保留原始数据直到读完，修改内容或缩短缓冲区后需要重新解析。整数读取给出编码区段，带符号读取还返回负号标志。写入整数时传入绝对值的大端字节串。

`reserveInputs` 检查给定输出长度和一组不可变输入，默认计数 −1 选择全部元素，非负计数取可用前缀，超过实际长度会截短，其他负数引发语言错误。编译器在调用期间构造描述数组，失败时释放已持有的输入。普通读写只重建栈上的借用记录，将输出位置和范围作为标量或值记录返回。代码中的字节字面量、转换、数组和 `toBytes()` 可能另有开销。

## 验收

`test/` 分别验证原生向量、截断和失败回滚、名称、标识行、整数规范及分配失败。`bench/` 使用相同的原生实现做手写 C 对照。验收入口见仓库中的 `tools/check_xssh.py`、`tools/check_xssh_host.py` 和 `tools/check_xssh_bench.py`。
