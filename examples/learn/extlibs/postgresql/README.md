# 本机 PostgreSQL 练习

[返回扩展库路线](../README.md)

准备 xlang 0.6.2、PostgreSQL 扩展 2.0.0，以及独立的本机 PostgreSQL 测试实例。为课程准备一个测试数据库和能连接的账号。回滚课还需要数据库的 `TEMP` 权限。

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
