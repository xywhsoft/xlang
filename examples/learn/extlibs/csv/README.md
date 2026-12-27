# CSV 记录、字典行和文件写入

使用 Windows x64 发布目录的 xlang 0.8.0 和 CSV 1.0.0（ABI 1）。文件写入课创建并清理自己的临时目录。按课首命令运行。 [启动命令](../../README.md#开始运行)

## 字段和记录

先把一行当作几个文本字段来读。再放入逗号或换行，看看哪些字符仍然属于同一个字段。少量数据可以用 `parse` 整表读取，用 `stringify` 从二维数组生成文本。

- [逐行读取 CSV 并按列取值](01_read_row.xl)
- [一次读取两行并按行列定位](13_parse_table.xl)
- [读取包含逗号的 CSV 字段](02_quoted_field.xl)
- [保留数字字段的前导零](03_keep_a_numeric_field_as_text.xl)
- [读出带换行的引号字段](04_read_a_quoted_field_across_lines.xl)
- [从二维数组生成 CSV 文本](14_table_text.xl)

字段从零开始编号。带换行、双引号或逗号的字段可以用双引号包住。 [CSV 格式说明](https://www.rfc-editor.org/rfc/rfc4180.html#section-2)

## 逐行统计数量

用 `next()` 的返回值判断有没有读到记录。末尾没有换行时，读到最后一行的同时 `eof` 可能已经为真。给最后一条记录补上换行，观察行数和总数是否改变。

- [保留末尾没有换行的最后一条记录](15_last_record.xl)
- [逐行把数量列转成整数再求和](16_total_column.xl)
- [推进并关闭读取器后读取旧行快照](07_keep_a_row_after_the_reader_moves_on.xl)

## 表头、分隔符和读取错误

先把第 16 课的商品表加上列名，比较按下标和按名称求和。再将两列交换位置，想想哪一版代码需要调整。`createDict` 用表头数组决定写出的列序，`row()` 的结果可以保留到下一行或关闭之后。

- [读取表头和第一条数据的行号](17_read_header_names.xl)
- [列序改变后仍按表头求和](18_total_by_name.xl)
- [按表头顺序写字典记录](05_write_dictionary_columns_in_header_order.xl)
- [让字典行中缺失的列保留空位](19_missing_column.xl)
- [将多次写入的记录交给读取器](20_memory_writer.xl)
- [写入含制表符的 TSV 字段](06_quote_a_tab_inside_a_tsv_field.xl)
- [处理未闭合的 CSV 引号](08_handle_an_unterminated_csv_field.xl)
- [在打开字典读取器时处理重复列名](21_repeated_header.xl)

## 提交、字节标记和写入限额

- [放弃 CSV 写入时保留已有文件](09_leave_an_existing_csv_file_intact_when_abandoning_a_writer.xl)
- [关闭写入器以提交 CSV 文件](10_commit_a_csv_file_before_reading_it_back.xl)
- [写入带表头的库存文件并按名称读回](22_write_dictionary_file.xl)
- [读回字段中的 BOM 字符](11_keep_a_bom_character_inside_a_csv_field.xl)
- [处理 CSV 写入超限及关闭失败](12_handle_a_field_limit_before_csv_writer_close.xl)

`createFile` 和 `createDictFile` 先写暂存数据。显式 `close()` 提交文件，放弃写入则清理暂存数据。`writeBOM` 控制文件开头的 UTF-8 标记，字段也可以单独含有 U+FEFF。

包内的 `extlibs/csv/examples/streaming.xl` 把逐行读取、旧行快照和写入限额放在同一个程序里。`bom_values.xl` 对照两种字节布局。 [Windows 原版范例对照](../legacy-topics.md)
