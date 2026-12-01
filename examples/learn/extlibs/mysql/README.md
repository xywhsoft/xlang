# 本机 MySQL 练习

[返回扩展库路线](../README.md)

准备 xlang 0.6.2、MySQL 扩展 2.0.0 和一台独立的本机 MySQL 测试实例。第一课只需测试账号能够连接。第二课需要可访问的测试数据库和 `CREATE TEMPORARY TABLES` 权限。

在当前终端用 `XLANG_MYSQL_USER` 和 `XLANG_MYSQL_PASSWORD` 提供测试凭据，用 `XLANG_MYSQL_TEST_DB` 指定第二课的数据库名。TCP 连接固定用 `127.0.0.1`，默认端口为 `3306`，可用 `XLANG_MYSQL_PORT` 覆盖。Linux 使用 Unix 套接字时，用 `XLANG_MYSQL_SOCKET` 指定测试实例的套接字路径。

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
