# 原版语言教程对照

[返回语言路线](README.md)

左列是 Windows 发行目录 `examples/tutorial/` 中的原版课。中列给出当前学习入口，右列列出原版尚可参照的深入练习。

| 原版课 | 当前学习入口 | 原版中的深入练习 |
| --- | --- | --- |
| `01_entry_and_layout.xl` | [第一行程序](01-start/01_hello.xl)、[中文变量名](01-start/12_unicode_identifier.xl)、[分隔语句](01-start/15_separate_statements.xl)、[嵌套注释](01-start/16_nest_block_comments.xl)、[命令行参数](01-start/06_command_line.xl) | 组合观察 UTF-8 标识符、入口和源码布局。 |
| `02_variables_and_literals.xl` | [声明变量](01-start/02_variables.xl)、[类型推断](01-start/03_type_inference.xl)、[科学计数法](01-start/22_scientific_notation.xl)、[引号和反斜杠](01-start/24_escape_quotes.xl)、[数字进制](01-start/08_number_bases.xl)、[原始字符串](01-start/09_raw_string.xl)、[多行字符串](01-start/13_multiline_string.xl)、[日期](01-start/17_write_date_literal.xl)、[时刻](01-start/18_write_clock_literal.xl)、[日期与时刻](01-start/19_write_datetime_literal.xl) | 同时核对多种字面量和初值。 |
| `03_operators.xl` | [复合赋值](01-start/20_update_stock.xl)、[比较](01-start/23_compare_amount.xl)、[组合条件](02-control/18_combine_conditions.xl)、[按位取反](02-control/19_invert_bits.xl)、[短路](02-control/08_short_circuit.xl)、[条件表达式](02-control/10_select_value.xl)、[位标志](02-control/09_bit_flags.xl)、[位移和异或](02-control/13_toggle_one_bit.xl)、[数组成员判断](04-data/11_find_array_value.xl)、[子串判断](04-data/16_find_substring.xl)、[空赋值](04-data/09_fill_null.xl)、[安全索引](04-data/10_safe_index.xl) | 乘、除和取余的复合赋值。 |
| `04_control_flow.xl` | [分支](02-control/01_if_else.xl)、[范围循环](02-control/02_for_range.xl)、[步长](02-control/15_range_step.xl)、[索引和值](02-control/16_range_index.xl)、[后判断循环](02-control/07_post_test_loop.xl)、[退出一层](02-control/06_break.xl)、[退出两层](02-control/11_break_two_loops.xl)、[继续外层循环](02-control/12_continue_outer_loop.xl) | 把过滤和提前退出用在同一个循环里。 |
| `05_functions.xl` | [第一次调用](03-functions/17_first_call.xl)、[提前返回](03-functions/20_return_early.xl)、[多返回值](03-functions/04_multiple_returns.xl)、[忽略一个结果](03-functions/21_ignore_one_result.xl)、[重载](03-functions/07_overload.xl)、[命名实参](03-functions/03_named_arguments.xl) | 在一次调用链中组合多种参数形式。 |
| `06_function_values_and_closures.xl` | [函数变量](03-functions/22_store_a_function.xl)、[函数值](03-functions/09_function_value.xl)、[保留多返回值签名](03-functions/24_store_multiple_returns.xl)、[闭包](03-functions/05_closure.xl)、[块体匿名函数](03-functions/11_block_function.xl)、[函数数组](03-functions/15_apply_functions_from_an_array.xl)、[动态可调用值](03-functions/13_dynamic_callable.xl) | 在同一调用中组合函数参数、闭包和函数数组。 |
| `07_containers.xl` | [数组取值](04-data/01_array_index.xl)、[字典遍历](04-data/08_iterate_dict.xl)、[稀疏列表](04-data/07_sparse_list.xl)、[数组](04-data/17_box_typed_array.xl)、[字典](04-data/31_box_a_dict.xl)、[集合](04-data/32_box_a_set.xl)和[稀疏列表](04-data/33_box_a_list.xl)与动态值的转换 | 在同一程序里组合不同容器与动态值。 |
| `08_generics.xl` | [泛型函数](03-functions/06_generic_function.xl)、[两个类型参数](03-functions/12_two_type_parameters.xl)、[泛型类](06-objects/07_generic_class.xl)、[具体和泛型重载](03-functions/16_select_concrete_over_generic.xl) | 用类型别名构造泛型对象。 |
| `09_class_lifecycle.xl` | [构造](06-objects/01_constructor.xl)、[继承](06-objects/05_inheritance.xl)、[作用域析构](06-objects/08_destroy_scope.xl)、[继承链的析构](06-objects/24_release_base_and_derived.xl) | 在析构中记录基类对象的状态。 |
| `10_c_interop_and_native_class.xl` | [从 xlang 调用 C](08-interop/01_call_c.xl) | 原生类与资源的借用和拥有。 |
| `11_export_to_c.xl` | [从 C 使用 xlang 共享库](08-interop/README.md) | 使用现行 SDK 和 ABI 核验原版导出的调用。 |
| `12_errors_and_docs.xl` | [捕捉错误](05-errors/01_catch_value_error.xl)、[先分类再处理其余异常](05-errors/05_handle_specific_errors_before_a_fallback.xl)、[运行 finally](05-errors/02_run_finally.xl)、[写文档块](07-modules/02_document_function.xl)、[在文档中写调用](07-modules/03_document_a_call.xl) | 在同一函数中写文档、验证输入和抛错。 |
| `13_modern_type_semantics.xl` | [默认值](04-data/02_nullable_default.xl)、[收窄可空值](04-data/18_narrow_nullable_input.xl)、[协议](06-objects/03_protocol.xl)、[带值枚举](06-objects/04_match_enum.xl)、[穷尽匹配](06-objects/23_assign_through_exhaustive_match.xl)、[弱引用](06-objects/06_weak_reference.xl) | 用小整数作为枚举的底层类型。 |
