# TOML 配置、日期时间和文件往返

使用 Windows x64 发布目录中的 TOML 1.0.0（ABI 1）。本章在 xlang 0.8.0 上验证。按[启动命令](../../README.md#开始运行)运行示例，文件课需要可写的临时目录。

## 字段和表

先从一个整数开始，接着加入商品名称。用一对方括号声明一个表，用两对方括号向表数组增加一条记录。第 16 课把两项库存相加，可以和[库存小项目](../../stdlib/12-inventory/README.md)比较。

- [读取 TOML 中的数字键值](01_read_integer.xl)
- [区分 TOML 字符串和整数](14_read_name.xl)
- [读取 TOML 表中的子字段](02_read_table.xl)
- [按位置读取配置中的两个名称](15_read_list.xl)
- [从两个同名的表中读取库存](16_read_rows.xl)
- [改动一个字段并读回生成的文本](17_edit_setting.xl)

## 日期、时间和偏移量

### 先看一天中的时刻

将没有日期的开门时间和指定日期的活动分开。第 18 课只给出时和分，接着用第 5 课读出更精细的微秒。

- [读取本地日期及其年月日](03_read_a_toml_local_date.xl)
- [处理非闰年的二月二十九日](04_handle_an_invalid_day_when_constructing_a_date.xl)
- [从时和分构造本地时间](18_local_clock.xl)
- [读出本地时间的微秒分量](05_read_microseconds_from_a_local_time.xl)
- [把日期和开门时间组合为本地日期时间](19_local_stamp.xl)
- [识别不带时差的本地日期时间](06_recognize_a_local_date_time.xl)

### 加入相对 UTC 的偏移量

同样的本地时间可以配上不同的偏移量。`dateTimePart` 的下标从 0 到 7 分别是年、月、日、时、分、秒、微秒和偏移分钟。可以查阅 [TOML 日期时间规范](https://toml.io/en/v1.0.0#offset-date-time)。

- [将八小时的偏移量换算成分钟](20_stamp_offset.xl)
- [把日期时间的偏移量读成分钟](07_read_an_offset_date_time_in_minutes.xl)

### 写出前后核对类型

试着将日期用引号包起来，再观察类型编号。缺少类型检查时，看起来相同的日期和文字容易混淆。

- [区分日期值和含年月日字段的表](09_distinguish_a_date_from_a_table_with_similar_fields.xl)
- [对照引号内的文字和四种日期时间值](21_datetime_types.xl)
- [将构造出的日期写成 TOML 并读回](08_preserve_a_constructed_date_through_toml_text.xl)
- [把四种日期时间一起写出并按类型读回](22_datetime_round_trip.xl)

## 诊断、限额和文件保存

先观察缺少字段值的诊断，再对照内容合法但超出上限的输入。第 23 课故意漏写第二行的值，诊断报告行号为 2，偏移量为 0。定位时应优先采用已提供的行号。

- [从解析诊断取得错误行](10_find_the_line_of_a_toml_parse_error.xl)
- [在重试前保留错误编号和定位信息](23_error_position.xl)
- [区分输入大小超限和配置语法错误](24_input_limit.xl)
- [输出超限后复用同一份 TOML 文档](11_limit_toml_output_then_retry_with_the_same_document.xl)
- [保存配置后从文件读回时差](12_save_a_toml_file_and_load_its_date_time.xl)
- [保存超限时保留已有 TOML 文件](13_keep_an_existing_toml_file_after_an_output_limit.xl)

解析失败后先读 `errorLine()` 和 `errorColumn()`，再做下一次 TOML 操作。本课的诊断返回第 2 行，列号为 0，表示未提供列位置。写出课以 `toml.parse()` 返回的文档为根，可在其中加入构造出的日期值。当前发布包直接写出 XLang 字面量字典时会报告 `TypeError`。

包内的 `extlibs/toml/examples/calendar_guard.xl` 校验日历边界，`output_limit.xl` 展示限额不足后的重试。 [Windows 原版范例对照](../legacy-topics.md)
