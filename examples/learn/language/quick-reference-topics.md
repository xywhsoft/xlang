# Windows 语言速查范例对照

[返回语言路线](README.md)

左列从 Windows 发行目录的 `examples/language/` 开始。中列聚焦原版中的可独立练习的概念，右列指向原版的其他用途。

| 原版脚本 | 逐课入口 | 原版中的深入内容 |
| --- | --- | --- |
| `basics/hello.xl` | [打印第一行](01-start/01_hello.xl) | 这份脚本也作为词法、语法和生成代码的回归输入。 |
| `basics/literals.xl` | [数字进制](01-start/08_number_bases.xl)、[原始字符串](01-start/09_raw_string.xl)、[多行字符串](01-start/13_multiline_string.xl)、[日期字面量](../stdlib/04-time/01_format_date.xl) | 原版还展示科学计数法。 |
| `basics/second_stage.xl` | [遍历数组](04-data/04_iterate_array.xl)、[多返回值](03-functions/04_multiple_returns.xl)、[动态调用](03-functions/13_dynamic_callable.xl) | 原版把多个容器和调用形式组合在一份文件中。 |
| `basics/top_level_main.xl` | [顶层执行顺序](01-start/14_top_level_before_main.xl) | 原版用两行输出确认执行顺序。 |
| `functions/anonymous_functions.xl` | [块体匿名函数](03-functions/11_block_function.xl)、[捕获外层变量](03-functions/05_closure.xl) | 原版还能查阅多返回值与各类函数签名。 |
| `types/runtime_type.xl` | [检查并取出动态值](04-data/13_check_dynamic_type.xl) | 原版还验证类继承、函数签名和泛型容器的运行时类型。 |
| `types/typed_point.xl` | [用标签区分 xlang 指针类型](08-interop/08_distinguish_pointer_tags.xl) | 原版对照同标签传递和普通 `point` 的空值。 |
| `types/union.xl` | [共享 union 存储](04-data/14_choose_union_field.xl) | 原版还演示匿名 union、装箱和有类型的数组。 |
| `containers/containers.xl` | [按下标读取](04-data/01_array_index.xl)、[稀疏索引](04-data/07_sparse_list.xl)、[安全索引](04-data/10_safe_index.xl) | 原版还演示动态字段访问和静态容器装箱。 |
| `containers/container_methods.xl` | [插入并取走数组元素](04-data/15_edit_array_contents.xl) | 原版对照动态与有类型的容器方法。 |
| `containers/container_ops.xl` | [求集合交集](04-data/12_intersect_sets.xl) | 原版还包含数组拼接、字典合并和其余集合运算。 |
| `oop/class_point.xl` | [构造对象](06-objects/01_constructor.xl)、[读写字段的方法](06-objects/02_method.xl) | 原版把字段和方法组合在点对象上。 |
| `oop/class_reference_model.xl` | [共享对象引用](06-objects/14_share_object_reference.xl) | 原版还演示自引用字段与形参重新绑定。 |
| `oop/oop_property_get_let.xl` | [读写属性](06-objects/10_read_write_property.xl) | 原版还展示多维属性索引。 |
| `oop/oop_static_access.xl` | [类的静态字段](06-objects/11_share_static_field.xl) | 原版还演示私有实例字段和类外直接访问公开静态字段。 |
| `oop/oop_protected_access.xl` | [访问受保护字段](06-objects/12_read_protected_field.xl) | 原版也从子类调用基类的受保护方法。 |
| `oop/oop_virtual_dispatch.xl` | [调用重写方法](06-objects/13_dispatch_virtual_method.xl) | 原版还演示虚属性和 `final`。 |
| `oop/copy_clone.xl` | [对照浅复制和深复制](06-objects/15_copy_and_clone_nested_values.xl) | 原版还检查复制对象的顶层字段。 |
| `oop/object_protocol.xl` | [动态字段](06-objects/16_add_dynamic_field.xl)、[加法协议](06-objects/17_add_to_stock_value.xl) | 原版还演示负号、成员判断和对象调用。 |
| `oop/oop_protocol_overload.xl` | [按下标类型选择索引方法](06-objects/18_overload_index_by_type.xl) | 原版组合多下标、索引赋值、调用和成员判断。 |
| `oop/class_persistence.xl` | [嵌套对象 JSON 往返](06-objects/20_round_trip_typed_record.xl)、[字段的 JSON 和 XLON 表示](06-objects/22_name_fields_by_format.xl) | 原版还往返保存对象的动态字段。 |
| `oop/class_field_persistence_attrs.xl` | [重命名和跳过 JSON 字段](06-objects/21_rename_and_skip_json_fields.xl)、[按格式指定字段名](06-objects/22_name_fields_by_format.xl) | 原版还演示显式包含私有字段与按值省略字段。 |
| `oop/native_counter.xl` | [类的方法](06-objects/02_method.xl)、[Buffer 字节追加](../stdlib/05-bytes/03_append_buffer.xl) | 原版把自定义计数器和运行时提供的 Buffer 放在一起。 |
| `oop/class_native_bridge.xl` | [修改 Buffer](../stdlib/05-bytes/04_snapshot_bytes.xl)、[传回借用的 C 句柄](08-interop/06_read_c_handle.xl) | 原版演示 Buffer 的追加、写入和索引读取。 |
| `oop/class_native_backed.xl` | [类的方法](06-objects/02_method.xl)、[Buffer 字节追加](../stdlib/05-bytes/03_append_buffer.xl)、[复现随机数序列](../stdlib/06-math/13_replay_random_sequence.xl) | 原版在一份脚本中组合自定义类和两个运行时类型。 |
| `generics/generic_identity.xl` | [泛型入参与返回值](03-functions/06_generic_function.xl) | 原版展示同一定义处理不同值类型。 |
| `generics/generics.xl` | [调用泛型函数](03-functions/06_generic_function.xl)、[泛型类](06-objects/07_generic_class.xl) | 原版包含更多类型组合和数组。 |
| `generics/generic_constraints.xl` | [可比较约束](03-functions/14_compare_constrained_types.xl) | 原版还展示继承约束与 `cloneable`。 |
| `generics/generic_class_iter.xl` | [让 for 遍历泛型对象](06-objects/19_iterate_generic_pair.xl) | 原版还在循环中同时取出索引和值。 |
| `errors/error_model.xl` | [匹配错误父类](05-errors/03_catch_error_category.xl)、[读取捕获到的异常信息](05-errors/04_inspect_any_caught_error.xl)、[先分类再处理其余异常](05-errors/05_handle_specific_errors_before_a_fallback.xl)、[捕捉异步错误](09-async/03_catch_await_error.xl) | 原版还演示断言错误以及 Future 的 `catch`。 |
| `concurrency/concurrency.xl` | [等待异步结果](09-async/01_await_value.xl)、[工作线程汇总](../stdlib/15-concurrent/15_sum_with_worker.xl) | 原版还有异步结果类型和异步函数中的错误清理。 |
| `concurrency/task_api.xl` | [调度普通函数](09-async/02_spawn_function.xl)、[等待任务组](../stdlib/15-concurrent/10_join_task_group.xl) | 原版还演示 `task.all`、`task.race` 和结果取消。 |
| `concurrency/async_task_wait.xl` | [等待异步结果](09-async/01_await_value.xl)、[转换 Future 成功结果](../stdlib/15-concurrent/09_map_future_result.xl) | 原版继续检查 Future 的状态、限时等待和 `task.whenAny`。 |
| `concurrency/async_generator.xl` | [逐项读取异步生成器](09-async/04_read_async_generator.xl) | 原版还演示空流、索引、早退和错误传播。 |
| `interop/c_hello.xl` | [从 xlang 调用 C 函数](08-interop/01_call_c.xl) | 原版使用 C 语言运行库函数。 |
| `interop/c_variables.xl` | [从 C 读取导出常量并更新变量](08-interop/04_export_data.xl) | 原版在 xlang 端读取和更新同一组导出数据。短课由一个实际的 C 宿主读取。 |
| `interop/c_vararg_printf.xl` | [给 C 函数传递原生可变参数](08-interop/05_pass_c_variadic_arguments.xl) | 原版还将文本传给 `%s`。 |
| `interop/extern_owned_string.xl` | [转交 C 文本所有权](08-interop/07_take_owned_c_text.xl) | 原版在函数作用域内转交分配，并重新赋值给原变量。 |
