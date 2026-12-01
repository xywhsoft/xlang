# 从范例学 xlang

先运行，再改一处输入，预测输出并验证。每个文件都可单独运行，注释里有命令、预期输出和练习。下面的顺序适合第一次学习。需要查某个用法时，可以直接跳到对应小节。

## 开始运行

以下命令从仓库根目录运行，使用支持 `currency` 的 xlang 0.6.2 编译器。

```powershell
./release/win_x64/xl.exe run examples/learn/language/01-start/01_hello.xl
```

```sh
./release/linux_x64/xl run examples/learn/language/01-start/01_hello.xl
```

你会看到 `hello, xlang`。从发布目录学习时，进入平台目录，将命令里的编译器路径换成 `./xl.exe`（Windows）或 `./xl`（Linux），源码路径仍为 `examples/learn/…`。扩展库课会注明所需版本。

## 语言特性

1. 开始写程序。 [打印第一行](language/01-start/01_hello.xl) → [声明和更新变量](language/01-start/02_variables.xl) → [推断变量类型](language/01-start/03_type_inference.xl) → [声明常量](language/01-start/04_constants.xl) → [转换整数文本](language/01-start/05_convert_text.xl)
2. 控制执行顺序。 [条件分支](language/02-control/01_if_else.xl) → [范围循环](language/02-control/02_for_range.xl) → [条件循环](language/02-control/03_while.xl)
3. 把计算抽成函数。 [返回值](language/03-functions/01_return_value.xl) → [默认参数](language/03-functions/02_default_parameter.xl) → [命名实参](language/03-functions/03_named_arguments.xl)
4. 选择适合的数据类型。 [数组下标](language/04-data/01_array_index.xl) → [可空值和默认值](language/04-data/02_nullable_default.xl) → [精确金额](language/04-data/03_currency.xl) → [遍历数组](language/04-data/04_iterate_array.xl) → [按键查字典](language/04-data/05_dict_keys.xl)
5. 处理非法输入。 [捕捉输入验证错误](language/05-errors/01_catch_value_error.xl)

## 标准库

1. 处理输入文字。 [去掉两端空白](stdlib/01-text/01_trim.xl) → [区分字符与 UTF-8 字节](stdlib/01-text/02_utf8_length.xl) → [拆分文本](stdlib/01-text/03_split.xl)
2. 读写结构化数据。 [从 JSON 读取字段](stdlib/02-json/01_read_field.xl) → [把数组编码成 JSON](stdlib/02-json/02_write_array.xl)
3. 操作文件。 [提取文件名](stdlib/03-files/01_path_parts.xl) → [读写临时文件](stdlib/03-files/02_temporary_text.xl)
4. 显示时间。 [格式化日期](stdlib/04-time/01_format_date.xl)
5. 处理二进制。 [统计含零字节的数据长度](stdlib/05-bytes/01_embedded_zero.xl)

## 扩展库

- YAML 2.0.0。 [读取配置字段](extlibs/yaml/01_read_scalar.xl) → [读取序列](extlibs/yaml/02_read_sequence.xl) → [处理解析失败](extlibs/yaml/03_invalid_document.xl) → [输出文档并读回](extlibs/yaml/04_emit_and_read.xl)
- vCard 1.0.0。 [读取名片显示名](extlibs/vcard/01_read_name.xl) → [读取折行的字段值](extlibs/vcard/02_unfold_name.xl)
