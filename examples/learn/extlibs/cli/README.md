# CLI 参数声明、解析与用法

使用 Windows 或 Linux x64 发行目录中的 xlang 0.6.2 和 CLI 1.0.0（ABI 1）。先运行使用固定数组的课程，再按课首命令向脚本传参。 [启动命令](../../README.md#开始运行)

## 从选项到位置参数

1. [读取一个命名选项](01_named_option.xl)
1. [组合多个短旗标](03_parse_a_bundle_of_short_flags.xl)
1. [读取紧跟短选项的 UTF-8 路径](04_read_a_value_attached_to_a_short_option.xl)
1. [让显式空字符串覆盖默认值](05_allow_an_explicit_empty_value_to_override_a_default.xl)
1. [读取重复选项的最后一个值](06_read_the_last_value_of_a_repeated_option.xl)
1. [保留分隔符后的带横线参数](07_keep_dashed_arguments_after_the_option_separator.xl)

`cli.parse` 对传入数组逐项解析。用 `--` 结束选项后，其余参数可以进入命名的位置参数或 `rest`。

## 错误与用法文本

1. [判断未知选项](02_reject_option.xl)
1. [从首个错误处停止解析](08_report_the_first_bad_argument_and_stop.xl)
1. [区分参数错误和声明错误](09_distinguish_an_invalid_spec_from_a_bad_argument.xl)
1. [用同一份声明生成帮助](10_generate_usage_from_an_option_spec.xl)

用户输入错误通过 `ok` 和 `error` 返回。声明冲突会抛出 `ValueError`。`cli.usage` 可用同一份声明列出支持的参数。

## 脚本与宿主参数

1. [读取启动命令传给脚本的参数](11_parse_the_arguments_passed_to_a_script.xl)
1. [从宿主进程参数取得程序名](12_read_the_program_name_from_host_arguments.xl)

用 `xl run ... -- ...` 把参数传给脚本，脚本入口的 `arg[0]` 之后是用户参数。`cli.parseOs` 读取整个 `os.args()`，含宿主的 `argv[0]`。同一份源码交给 `xl run` 和编成独立程序时，宿主会改变。

包内 `extlibs/cli/examples/` 的三个程序组合多种声明和输入，便于核对较长的命令行。 [Windows 原版对照](../legacy-topics.md) · [Linux 原版对照](../legacy-linux.md)
