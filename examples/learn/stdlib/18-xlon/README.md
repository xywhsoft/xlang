# XLON 和 XLON Lines

[返回标准库路线](../README.md#xlon)

如果还没有读过结构化数据，先练习[从 JSON 订单读字段](../02-json/README.md)。这里沿用订单和货架，从一次只读一个字段开始。

## 读回数据的类型

先猜每个值写成文本后长什么样，再用 `is` 检查读回的类型。注意字符和字符串、字节串和普通文本各有自己的表示方法。

- [从 XLON 订单中读取字段](03_first_record.xl)
- [比较单个字符和单字字符串](04_char_or_string.xl)
- [保留字节串中间的零字节](05_bytes_round_trip.xl)
- [让单价读回后仍是定点金额](06_price_round_trip.xl)
- [保存并恢复送达时间](07_delivery_time.xl)

## 用编号查询货架

货架号有空档时，可以按下标查找商品，也可以只记录哪些编号已占用。

- [读取 XLON 中的稀疏下标](01_read_sparse_list.xl)
- [按成员查询一组货架号](08_set_membership.xl)

## 显示与保存

先把一笔记录保存成文件，再练习每行一条记录的 XLON Lines。与[按行保存 JSON](../02-json/22_write_record_file.xl)对照，检查字符和字节串是否保留。

- [调整排版并读回带类型的字段](10_format_record.xl)
- [将字符和二进制数据保存到同一文件](12_save_typed_data.xl)
- [逐行读入不同类型的记录](13_read_typed_rows.xl)
- [把多条带类型的值写成 XLON Lines](14_encode_rows.xl)
- [读写按行保存的库存记录](15_file_of_records.xl)

## 逐项构造容器

先用数组按顺序写值，再比较按下标、按成员和按字段名写入的差别。最后一课演示内部时间值的处理，可以选读。

- [按顺序写入布尔值、空值和读数](18_write_array.xl)
- [给不连续的货架编号写入名称](16_write_shelves.xl)
- [将可用货架号写成集合](17_write_set.xl)
- [在同一张记录里写入标签、字节串和已有数组](19_write_dictionary.xl)
- [对照时间值和内部整数形式的写入](20_write_time.xl)

## 处理标记和回调

先校验一条带标记的输入。遇到不认识的类型时，可以按约定跳过允许丢弃的字段，或者用回调解释它的载荷。

- [用校验结果识别可解码的标记](09_valid_tag.xl)
- [只在约定允许时忽略不支持的标记](11_compatible_input.xl)
- [用回调解释 XLON 标记值](02_decode_tagged_value.xl)
- [写入自定义标记并在回调里还原](21_custom_tag.xl)

### 访问事件和输出字节

先看输入如何触发访问事件，再让程序收集输出的字节片段。要把数据直接交给输出流，可回看[分块写入 JSON](../02-json/07_write_to_sink.xl)。

- [从访问事件取出稀疏下标](22_visit_index.xl)
- [收集单个 XLON 值的字节片段](23_collect_typed_output.xl)
- [通过同一个回调接收多条 XLON 记录](24_collect_rows.xl)
