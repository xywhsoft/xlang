# 本机 MongoDB 练习

[返回扩展库路线](../README.md)

准备 xlang 0.6.2、MongoDB 扩展 2.0.0 和一个独立的本机 MongoDB 测试实例。让测试实例监听 `127.0.0.1`。默认连接到端口 `27017`，若使用其他端口或测试凭据，在当前终端设置 `XLANG_MONGODB_URI`。第二课还需通过 `XLANG_MONGODB_TEST_DB` 指定可写的测试数据库名。[MongoDB 手动运行文档](https://www.mongodb.com/docs/manual/administration/run-mongodb-manual/)

从仓库根目录运行以下命令。从发行目录运行时，编译器改为 `./xl.exe` 或 `./xl`。

```powershell
./release/win_x64/xl.exe run examples/learn/extlibs/mongodb/01_ping.xl
./release/win_x64/xl.exe run examples/learn/extlibs/mongodb/02_find_document.xl
```

```sh
./release/linux_x64/xl run examples/learn/extlibs/mongodb/01_ping.xl
./release/linux_x64/xl run examples/learn/extlibs/mongodb/02_find_document.xl
```

第一课输出 `ping ok`，第二课输出 `tea`。把第二课的查询 `_id` 改为 `coffee`，查询仍成功，结果没有匹配文档，程序输出 `no document`。第二课每次创建自己的集合，结束前删除该集合并关闭连接。
