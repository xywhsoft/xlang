# TOML 字段、日期时间和文件往返

使用 Windows x64 发布目录的 xlang 0.6.2 和 TOML 1.0.0（ABI 1）。文件课需要可写的临时目录。按课首命令运行。 [启动命令](../../README.md#开始运行)

## 字段和表

1. [读取整数字段](01_read_integer.xl)
1. [读取嵌套表字段](02_read_table.xl)

## 日期、时间和偏移量

1. [读取本地日期及其年月日](03_read_a_toml_local_date.xl)
1. [处理非闰年的二月二十九日](04_handle_an_invalid_day_when_constructing_a_date.xl)
1. [读出本地时间的微秒分量](05_read_microseconds_from_a_local_time.xl)
1. [识别不带时差的本地日期时间](06_recognize_a_local_date_time.xl)
1. [把日期时间的偏移量读成分钟](07_read_an_offset_date_time_in_minutes.xl)
1. [将构造出的日期写成 TOML 并读回](08_preserve_a_constructed_date_through_toml_text.xl)
1. [区分日期值和含年月日字段的表](09_distinguish_a_date_from_a_table_with_similar_fields.xl)

本地日期、本地时间、本地日期时间和带偏移量的日期时间是不同的 TOML 值。`dateTimePart` 用 0 到 7 分别读取年、月、日、小时、分钟、秒、微秒和偏移分钟。 [TOML 1.0.0 规范](https://toml.io/en/v1.0.0#offset-date-time)

## 诊断、限额和文件保存

1. [从解析诊断取得错误行](10_find_the_line_of_a_toml_parse_error.xl)
1. [输出超限后复用同一份 TOML 文档](11_limit_toml_output_then_retry_with_the_same_document.xl)
1. [保存配置后从文件读回时差](12_save_a_toml_file_and_load_its_date_time.xl)
1. [保存超限时保留已有 TOML 文件](13_keep_an_existing_toml_file_after_an_output_limit.xl)

解析失败后先读 `errorLine()` 和 `errorColumn()`，再做下一次 TOML 操作。本课的诊断返回第 2 行，列号为 0，表示未提供列位置。写出课以 `toml.parse()` 返回的文档为根，可在其中加入构造出的日期值。当前发布包直接写出 XLang 字面量字典时会报告 `TypeError`。

包内的 `extlibs/toml/examples/calendar_guard.xl` 校验日历边界，`output_limit.xl` 展示限额不足后的重试。 [Windows 原版范例对照](../legacy-topics.md)
