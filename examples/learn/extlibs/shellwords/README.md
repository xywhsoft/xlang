# Shellwords 命令行参数文本

先识别参数边界，再把已有参数写成可往返的文本。本章所有示例只读写字符串，无需启动进程。需要 Windows 或 Linux 发布目录中的 Shellwords 1.0.0（ABI 1）。[启动命令](../../README.md#开始运行)

## 拆分参数

1. [保留引号中的空格与空参数](01_preserve_quoted_arguments.xl)
2. [将相邻的引号片段读成一个参数](03_merge_adjacent_quoted_fragments.xl)
3. [观察双引号内的反斜杠](04_read_backslashes_in_double_quotes.xl)
4. [折叠反斜杠加换行](05_fold_a_backslash_newline.xl)
5. [在引号未闭合后修正输入](06_recover_after_an_unclosed_quote.xl)
6. [把变量和管道符当作参数文本读取](09_read_shell_symbols_as_argument_text.xl)

## 序列化参数

1. [引用参数并验证拆回后的内容](02_round_trip_argument_text.xl)
2. [把参数数组写成一行 POSIX 参数文本](07_encode_each_argument_from_an_array.xl)
3. [给带空格和末尾反斜杠的 Windows CRT 参数加引号](08_quote_a_windows_crt_path.xl)

`quote` 和 `join` 写出 POSIX 风格参数。它们会引用 `MODE=tea` 这类在命令位置可能被识别为赋值的词，使其保留参数含义。`quoteWindows` 为使用 Microsoft C 运行库规则的 Windows 程序生成单个参数的编码，可以在 Linux 上观察同样的输出。

发布目录中的原版 `examples/extlibs/data_format/shellwords.xl` 把四个入口放在一个程序中。包内 `extlibs/shellwords/examples/` 还提供 `lexical_text.xl` 和 `command_plan.xl`，分别演示引号、转义与错误恢复，以及用带引号的参数构造一行程序调用文本。
