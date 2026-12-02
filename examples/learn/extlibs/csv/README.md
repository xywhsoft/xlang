# CSV 记录、字典行和文件写入

使用 Windows x64 发布目录的 xlang 0.6.2 和 CSV 1.0.0（ABI 1）。文件写入课创建并清理自己的临时目录。按课首命令运行。 [启动命令](../../README.md#开始运行)

## 字段和记录

1. [读取一行中的字段](01_read_row.xl)
1. [读出含逗号的字段](02_quoted_field.xl)
1. [保留数字字段的前导零](03_keep_a_numeric_field_as_text.xl)
1. [读出带换行的引号字段](04_read_a_quoted_field_across_lines.xl)

字段从零开始编号。带换行、双引号或逗号的字段可以用双引号包住。 [CSV 格式说明](https://www.rfc-editor.org/rfc/rfc4180.html#section-2)

## 表头、分隔符和读取错误

1. [按表头顺序写字典记录](05_write_dictionary_columns_in_header_order.xl)
1. [写入含制表符的 TSV 字段](06_quote_a_tab_inside_a_tsv_field.xl)
1. [推进并关闭读取器后读取旧行快照](07_keep_a_row_after_the_reader_moves_on.xl)
1. [处理未闭合的 CSV 引号](08_handle_an_unterminated_csv_field.xl)

`createDict` 用表头数组决定列序。读到一行后，`row()` 的结果可以保留到下一行或关闭之后。

## 提交、字节标记和写入限额

1. [放弃 CSV 写入时保留已有文件](09_leave_an_existing_csv_file_intact_when_abandoning_a_writer.xl)
1. [关闭写入器以提交 CSV 文件](10_commit_a_csv_file_before_reading_it_back.xl)
1. [读回字段中的 BOM 字符](11_keep_a_bom_character_inside_a_csv_field.xl)
1. [处理 CSV 写入超限及关闭失败](12_handle_a_field_limit_before_csv_writer_close.xl)

`createFile` 和 `createDictFile` 先写暂存数据。显式 `close()` 提交文件，放弃写入则清理暂存数据。`writeBOM` 控制文件开头的 UTF-8 标记，字段也可以单独含有 U+FEFF。

包内的 `extlibs/csv/examples/streaming.xl` 把逐行读取、旧行快照和写入限额放在同一个程序里。`bom_values.xl` 对照两种字节布局。 [Windows 原版范例对照](../legacy-topics.md)
