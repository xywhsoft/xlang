# JSON 和 JSON Lines

[返回标准库路线](../README.md#json)

先用同一笔订单练习。第一次只读饮料名，再加数量，最后才处理数组和文件。刚开始可以只看前三组。

## 读一个字段

- [解析 JSON 并读取字段](01_read_field.xl)
- [将订单数量当作整数参与计算](08_read_quantity.xl)
- [比较 JSON 数字和带引号的数字](09_json_types.xl)
- [区分没有字段和显式的空值](10_absent_or_null.xl)

## 检查输入

先看语法能不能解析，再看内容是不是订单需要的类型。检查结构时会用到[分支与循环](../../language/README.md)。

- [验证 JSON 文本是否合法](03_validate_json.xl)
- [区分合法的 null 与不完整的文本](11_valid_null.xl)
- [检查订单的结构和数量](12_validate_order.xl)

## 数组与对象

- [读取数组长度和第一项](13_read_array.xl)
- [遍历订单明细并累加数量](14_sum_items.xl)
- [把数组转成 JSON 文本](02_write_array.xl)
- [更新一个字段再序列化](15_modify_then_encode.xl)

自己试试，把两笔订单的数量合计后写成只有一个字段的对象。先预测输出，再用 `json.parse` 读回刚写出的内容。

## 显示、配置和保存

一个字符串的引号和换行需要转义。排版供人阅读时可以另选缩进。注释和末尾逗号只用于明确支持它们的配置文件。

- [为带有引号和换行的文字生成 JSON 字符串](16_quote_text.xl)
- [对照紧凑文本和带缩进的显示](17_pretty_print.xl)
- [明确允许配置中的注释和尾随逗号](18_config_options.xl)
- [将订单保存为 JSON 并从磁盘读回](19_json_file.xl)

## 每行一条记录

前面整个文档只有一个顶层值。JSON Lines 以换行分隔多个值。先区分行内转义和记录分隔，再检查每条记录的字段。

- [解析由多条记录组成的 JSON Lines](04_parse_json_lines.xl)
- [写出 JSON Lines 并观察字段内的换行转义](05_write_json_lines.xl)
- [检查 JSON Lines 是否有语法错误](06_validate_json_lines.xl)
- [逐行检查每笔记录的字段](20_count_valid_rows.xl)
- [为逐行输入设置记录数上限](21_limit_records.xl)
- [保存多笔订单并从 JSON Lines 文件中读取](22_write_record_file.xl)

下一步可以[汇总库存文件](../12-inventory/README.md)或[统计开放工单](../16-jsonl-report/README.md)。下列进阶用法按需选读。

## 逐步构造文档

对象里的值需要字段名，数组里的值按顺序写入。先写一层，再练习嵌套和错误处理。

- [依次写入对象的两个字段](25_write_object.xl)
- [在同一个数组中写入不同类型的值](26_write_mixed_array.xl)
- [在对象中嵌入数组和已有记录](27_embed_array.xl)
- [识别数组中误用字段名的错误](28_writer_error.xl)

## 从回调读取事件或接收字节

先用 `visit` 过滤输入事件，再让输出回调接收字节。需要复习时，返回[函数参数](../../language/03-functions/09_function_value.xl)和[写入流](../03-files/91_assemble_record.xl)。

- [在遍历 JSON 时只处理字符串字段](23_visit_strings.xl)
- [区分主动停止和语法错误](24_stop_visiting.xl)
- [用回调接收转义后的字符串](29_quote_to_buffer.xl)
- [用回调按顺序收集多条 JSON 记录](30_encode_record_chunks.xl)
- [把 JSON 字节分块交给输出流](07_write_to_sink.xl)
