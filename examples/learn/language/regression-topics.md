# Windows 功能套件与语言课程

[返回语言路线](README.md)

左列是 Windows 发行目录 `examples/feature_suite/` 中按功能组织的回归脚本。逐课学习可以从中列开始。需要复查原来的覆盖时，仍使用功能套件自己的 C 夹具和入口。

| 回归脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `00_language_basics.xl` | [语句分隔](01-start/15_separate_statements.xl)、[嵌套注释](01-start/16_nest_block_comments.xl)、[日期与时刻](01-start/19_write_datetime_literal.xl) | 多种字面量和源码写法。 |
| `01_expressions_control_flow.xl` | [位运算](02-control/13_toggle_one_bit.xl)、[继续外层循环](02-control/12_continue_outer_loop.xl)、[子串判断](04-data/16_find_substring.xl) | 在同一文件中核对多种表达式和控制流。 |
| `02_functions.xl` | [多返回值](03-functions/04_multiple_returns.xl)、[命名实参](03-functions/03_named_arguments.xl)、[任意数量的命名实参](03-functions/10_named_variadic.xl) | 各种调用形式的组合。 |
| `03_types_and_values.xl` | [动态值中读取整数](04-data/13_check_dynamic_type.xl)、[把数组放入动态值](04-data/17_box_typed_array.xl) | 类型值和显式转换。 |
| `04_containers.xl` | [字典条目](04-data/08_iterate_dict.xl)、[稀疏索引](04-data/07_sparse_list.xl)、[用数组保存函数](03-functions/15_apply_functions_from_an_array.xl) | 多种容器及其元素类型。 |
| `05_generics.xl` | [推断两个类型参数](03-functions/12_two_type_parameters.xl)、[具体和泛型重载](03-functions/16_select_concrete_over_generic.xl) | 嵌套泛型与泛型别名。 |
| `06_function_values_closures.xl` | [捕获局部变量](03-functions/05_closure.xl)、[保存同签名函数](03-functions/15_apply_functions_from_an_array.xl)、[动态调用](03-functions/13_dynamic_callable.xl) | 函数签名和闭包的多种组合。 |
| `07_class_native_backed.xl` | [继承链的析构](06-objects/24_release_base_and_derived.xl)、[使用 C 句柄](08-interop/06_read_c_handle.xl) | 用 C 夹具支撑的原生类实例。 |
| `08_c_interop_exports.xl` | [调用 C 函数](08-interop/01_call_c.xl)、[导出数据](08-interop/04_export_data.xl) | 从同一文件导入和导出原生符号。 |
| `09_c_export_abi.xl` | [导出函数](08-interop/02_export_function.xl)、[导出多返回值](08-interop/03_export_pair.xl) | 独立 C 宿主用生成的头文件核对 ABI。 |
| `10_errors_docs.xl` | [捕捉输入错误](05-errors/01_catch_value_error.xl)、[在文档中写调用](07-modules/03_document_a_call.xl) | 异常传播与文档块。 |
| `11_concurrency.xl` | [等待异步结果](09-async/01_await_value.xl)、[异步生成器](09-async/04_read_async_generator.xl)、[通道](../stdlib/15-concurrent/01_channel_value.xl)、[线程等待](../stdlib/15-concurrent/03_wait_for_thread.xl) | 多种并发原语的回归覆盖。 |
| `12_union.xl` | [使用 union 字段](04-data/14_choose_union_field.xl) | union 传值、内嵌声明和字段。 |
