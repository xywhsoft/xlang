# 本机 MySQL 练习

[返回扩展库路线](../README.md)

准备 xlang 0.6.2、MySQL 扩展 2.0.0 和独立的本机 MySQL 测试实例。查询课只需测试账号能够连接。写入课需要可访问的测试数据库和 `CREATE TEMPORARY TABLES` 权限。

在当前终端用 `XLANG_MYSQL_USER` 和 `XLANG_MYSQL_PASSWORD` 提供测试凭据，用 `XLANG_MYSQL_TEST_DB` 指定写入课的数据库名。TCP 连接固定用 `127.0.0.1`，默认端口为 `3306`，可用 `XLANG_MYSQL_PORT` 覆盖。Linux 使用 Unix 套接字时，用 `XLANG_MYSQL_SOCKET` 指定测试实例的套接字路径。

从仓库根目录运行以下命令。从发行目录运行时，编译器改为 `./xl.exe` 或 `./xl`。

```powershell
./release/win_x64/xl.exe run examples/learn/extlibs/mysql/01_select_value.xl
./release/win_x64/xl.exe run examples/learn/extlibs/mysql/02_bind_text.xl
```

```sh
./release/linux_x64/xl run examples/learn/extlibs/mysql/01_select_value.xl
./release/linux_x64/xl run examples/learn/extlibs/mysql/02_bind_text.xl
```

第一课先输出列名 `answer`，再把返回字节解码为文本 `42`。第二课输出 `Lin's tea`。试着换成另一段带单引号的文本，只改参数数组。连接关闭后，实例会清理本课创建的临时表。

## 依次运行

1. [执行 SELECT 并读取一列](01_select_value.xl)
1. [预处理插入带引号的文本](02_bind_text.xl)
1. [区分 SQL NULL 和空字节值](03_distinguish_sql_null_from_an_empty_byte_value.xl)
1. [关闭连接后读取行和列名](04_keep_mysql_rows_after_closing_the_connection.xl)
1. [在预处理插入中绑定 SQL NULL](05_bind_an_sql_null_in_a_prepared_insert.xl)
1. [读取错误状态后继续查询](06_read_sqlstate_and_retry_with_a_valid_query.xl)

结果中的列值以 `bytes?` 表示。SQL NULL 映射为 `null`，空字符串对应非空引用中的零长度字节。 [Windows 原版对照](../legacy-topics.md)
