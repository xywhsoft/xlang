# 日期和时间

[返回标准库路线](../README.md#日期和时间)

先用 2024 年的二月练习。每次只改日期、时间或单位中的一项，便于判断变化来自哪里。遇到一次返回多个结果的函数，可回看[接收两个返回值](../../language/03-functions/04_multiple_returns.xl)。

## 从日历和钟面读数

- [用格式串显示日期](01_format_date.xl)
- [分别构造日历日期和钟面时间](07_date_and_clock.xl)
- [逐项读取年、月、日](08_read_date_fields.xl)
- [逐项读取时、分、秒](09_read_clock_fields.xl)
- [分离日期和从零点起算的毫秒数](10_midnight_and_elapsed.xl)

## 读入文本并检查日期

先读格式已知的合法输入，再试一遍不存在的日期。将闰年换成平年时，记得检查输入能否解析成功。

- [将时间文本解析为 time](02_parse_time.xl)
- [先判断日期能否解析](14_try_date.xl)
- [用指定格式读取并改写日期](15_custom_date_pattern.xl)
- [查星期几、年内序号和季度](11_calendar_position.xl)
- [算出二月和全年各有几天](12_leap_year.xl)

## 从一个日期推算下一个日期

从闰日出发，比较加一天、加一个月和加一年的结果。观察间隔时，先选择适合业务的单位。

- [在日历日期上加天数](03_add_days.xl)
- [判断两次取货是否同日、同月、同年](13_same_period.xl)
- [观察月末加一个月的结果](16_add_months_at_month_end.xl)
- [按年份和季度推进](17_add_years_and_quarters.xl)
- [将一年分别换算成年、季度和月](18_compare_period_lengths.xl)
- [从取货日推算两周后的日期](19_compare_weeks_and_days.xl)
- [按小时和分钟推迟发车时间](20_shift_hours_and_minutes.xl)
- [按秒和毫秒测量同一段间隔](21_compare_small_delays.xl)

## 划分时间段

日历范围会给出下一段的起点。统计二月的记录时，用“小于三月一日零点”判定结束，能包含二月最后一天的所有时刻。最后一课再看包含两个端点的判断。

- [区分月末当天与下月起点](22_month_boundaries.xl)
- [用下一年起点计算全年天数](23_year_boundaries.xl)
- [比较周一和周日开头的日历](24_choose_first_weekday.xl)
- [对照日历年与 ISO 周所属的年份](25_week_number.xl)
- [检查预约时段的端点与重叠](26_closed_intervals.xl)

## Unix 时间戳

先换算整秒，再把纪元前一毫秒和纪元起点作比较。负数表示早于 Unix 纪元。

- [用 Unix 秒数表示同一时刻](27_unix_seconds.xl)
- [区分 Unix 毫秒和秒内毫秒](04_unix_milliseconds.xl)
- [读懂纪元前一毫秒](28_before_epoch.xl)

## 固定时差与本地时间

同一个时刻可以用不同的钟面读数表示。固定时差由程序给出。本地时差由运行环境和日期共同决定。

- [用固定偏移构造并显示同一时刻](05_fixed_offset.xl)
- [按指定时差拆出日期和钟面字段](29_split_at_offset.xl)
- [保留输入文本里的时差和毫秒](30_read_offset_fields.xl)
- [使用运行地时区显示同一时刻](31_local_fields.xl)
- [还原本地钟面时间并指定重叠时段的选择](32_local_round_trip.xl)

## 在协议里交换日期

先读带时差和毫秒的 RFC 3339，再比较 HTTP 日期回读后的精度。每种格式都给出一节处理未知输入的练习。

- [写出并读回带时差的 RFC 3339 时间](33_exchange_rfc3339.xl)
- [检查带 Z 的时间戳](34_validate_rfc3339.xl)
- [比较 HTTP 日期与原始时刻的精度](35_exchange_http_date.xl)
- [读取可能损坏的 HTTP 日期](36_validate_http_date.xl)

## 取当前时间与等待

给记录标注时间时读日历时钟。关心一项工作用了多久时，选择单调时钟。最后一课把等待时长转为截止读数。

- [区分今天零点和读取时钟的时刻](37_today_and_now.xl)
- [用单调时钟测量短暂等待](38_measure_an_interval.xl)
- [用单调时钟等待毫秒截止点](06_monotonic_deadline.xl)
