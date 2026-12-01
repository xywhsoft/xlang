# 语言特性

[返回学习入口](../README.md)

## 开始写程序

先运行整份源码，再区分常量、变量和输入。

- [打印第一行](01-start/01_hello.xl)
- [声明和更新变量](01-start/02_variables.xl)
- [推断局部变量类型](01-start/03_type_inference.xl)
- [用 const 固定一个值](01-start/04_constants.xl)
- [显式把整数文本转换成整数](01-start/05_convert_text.xl)
- [从命令行读取一个参数](01-start/06_command_line.xl)

## 控制流

从一次选择开始，逐步学习两种循环和分支链。

- [按条件选择分支](02-control/01_if_else.xl)
- [用 range 重复累加](02-control/02_for_range.xl)
- [在条件成立时重复](02-control/03_while.xl)
- [按顺序选择多个条件](02-control/04_elseif.xl)

## 函数

先写有返回值的函数，再学习参数、返回多个值、闭包和泛型。

- [由函数返回一个值](03-functions/01_return_value.xl)
- [为函数参数提供默认值](03-functions/02_default_parameter.xl)
- [给调用参数加上名字](03-functions/03_named_arguments.xl)
- [接收两个返回值](03-functions/04_multiple_returns.xl)
- [让函数读取外层局部变量](03-functions/05_closure.xl)
- [给函数传入类型参数](03-functions/06_generic_function.xl)

## 数据类型与容器

按用途选择容器，练习处理可空值和精确金额。

- [按下标读取数组](04-data/01_array_index.xl)
- [为可空值提供默认值](04-data/02_nullable_default.xl)
- [用 currency 精确累加金额](04-data/03_currency.xl)
- [遍历数组的值](04-data/04_iterate_array.xl)
- [用键查找字典中的值](04-data/05_dict_keys.xl)
- [用集合判断成员是否存在](04-data/06_set_membership.xl)
- [保留列表中不连续的索引](04-data/07_sparse_list.xl)

## 错误处理

在输入边界抛出有类型的错误并处理它。

- [捕捉输入验证错误](05-errors/01_catch_value_error.xl)

## 对象、协议与枚举

先创建和使用对象，再按共同能力接收对象，最后按枚举分支处理数据。

- [用构造函数设置对象字段](06-objects/01_constructor.xl)
- [在对象方法中读写字段](06-objects/02_method.xl)
- [用协议接受不同类型](06-objects/03_protocol.xl)
- [匹配枚举并读取携带的值](06-objects/04_match_enum.xl)
- [在子类构造时初始化基类](06-objects/05_inheritance.xl)

## 组织多文件程序

从同目录的模块导入它明确导出的函数。

- [从同目录的模块导入函数](07-modules/01_import_function.xl)

## 与 C 混编

从一个只接收和返回 C 整数的小函数开始。

- [调用同目录的 C 函数](08-interop/01_call_c.xl)

## 异步计算

从一个有确定结果的异步函数学习 `future<T>` 和 `await`。

- [等待异步函数返回结果](09-async/01_await_value.xl)
