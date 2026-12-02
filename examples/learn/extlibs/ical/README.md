# iCalendar 日历与待办

需要 Windows 或 Linux 发布目录中的 iCalendar 1.0.0（ABI 1）。保存文件一课需要可写临时目录。所有样本都可离线运行。 [启动命令](../../README.md#开始运行)

## 从文本到日历

1. [读出折行的事件标题](01_read_folded_summary.xl)
2. [生成事件并读回 UTC 开始时间](02_build_event.xl)
3. [往返含逗号和换行的文本属性](03_round_trip_text_escapes.xl)
4. [按 UTF-8 字节检查物理折行](04_check_utf8_line_folding.xl)

## 日期、待办与重复属性

1. [生成全天事件并读回不含当天的结束日期](05_build_an_all_day_event.xl)
2. [读取本地钟面时间和时区标识](06_read_a_time_zone_identifier.xl)
3. [生成带截止时间的待办](07_build_a_task_with_a_due_date.xl)
4. [读回重复规则的文本](08_preserve_a_recurrence_rule.xl)
5. [读取一条分类属性的原文](09_read_categories_as_text.xl)
6. [按顺序读出多条分类属性](10_read_repeated_category_properties.xl)
7. [区分事件说明与提醒说明](11_keep_an_alarm_separate_from_its_event.xl)

`ical` 映射事件和待办的常用字段。日期、时区标识和重复规则以字符串读回。解析后的对象可以用来提取日程字段。需要完整保存原日历时，保留输入文本，其中可能还有时区定义、提醒及其他未映射数据。格式约定见 [RFC 5545](https://www.rfc-editor.org/rfc/rfc5545.html)。

## 处理错误和保存结果

1. [发现组件关闭行不匹配](12_detect_a_mismatched_component_end.xl)
2. [补齐开始时间再生成日历](13_supply_a_missing_start_before_export.xl)
3. [按精确拼写设置日期参数](14_use_the_exact_date_parameter_key.xl)
4. [按日期选出当天开始的事件](15_list_events_starting_on_a_day.xl)
5. [保存并重新读取日历文件](16_save_and_reload_a_calendar_file.xl)

发布目录中的 `examples/extlibs/data_format/ical.xl` 一次往返中文事件、UTC 时间和重复规则。包内 `extlibs/ical/examples/folded_calendar.xl` 还比较了解析出的换行与重新写出的文本。两个原版都可以用参数指定输出文件。
