# 原版语言教程对照

[返回语言路线](README.md)

左列是 Windows 发行目录 `examples/tutorial/` 中的原版课。中列给出当前学习入口，右列列出原版尚可参照的深入练习。

| 原版课 | 当前学习入口 | 原版中的深入练习 |
| --- | --- | --- |
| `01_entry_and_layout.xl` | [第一行程序](01-start/01_hello.xl)、[中文变量名](01-start/12_unicode_identifier.xl)、[命令行参数](01-start/06_command_line.xl) | 用换行或分号分隔语句，书写嵌套注释。 |
| `02_variables_and_literals.xl` | [声明变量](01-start/02_variables.xl)、[类型推断](01-start/03_type_inference.xl)、[数字进制](01-start/08_number_bases.xl)、[原始字符串](01-start/09_raw_string.xl)、[多行字符串](01-start/13_multiline_string.xl) | 日期、时刻和日期时间字面量。 |
| `03_operators.xl` | [短路](02-control/08_short_circuit.xl)、[条件表达式](02-control/10_select_value.xl)、[位标志](02-control/09_bit_flags.xl)、[数组成员判断](04-data/11_find_array_value.xl)、[空赋值](04-data/09_fill_null.xl)、[安全索引](04-data/10_safe_index.xl) | 位移、异或、字符串成员判断。 |
| `04_control_flow.xl` | [分支](02-control/01_if_else.xl)、[范围循环](02-control/02_for_range.xl)、[后判断循环](02-control/07_post_test_loop.xl)、[退出一层](02-control/06_break.xl)、[退出两层](02-control/11_break_two_loops.xl) | 使用 `continue 2` 进入外层循环的下一轮。 |
| `05_functions.xl` | [多返回值](03-functions/04_multiple_returns.xl)、[重载](03-functions/07_overload.xl)、[命名实参](03-functions/03_named_arguments.xl) | 在一次调用链中组合多种参数形式。 |
| `06_function_values_and_closures.xl` | [函数值](03-functions/09_function_value.xl)、[闭包](03-functions/05_closure.xl)、[块体匿名函数](03-functions/11_block_function.xl)、[动态可调用值](03-functions/13_dynamic_callable.xl) | 在有类型的数组中保存同签名的函数值。 |
| `07_containers.xl` | [数组取值](04-data/01_array_index.xl)、[字典遍历](04-data/08_iterate_dict.xl)、[稀疏列表](04-data/07_sparse_list.xl) | 容器与动态值互转。 |
| `08_generics.xl` | [泛型函数](03-functions/06_generic_function.xl)、[两个类型参数](03-functions/12_two_type_parameters.xl)、[泛型类](06-objects/07_generic_class.xl) | 比较泛型函数与具体类型的重载。 |
| `09_class_lifecycle.xl` | [构造](06-objects/01_constructor.xl)、[继承](06-objects/05_inheritance.xl)、[作用域析构](06-objects/08_destroy_scope.xl) | 同时观察继承链中的对象行为。 |
| `10_c_interop_and_native_class.xl` | [从 xlang 调用 C](08-interop/01_call_c.xl) | 原生类与资源的借用和拥有。 |
| `11_export_to_c.xl` | [从 C 使用 xlang 共享库](08-interop/README.md) | 使用现行 SDK 和 ABI 核验原版导出的调用。 |
| `12_errors_and_docs.xl` | [捕捉错误](05-errors/01_catch_value_error.xl)、[运行 finally](05-errors/02_run_finally.xl)、[写文档块](07-modules/02_document_function.xl) | 在文档块中附上调用示例。 |
| `13_modern_type_semantics.xl` | [默认值](04-data/02_nullable_default.xl)、[协议](06-objects/03_protocol.xl)、[带值枚举](06-objects/04_match_enum.xl)、[弱引用](06-objects/06_weak_reference.xl) | 从可空值收窄到非空类型，书写穷尽的匹配分支。 |
