# 本机 PostgreSQL 练习

[返回扩展库路线](../README.md)

准备 xlang 0.6.2、PostgreSQL 扩展 2.0.0，以及独立的本机 PostgreSQL 测试实例。为课程准备一个测试数据库和能连接的账号。使用临时表的回滚课与命令标签课需要数据库的 `TEMP` 权限。

在当前终端通过 `XLANG_PG_CONNINFO` 提供 libpq 连接串。使用本机 TCP 时，连接串的结构如下。按实例替换端口、数据库名和账号，经本地配置提供测试凭据。

```text
host=127.0.0.1 port=5432 dbname=xlang_learning user=xlang_lesson
```

Linux 也可以将 `host` 设为该实例的 Unix 套接字目录。

从仓库根目录执行以下命令。Linux 把编译器改为 `./release/linux_x64/xl`。从发行目录运行时，用 `./xl.exe` 或 `./xl`。

```powershell
./release/win_x64/xl.exe run examples/learn/extlibs/postgresql/01_read_cell.xl
./release/win_x64/xl.exe run examples/learn/extlibs/postgresql/02_bind_nullable_values.xl
./release/win_x64/xl.exe run examples/learn/extlibs/postgresql/03_rollback.xl
./release/win_x64/xl.exe run examples/learn/extlibs/postgresql/04_read_sqlstate.xl
```

| 课程 | 预期输出 |
| --- | --- |
| 读取单元格 | `item`、`tea` |
| 绑定参数 | `Lin's tea`、`SQL NULL` |
| 回滚事务 | `1`、`0` |
| 查询错误 | `22012`、`42` |

把绑定课的第二个参数从 `null` 改为空字符串，第二行会变成空行。回滚课的表属于该次连接，程序关闭连接后实例会自动清理。

## 依次运行

1. [读取列名和单元格](01_read_cell.xl)
1. [绑定文本和 SQL NULL](02_bind_nullable_values.xl)
1. [回滚插入并查看行数](03_rollback.xl)
1. [读取 SQLSTATE 并继续查询](04_read_sqlstate.xl)
1. [区分 SQL NULL 和空字符串](05_distinguish_sql_null_from_an_empty_string.xl)
1. [关闭连接后读取结果快照](06_keep_query_results_after_closing_postgresql.xl)
1. [回滚失败的事务再继续查询](07_recover_from_an_error_inside_a_transaction.xl)
1. [查看命令标签和受影响行数](08_read_the_command_tag_and_affected_row_count.xl)

查询以 `$1` 等占位符接收绑定参数。在事务中遇到 SQL 错误时，先回滚，再继续对同一连接发出查询。 [PostgreSQL 命令执行文档](https://www.postgresql.org/docs/current/libpq-exec.html) · [Windows 原版对照](../legacy-topics.md)
