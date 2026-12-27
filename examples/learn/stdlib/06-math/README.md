# 数值计算

[返回标准库路线](../README.md#数值计算)

按下列顺序练习。先猜输出，再运行，最后只改一个输入。课中常用 `float.format(value, ".2")` 把结果显示到小数点后两位，后续计算仍可用原值。

## 数量、方向和范围

- [把位移拆成方向和步数](16_step_direction.xl)
- [用最高温和最低温求温差](17_temperature_span.xl)
- [只计算未完成的差额](19_shortfall.xl)
- [把设置值限制在有效范围内](06_clamp_range.xl)
- [一次求出整组数和剩余量](02_divide_into_groups.xl)
- [向上取整为余下的物品留一个箱子](18_finish_packing.xl)
- [检查负数整除后的余数](24_signed_division.xl)
- [检查件数是否落在允许误差内](20_integer_tolerance.xl)

自己试试，假设每箱能装 6 件，装 19 件时会有几个满箱？需要准备几个箱子？用整数商和向上取整分别验证。

## 怎样取整

先比较负数的两种取整方向，再判断余下的小数部分应从哪个整数算起。

- [比较向下取整与朝零截断](04_floor_and_truncate.xl)
- [求负坐标在单位格内的位置](21_fraction_in_cell.xl)
- [把负数拆成带符号的小数部分和整数部分](22_signed_parts.xl)
- [观察正负中点的舍入规则](05_round_halves.xl)
- [用余数计算本圈已经跑了多远](23_lap_progress.xl)

## 从文本得到数字

先试一次合法输入，再把单位也写进输入行。看懂成功标志之后，才需要考虑进制和不同宽度的整数。

- [将十进制件数读成整数](49_read_quantity.xl)
- [区分零库存和无法解析的输入](50_check_quantity.xl)
- [按不同进制读写同一组数字](51_choose_base.xl)
- [按需接受空白、分隔符和进制前缀](52_parse_flags.xl)
- [为整数加符号、前缀和分组](53_integer_display.xl)
- [把小数写回文本再读回数值](58_float_text.xl)

### 按取值范围选整数

用颜色通道练习 8 位整数即可。其余几课按需选读，比较位宽增加时能容纳的值。

- [按 8 位无符号整数的范围解析文本](03_parse_bounded_integer.xl)
- [比较 8 位有符号数和无符号数](54_signed_byte.xl)
- [先扩大整数位宽再处理最小负数](25_widen_before_abs.xl)
- [将 16 位温度偏移和样本编号分开读取](55_read_sensor_fields.xl)
- [为超过有符号 32 位上限的计数选择类型](56_read_large_count.xl)
- [让 64 位编号以文本形式往返](57_preserve_large_ids.xl)
- [只解析约定长度的数字字段](60_numeric_fields.xl)

## 定点金额

从两笔金额相加开始，再学习找零、退款和打折。最后比较同一购物篮两种结算顺序造成的一分钱差额。

- [用定点数相加两笔金额](61_currency_literal.xl)
- [从价签文本读取定点金额](79_price_text.xl)
- [按行读入商品单价并合计](80_order_lines.xl)
- [从付款金额中减去商品小计](62_change_due.xl)
- [区分流水方向和退款金额](63_refund.xl)
- [先打折再把应付金额舍入到分](64_discount.xl)
- [为恰好半分的差额选择舍入规则](65_half_cent.xl)
- [比较负金额取整时的方向](66_whole_units.xl)
- [提示金额的小数位数超限](67_reject_extra_digits.xl)
- [汇总购物篮并比较两种结算顺序](68_basket_total.xl)

已经有美分、日元等整数金额时，可以选读 Windows 扩展库的[按最小货币单位结算](../../extlibs/money/README.md)。比较两处输入时，先确认 100 表示一百个货币单位还是一百个最小单位。

## 核对测量数据

输入可能超出类型范围，测量结果也可能带误差。先检查输入，再决定允许差多少。

- [算出两次读数的绝对差](26_measurement_error.xl)
- [在零附近比较绝对误差](07_absolute_tolerance.xl)
- [按测量值的大小比较相对误差](08_relative_tolerance.xl)
- [区分无穷大与无法比较的读数](40_classify_invalid.xl)
- [拒绝文本中的非有限读数](59_special_readings.xl)
- [过滤无穷大和 NaN](11_filter_non_finite.xl)

## 边长、距离和角度

从正方形、正方体过渡到斜坡。三角函数接收弧度，题目给出度数时先换算。

- [计算非负数的平方根](01_square_root.xl)
- [从边长算体积再求回边长](27_volume_and_side.xl)
- [根据两个垂直位移求直线距离](10_distance_from_offsets.xl)
- [将半圈和整圈换算成角度](32_turns_and_degrees.xl)
- [把角度换成弧度后计算投影](09_angle_in_radians.xl)
- [计算斜坡的水平跨度和坡度](33_ramp_length.xl)
- [从三角形的边长比例求锐角](34_recover_angle.xl)
- [根据两个方向的位移判断象限](35_heading.xl)

### 综合练习

[核对测量距离](15_check_measured_distance.xl)接受东向位移、北向位移和参考距离三个参数。用 `-- 3 4 5.02` 运行，将看到 `distance=5.00` 和 `within tolerance=true`。程序用未舍入的距离比较 0.05 的绝对容差，超限以状态 1 退出，参数无效或距离溢出以状态 2 退出。

## 指数和对数

先看组合数翻倍，再比较以 10 和自然常数为底的增长。最后考虑变化量接近零的情形。

- [由位数估算不同组合的数量](28_bit_patterns.xl)
- [由增长倍数求十进制数量级](29_growth_factor.xl)
- [用自然指数和对数换算增长量](30_continuous_growth.xl)
- [保留接近零的微小变化](31_small_growth.xl)

## 可复现的随机数

先检查抽样是否落在约定范围内。实际抽到的值会变化，程序输出的范围判断应该始终成立。

- [为数组选择一个合法下标](69_random_index.xl)
- [检查抽样值的上下界](70_random_fraction.xl)
- [限制模拟标签的长度和字符集](72_random_labels.xl)

### 重放抽样与洗牌

先重设共享序列的种子。需要让两次模拟互不影响时，再分别创建 `Random` 实例。重放同一次实验需要相同的种子、序列编号和读取顺序。

- [重设种子并按原顺序读取两种宽度的值](71_reseed_sequence.xl)
- [重放一次数组洗牌](73_repeat_shuffle.xl)
- [用同一种子复现随机数序列](13_replay_random_sequence.xl)
- [对照半开和闭区间的右端点](14_compare_random_ranges.xl)
- [分别重放两条模拟序列](74_random_streams.xl)
- [重现分组标签和出场顺序](75_random_groups.xl)

### 随机字节

先区分新建字节串和改写缓冲区，再复核重排的结果。固定种子只适合需要重放的实验。

- [读取新字节串或填充已分配的空间](76_random_bytes.xl)
- [重排缓冲区内的字节](77_shuffle_buffer.xl)
- [用独立生成器复核填充和重排](78_replay_buffer.xl)

## 选读 · 浮点运算与边界

想知道为什么比较误差要保留原值，可以先看相邻浮点数。后几课再观察符号、指数和舍入方式。

- [找出恰好低于上限的相邻浮点数](43_adjacent_values.xl)
- [检查零的符号位](42_signed_zero.xl)
- [取两个读数中可用的最小值和最大值](41_best_available.xl)
- [区分零、正规数与次正规数](44_tiny_values.xl)
- [按二的幂缩放并读取数量级](45_binary_scale.xl)
- [把浮点数拆成系数和二的指数](12_split_float_into_parts.xl)
- [用一次乘加把摄氏度换成华氏度](36_linear_conversion.xl)
- [比较默认浮点舍入模式和中点远离零](37_rounding_mode.xl)
- [比较从上一个整圈和最近整圈算起的偏差](38_nearest_turn.xl)
- [同时读取角度偏差与最近的直角编号](39_quarter_turn.xl)

## 选读 · 特殊函数

- [用双曲函数和反函数还原输入](46_hyperbolic_inverse.xl)
- [比较误差函数和余误差函数](47_error_function.xl)
- [用伽马函数计算小整数的阶乘](48_factorial.xl)
