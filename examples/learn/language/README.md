# 语言特性

[返回学习入口](../README.md)

从 Windows 原版材料过来时，可用[原版教程对照](legacy-topics.md)或[语言速查范例对照](quick-reference-topics.md)找到对应的短课。按功能查找旧回归脚本时，见[Windows 功能套件对照](regression-topics.md)和 [Linux 功能套件对照](regression-linux.md)。

## 开始写程序

第一次学习请按这里的链接顺序阅读。文件编号用于定位源码，后来补入的小练习会穿插在原有课程之间。

### 打印和更新库存

先运行一行输出。再从库存 2 件开始，进货 3 件，看看同一个变量如何保存新值。

- [打印第一行](01-start/01_hello.xl)
- [声明和更新变量](01-start/02_variables.xl)
- [用换行或分号分隔独立语句](01-start/15_separate_statements.xl)
- [在块注释中保留另一段注释](01-start/16_nest_block_comments.xl)
- [用复合赋值记录进货和售出](01-start/20_update_stock.xl)
- [把变量的值填进字符串](01-start/21_print_stock.xl)
- [推断局部变量类型](01-start/03_type_inference.xl)
- [用 const 固定一个值](01-start/04_constants.xl)
- [用大小写区分标识符](01-start/07_identifier_case.xl)
- [用中文写变量名](01-start/12_unicode_identifier.xl)

### 写出不同类型的值

先比较两种写法的输出，再尝试改变数值或文字。最后一课把金额比较的结果存入布尔变量，下一节用它决定运费。

- [在字符串里写引号和反斜杠](01-start/24_escape_quotes.xl)
- [保留字符串里的反斜杠](01-start/09_raw_string.xl)
- [在字符串里保留源码中的换行](01-start/13_multiline_string.xl)
- [显式把整数文本转换成整数](01-start/05_convert_text.xl)
- [用小数和科学计数法表示同一个量](01-start/22_scientific_notation.xl)
- [用比较得到布尔值](01-start/23_compare_amount.xl)

## 控制流

### 根据条件做决定

从 50 元的免运费门槛开始。先让程序选择一段代码，再选择一个值，最后组合两个条件。

- [按条件选择分支](02-control/01_if_else.xl)
- [按顺序选择多个条件](02-control/04_elseif.xl)
- [用条件表达式选择一个值](02-control/10_select_value.xl)
- [用 and 和 or 组合条件](02-control/18_combine_conditions.xl)
- [用短路条件避免除零](02-control/08_short_circuit.xl)

### 一次处理一项

先看循环每次取到的值，再累加、改变步长、对照索引。读到两层循环时，可以在纸上画出三行三列，划掉没访问的位置。

- [用 range 从零开始计数](02-control/14_count_with_range.xl)
- [用 range 重复累加](02-control/02_for_range.xl)
- [给 range 指定步长](02-control/15_range_step.xl)
- [区分循环的索引和取到的值](02-control/16_range_index.xl)
- [在条件成立时重复](02-control/03_while.xl)
- [先执行循环体再判断条件](02-control/07_post_test_loop.xl)
- [用余数判断能否平分](02-control/17_remainder.xl)
- [跳过不需要处理的循环项](02-control/05_continue.xl)
- [在找到目标时结束循环](02-control/06_break.xl)
- [找到坐标后结束两层循环](02-control/11_break_two_loops.xl)
- [从内层循环继续下一行](02-control/12_continue_outer_loop.xl)

### 选读：其他类型和字面量

接着学习主线时，可直接进入[函数](#函数)。想给类型起别名、在同一个变量里换用不同类型的值，或写固定日期时，再读下面几课。

- [用 typedef 给类型起别名](01-start/11_type_alias.xl)
- [用 var 保存不同类型的值](01-start/10_dynamic_value.xl)
- [用日期字面量表示固定日历日期](01-start/17_write_date_literal.xl)
- [用时刻字面量表示钟面时间](01-start/18_write_clock_literal.xl)
- [把日期与时刻写在同一个字面量](01-start/19_write_datetime_literal.xl)

### 选读：二进制和位运算

先看二进制的每一位，再用其中一位表示一项权限。

- [用不同进制写同一个整数](01-start/08_number_bases.xl)
- [用按位或合并标志，用按位与检查标志](02-control/20_combine_flags.xl)
- [用掩码观察取反后的低四位](02-control/19_invert_bits.xl)
- [用位运算读取和清除标志](02-control/09_bit_flags.xl)
- [用位移定位要切换的开关](02-control/13_toggle_one_bit.xl)

## 函数

### 从调用到返回

先让函数打印状态，再给它一件商品。接下来把计算和打印分开，练习把返回值用在下一个表达式里。

- [定义并调用一个无参函数](03-functions/17_first_call.xl)
- [让每次调用显示不同的值](03-functions/18_one_argument.xl)
- [由函数返回一个值](03-functions/01_return_value.xl)
- [先保存返回值再计算](03-functions/19_reuse_result.xl)
- [用 return 提前结束一次调用](03-functions/20_return_early.xl)

### 参数和返回值

一次只改变一种调用方式。先看可以少写哪些参数，再看怎样给实参命名，最后观察多个返回值的顺序。

- [为函数参数提供默认值](03-functions/02_default_parameter.xl)
- [给调用参数加上名字](03-functions/03_named_arguments.xl)
- [接收两个返回值](03-functions/04_multiple_returns.xl)
- [只接收需要的返回值](03-functions/21_ignore_one_result.xl)
- [按参数类型选择函数重载](03-functions/07_overload.xl)

## 容器

### 数组与循环

先按下标读一项，再依次读完所有项。把循环搬进函数以后，试着给它一份空清单。

- [按下标读取数组](04-data/01_array_index.xl)
- [用下标修改一个数组元素](04-data/19_update_element.xl)
- [从空数组开始追加](04-data/20_append_to_array.xl)
- [遍历数组的值](04-data/04_iterate_array.xl)
- [同时读取下标和元素](04-data/21_index_and_item.xl)
- [把数组传给函数进行汇总](03-functions/25_sum_an_array.xl)
- [判断数组中是否含有指定值](04-data/11_find_array_value.xl)
- [用 in 检查字符串是否包含连续子串](04-data/16_find_substring.xl)
- [插入数组元素并取走末尾元素](04-data/15_edit_array_contents.xl)
- [比较共享数组和独立副本](04-data/22_copy_before_editing.xl)
- [拼接数组并保留原有两份清单](04-data/23_join_arrays.xl)

### 用商品名查库存

从查一个商品开始，再问库存为零和缺少记录有什么区别。最后把订单里的同名商品逐项计数。

- [用键查找字典中的值](04-data/05_dict_keys.xl)
- [区分缺少商品和库存为零](04-data/24_check_before_reading.xl)
- [新增一项库存并更新已有项](04-data/25_add_and_update_keys.xl)
- [遍历字典条目的键和值](04-data/08_iterate_dict.xl)
- [边遍历订单边累计商品数量](04-data/26_count_orders.xl)

### 集合与稀疏列表

关心某个编号有没有出现时可以用集合。需要给不连续的编号各保存一个值时，试试稀疏列表。

- [用集合判断成员是否存在](04-data/06_set_membership.xl)
- [取两个集合的交集](04-data/12_intersect_sets.xl)
- [合并两份名单，再找出缺席者](04-data/28_union_and_difference.xl)
- [找出只在一份名单上的编号](04-data/29_symmetric_difference.xl)
- [保留列表中不连续的索引](04-data/07_sparse_list.xl)
- [遍历稀疏列表实际存放的下标](04-data/30_sparse_indices.xl)

## 程序入口与参数

先看普通函数怎样接收不定数量的参数。然后回到 main，比较调用者传入的值和程序启动时收到的参数。可用命令行课里省略名字的练习复习提前返回。

- [向函数传入可变数量的值](03-functions/08_variadic.xl)
- [接收不定数量的命名实参](03-functions/10_named_variadic.xl)
- [观察顶层语句先于 main 执行](01-start/14_top_level_before_main.xl)
- [从命令行读取一个参数](01-start/06_command_line.xl)

## 函数值与泛型

### 从函数变量到闭包

先用同一个变量调用两次函数，再让另一个函数接收它。写匿名函数时，先只用它自己的参数，再读取外层变量。

- [把一个函数保存到变量里](03-functions/22_store_a_function.xl)
- [把函数当作参数传递](03-functions/09_function_value.xl)
- [用表达式写一个匿名函数](03-functions/23_anonymous_expression.xl)
- [让函数读取外层局部变量](03-functions/05_closure.xl)
- [在匿名函数里写完整分支](03-functions/11_block_function.xl)
- [保存一次返回两个值的函数](03-functions/24_store_multiple_returns.xl)
- [从同签名数组中依次取出函数](03-functions/15_apply_functions_from_an_array.xl)

### 让函数适用于多种类型

从一个类型参数开始，再把两个参数分别交给编译器推断。最后看看类型约束和重载怎样影响调用。

- [给函数传入类型参数](03-functions/06_generic_function.xl)
- [从两个实参分别推断类型](03-functions/12_two_type_parameters.xl)
- [用可比较约束选择较大的值](03-functions/14_compare_constrained_types.xl)
- [比较具体重载和泛型重载的选择](03-functions/16_select_concrete_over_generic.xl)

## 类型、可空值与精确金额

根据单个值的语义选择类型。

- [为可空值提供默认值](04-data/02_nullable_default.xl)
- [判空后把值传给非空参数](04-data/18_narrow_nullable_input.xl)
- [只给 null 值赋一个默认值](04-data/09_fill_null.xl)
- [用安全索引为缺失元素提供默认值](04-data/10_safe_index.xl)
- [读取缺失键时给出备用数量](04-data/27_fallback_quantity.xl)
- [用 currency 精确累加金额](04-data/03_currency.xl)
- [检查并取出动态值中的整数](04-data/13_check_dynamic_type.xl)
- [把有类型的数组放入动态值](04-data/17_box_typed_array.xl)
- [把字典放进动态值后按键读取](04-data/31_box_a_dict.xl)
- [把集合放进动态值后检查成员](04-data/32_box_a_set.xl)
- [把稀疏列表放进动态值后读回原下标](04-data/33_box_a_list.xl)
- [将函数保存在动态值中并调用](03-functions/13_dynamic_callable.xl)
- [通过不同字段写入同一份 union 存储](04-data/14_choose_union_field.xl)

## 错误处理

在输入边界抛出有类型的错误并处理它。`catch 类型 变量` 匹配指定类别及其子类。用 `catch 变量` 接收任意异常时，将这个分支放在分类分支之后。

- [捕捉输入验证错误](05-errors/01_catch_value_error.xl)
- [通过父类捕捉具体的错误](05-errors/03_catch_error_category.xl)
- [读取任意捕获到的异常种类和消息](05-errors/04_inspect_any_caught_error.xl)
- [先分类处理，再接收其余异常](05-errors/05_handle_specific_errors_before_a_fallback.xl)
- [观察 finally 和错误捕捉的执行顺序](05-errors/02_run_finally.xl)

## 对象、协议与枚举

构造对象并使用方法，再学习不同类型共享契约以及对象的生命周期。

- [用构造函数设置对象字段](06-objects/01_constructor.xl)
- [在对象方法中读写字段](06-objects/02_method.xl)
- [用 get 和 let 读写属性](06-objects/10_read_write_property.xl)
- [用静态字段保存类共享的值](06-objects/11_share_static_field.xl)
- [在子类构造时初始化基类](06-objects/05_inheritance.xl)
- [在子类中读取受保护字段](06-objects/12_read_protected_field.xl)
- [通过基类参数调用重写后的方法](06-objects/13_dispatch_virtual_method.xl)
- [用协议接受不同类型](06-objects/03_protocol.xl)
- [运行时给对象增加具名字段](06-objects/16_add_dynamic_field.xl)
- [用加法协议返回新对象](06-objects/17_add_to_stock_value.xl)
- [按下标类型选择索引方法](06-objects/18_overload_index_by_type.xl)
- [匹配枚举并读取携带的值](06-objects/04_match_enum.xl)
- [在穷尽的匹配中为每条路径赋值](06-objects/23_assign_through_exhaustive_match.xl)
- [用同一个类定义保存不同类型的值](06-objects/07_generic_class.xl)
- [让 for 遍历泛型对象](06-objects/19_iterate_generic_pair.xl)
- [从两个变量修改同一个对象](06-objects/14_share_object_reference.xl)
- [对照浅复制和深复制的嵌套值](06-objects/15_copy_and_clone_nested_values.xl)
- [在对象可能为空时读取字段](06-objects/09_safe_member.xl)
- [在最后一个引用离开作用域时析构](06-objects/08_destroy_scope.xl)
- [观察子类和基类的析构顺序](06-objects/24_release_base_and_derived.xl)
- [观察弱引用的对象是否还在](06-objects/06_weak_reference.xl)

## 对象持久化

先把嵌套对象写成 JSON 并按类型还原，再调整各字段的持久化规则。

- [把 JSON 还原为含嵌套字段的对象](06-objects/20_round_trip_typed_record.xl)
- [重命名和跳过 JSON 字段](06-objects/21_rename_and_skip_json_fields.xl)
- [为 JSON 和 XLON 分别指定字段名](06-objects/22_name_fields_by_format.xl)

## 组织和说明代码

先导入同目录模块导出的函数，再给函数声明写文档。

- [从同目录的模块导入函数](07-modules/01_import_function.xl)
- [用文档块说明函数、参数和返回值](07-modules/02_document_function.xl)
- [在文档块中写一个可运行的调用](07-modules/03_document_a_call.xl)

## 与 C 混编

从一个只接收和返回 C 整数的小函数开始，再练习可变参数、句柄和返回值的所有权。

- [调用同目录的 C 函数](08-interop/01_call_c.xl)
- [给 C 函数传递原生可变参数](08-interop/05_pass_c_variadic_arguments.xl)
- [把借用的 C 句柄传回原生函数](08-interop/06_read_c_handle.xl)
- [用标签区分 xlang 指针类型](08-interop/08_distinguish_pointer_tags.xl)
- [将 C 文本的所有权转交给 xlang](08-interop/07_take_owned_c_text.xl)
- [从 C 使用 xlang 共享库](08-interop/README.md)

在 0.6.2 中，C 外部声明使用普通 `point` 传递 `void*`。在 xlang 函数之间传递指针时，可以用 `point<Tag>` 检查标签类型。

## 异步计算

先等待一个异步函数的结果，再调度普通函数并处理异步错误。

- [等待异步函数返回结果](09-async/01_await_value.xl)
- [调度普通函数并等待结果](09-async/02_spawn_function.xl)
- [捕捉 await 传播的错误](09-async/03_catch_await_error.xl)
- [逐项等待异步生成器的结果](09-async/04_read_async_generator.xl)

接下来可以练[标准库并发](../stdlib/README.md#并发)，学习线程之间的共享状态、结果交接和取消。
