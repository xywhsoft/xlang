# HCL 属性、块标签和原文查询

使用 Windows 或 Linux x64 发行目录中的 xlang 0.6.2 和 HCL 1.0.0（ABI 1）。课程的问题输入与正确输入都在源码内，按课首命令运行。 [启动命令](../../README.md#开始运行)

## 从缺省值到标量

1. [读取整数并为缺失项提供默认值](01_read_integer_or_default.xl)
1. [区分显式整数零与缺失属性](03_distinguish_zero_from_a_missing_integer.xl)
1. [给缺失的布尔项设默认值](04_preserve_an_explicit_false_instead_of_using_a_fallback.xl)
1. [读取空字符串并处理数字转换错误](05_read_empty_text_and_reject_it_as_a_number.xl)
1. [解码双引号值里的 Unicode 转义](06_decode_unicode_escapes_in_a_single_quoted_value.xl)
1. [读取含转义数字的引号小数](07_read_a_quoted_decimal_with_an_escaped_digit.xl)
1. [检查引号整数里的前导空格](15_reject_leading_whitespace_inside_a_quoted_integer.xl)

`has` 先判断属性是否存在。`getInt`、`getFloat` 和 `getBool` 读取标量。缺失项返回相应零值，已存在但无法按指定类型读取的值会报告 `ValueError`。

## 保留表达式与注释

1. [比较表达式与属性原文](02_compare_expression_and_source.xl)
1. [查询带行内注释的属性](08_query_an_attribute_with_inline_comments.xl)
1. [保留列表表达式内部的行注释](09_keep_a_comment_inside_a_list_expression.xl)

`getRaw` 保留查询到的属性值及尾部注释。`get` 会解码单个双引号字符串，并把复合表达式保留为源码文本。 [HashiCorp HCL 原生语法](https://github.com/hashicorp/hcl/blob/main/hclsyntax/spec.md)

## 块与整份文档校验

1. [按类型统计配置块](10_count_blocks_by_their_type.xl)
1. [读取一个块的多个标签](11_read_each_label_of_a_resource_block.xl)
1. [统计顶层和嵌套块的属性](12_count_attributes_inside_nested_blocks.xl)
1. [发现目标属性之后的坏语法](13_reject_a_bad_tail_after_finding_an_attribute.xl)
1. [核对表达式括号的闭合顺序](14_validate_the_nesting_order_of_expression_delimiters.xl)
1. [用换行转义表示多行文本](16_use_a_newline_escape_instead_of_a_physical_line_break.xl)

块和标签索引从零开始。查询会检查整份输入，校验课可用 `try` 和分类捕获读到 `ValueError`。包内的 `query_comments.xl` 与 `scalar_defaults.xl` 组合了这些读法。 [Windows 原版对照](../legacy-topics.md) · [Linux 原版对照](../legacy-linux.md)
