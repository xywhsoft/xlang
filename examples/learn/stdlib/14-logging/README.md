# 日志

从一条库存警告开始。记录保存要写出的内容，日志器按级别筛选记录，输出目标负责把内容送到控制台、文件或自定义函数。第一遍可以只读前两组。

## 一条记录

先看级别与消息，再给警告加上商品和剩余数量。将同一条记录转成纯文本和 JSON，比较能从结果中读回什么。

- [从一条记录读出级别和消息](03_read_record.xl)
- [按纯文本格式输出消息](04_message_text.xl)
- [给库存警告附上商品和数量](05_add_fields.xl)
- [把一条带字段的日志转成 JSON](02_json_record.xl)

## 向控制台输出

先改变最低级别，再为日志器连接输出目标。日志器和输出目标都可以过滤记录。试把其中一个的最低级别设为 `error`，预测警告还能否显示。

- [在写日志前检查最低级别](10_change_threshold.xl)
- [区分通过级别检查和实际写出](11_check_destination.xl)
- [连接和移除日志输出目标](12_attach_sink.xl)
- [按最低级别筛选控制台日志](01_filter_by_level.xl)
- [为输出目标另设最低级别](13_sink_threshold.xl)

## 记录的来源

需要定位问题时再学。先复制记录，再附加来源信息。最后一课会用到[异常处理](../../language/README.md)。

- [在添加新字段前保存记录副本](06_copy_record.xl)
- [为记录附上来源文件和函数名](07_record_source.xl)
- [给重放的日志保留原始来源](08_record_metadata.xl)
- [把捕获的错误保留为日志字段](09_record_error.xl)

## 自定义接收函数

先学[函数与回调](../../language/README.md)。每个例子都在 `finally` 中解除连接并关闭自定义目标，避免回调继续持有已用完的对象。

- [用自定义回调接收消息](14_collect_messages.xl)
- [按严重程度选择不同的记录方法](17_compare_levels.xl)
- [对照日志器与输出目标的统计](15_logger_stats.xl)
- [观察输出目标主动丢弃的记录](16_try_logging.xl)

## 默认日志器

比较 `logger.warn` 和 `log.warn` 的写法。临时更改默认日志器后要恢复原来的设置。最后一课涉及 [C 变参](../../language/08-interop/05_pass_c_variadic_arguments.xl)，可以跳过。

- [安装默认日志器并恢复先前的设置](18_default_logger.xl)
- [让默认日志器过滤不同级别的消息](19_default_levels.xl)
- [对照直接写消息和提交结构化记录](20_write_complete_record.xl)
- [让格式占位符与 C 变参类型对应](21_format_message.xl)

## 写入缓冲区和流

将同一条库存警告分别保存成文本和 JSON。先试[缓冲区](../05-bytes/README.md)，再看[输出流](../03-files/README.md#文件流和标准流)。只需要写一条记录时，可以直接传入输出流。要持续接收多条记录时，把流连接到日志器。

- [把日志消息追加到已有标题后](22_text_to_buffer.xl)
- [只把选定的日志字段写入缓冲区](23_json_to_buffer.xl)
- [把一条文本记录写入输出流](24_text_writer.xl)
- [把结构化日志写入输出流并读回](25_json_writer.xl)
- [让日志器持续向同一条流输出](26_connect_text_writer.xl)
- [让输出流中的每行都是一条 JSON 记录](27_connect_json_writer.xl)

## 日志文件

每课会自己创建并清理临时目录。先看单条消息怎样保存，再调小文件上限，比较新旧两份统计。需要读取多条 JSON 记录时可复习[按行解析](../02-json/04_parse_json_lines.xl)。

- [写一条纯文本日志再从文件读回](28_text_log_file.xl)
- [把带字段的记录保存为 JSON Lines](29_json_log_file.xl)
- [对照文件滚动前后的记录数与字节数](30_rotate_by_size.xl)
- [手动滚动并重新打开日志文件](31_rotate_and_reopen.xl)

## 后台队列

关注三个时刻。写入队列后，消息还需要后台处理。刷新可以等待此前提交的消息。结束时停止队列，再读取统计。最后一课会故意模拟不可用的文件目标。

- [通过异步队列输出再读取统计](32_log_async.xl)
- [检查环形队列处理两条消息后的状态](33_log_ring.xl)
- [在刷新时发现后台写入失败](34_queue_failure.xl)

练习：把第 30 课的上限改为 20 字节。两条消息总共占 12 字节，预测滚动次数，再运行核对。

[返回标准库](../README.md#日志)
