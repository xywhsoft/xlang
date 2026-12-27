# SQLite 库存练习

需要 Windows x64 发行目录中的 SQLite 0.1.0（ABI 1）。按[启动说明](../../README.md#开始运行)运行。默认使用内存数据库，写入文件的练习会自行创建并清理临时目录。

## 第一次查询

打开连接后，先用常量生成一行结果。建表和插入成功后，再试着按库存量筛选。每课独立运行，无需保留上一课的表。

- [确认 SQLite 可用并查看版本信息](10_library_version.xl)
- [用对象打开和关闭内存数据库](11_memory_connection.xl)
- [不用建表就能读取一行结果](12_query_one_row.xl)
- [建立库存表并插入第一条数据](13_insert_one_item.xl)
- [按库存数量筛选并指定顺序](14_filter_and_order.xl)

## 改变表中的记录

先辨认数据库分配的主键，再比较一次修改和累计修改的行数。把库存回滚后，验证先前插入的行是否仍然存在。

- [读回自动生成的整数主键](15_row_identifier.xl)
- [比较本次修改和累计修改的行数](16_count_changes.xl)
- [观察事务回滚前后的同一条库存](30_rollback_one_change.xl)

## 参数和结果列

把值通过参数交给数据库，SQL 文本保持不变。参数从 1 开始，结果列从 0 开始。先读一行，再试多行。

- [将带单引号的商品名作为参数传入](17_bind_text.xl)
- [绑定数量和单价并按类型取值](18_bind_numbers.xl)
- [通过列名读取当前行](19_column_names.xl)
- [区别没有值和空文本](20_null_or_empty.xl)
- [逐行读取结果并识别查询结束](21_walk_rows.xl)

## 重用语句与排错

`step`、`row_ready` 和 `done` 都会推进语句。每次选用一种。重复执行时区分重置执行位置和清除旧参数。发生错误时，先读取对应对象上的错误信息，再释放对象。

- [重复绑定同一条插入语句](22_reuse_statement.xl)
- [比较重置执行位置与清除绑定](23_clear_parameters.xl)
- [检查数据库返回的错误码和消息](27_database_error.xl)
- [检查重复主键导致的语句错误](28_statement_error.xl)
- [指定打开方式和等待数据库锁的时间](29_open_flags.xl)

## 事务与库存查询

前面已经练过整体回滚。接着将一笔修改提交到临时文件，尝试只撤销一部分操作，再做分类汇总、左连接与分页。[SQLite SELECT 文档](https://www.sqlite.org/lang_select.html)

- [提交事务后重新打开文件](04_commit_and_reopen.xl)
- [回退到保存点并提交其余写入](05_rollback_to_savepoint.xl)
- [遇到重复键后回滚整个事务](06_rollback_after_duplicate_key.xl)
- [按分类汇总库存](07_group_stock_totals.xl)
- [保留没有供应商的商品行](08_keep_rows_without_a_match.xl)
- [为分页查询绑定行数和偏移量](09_bind_limit_and_offset.xl)

## 文字和二进制列

先复习[缓冲区](../../stdlib/05-bytes/README.md)。零字节也可以是数据。试把前两课的输入换成相同的字节串，再比较数据库实际保存的列类型。

- [从二进制列读回中间的零字节](24_blob_with_zero.xl)
- [按字节读回包含零字节的文本](25_text_bytes.xl)
- [以二进制形式保存一段普通文字](26_text_as_blob.xl)

## 对照底层接口

以上课程主要用数据库对象。下面三课使用 `point` 保存接口返回的句柄，先释放语句，再关闭连接。每个资源都放在对应的 `try` 和 `finally` 内。

- [打开和关闭内存数据库](01_open_memory.xl)
- [执行查询并读取第一列](02_read_query.xl)
- [用参数绑定向 SQLite 查询传值](03_bind_parameter.xl)

### 参数编号和列类型

先看参数数目与结果列数为何不同，再对照 64 位整数、浮点数与空值。重用语句时，可以回到[对象版](23_clear_parameters.xl)比较重置与清理操作。

- [用标志打开内存数据库并限制忙等待时间](31_native_open_options.xl)
- [按连接统计直接执行的增改操作](32_native_changes.xl)
- [判断参数个数与结果列数](33_parameter_count.xl)
- [绑定超过 32 位范围的整数](34_wide_integer.xl)
- [核对浮点数的存储类型和数值](35_native_double.xl)
- [用 SQL 判断绑定的值是否为空](36_native_null.xl)
- [分开重置执行状态与清除旧参数](37_native_reuse.xl)

### 传递确切的字节长度

- [按原始长度接收二进制列](38_native_blob.xl)
- [读取文本列中完整的 UTF-8 字节](39_native_text_bytes.xl)
- [用文本接口往返一列可读的二进制内容](40_native_blob_text.xl)

### 定位接口错误

先分清手里有没有有效的连接和语句。准备失败时没有语句句柄，执行失败时先从语句读取错误。最后一课对照对象的初始状态。

- [根据错误码查找一般说明和具体原因](41_native_database_error.xl)
- [在释放语句前读取执行错误](42_native_statement_error.xl)
- [在没有语句句柄时读取最近的诊断](43_failed_prepare.xl)
- [比较连接对象和空语句对象的初始状态](44_initial_state.xl)

[返回扩展库](../README.md#数据库)
