# 本机 MongoDB 练习

[返回扩展库路线](../README.md)

准备 xlang 0.6.2、MongoDB 扩展 2.0.0 和一个独立的本机 MongoDB 测试实例。让测试实例监听 `127.0.0.1`。默认连接到端口 `27017`，若使用其他端口或测试凭据，在当前终端设置 `XLANG_MONGODB_URI`。带集合的课程通过 `XLANG_MONGODB_TEST_DB` 选择可写的测试数据库，需要创建和删除集合的权限。 [MongoDB 手动运行文档](https://www.mongodb.com/docs/manual/administration/run-mongodb-manual/)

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

## 依次运行

1. [发出 ping 并检查命令成功](01_ping.xl)
1. [插入一份文档后按 ID 查询](02_find_document.xl)
1. [关闭连接后读取命令回包](03_read_a_command_reply_after_closing_the_client.xl)
1. [识别成功查询但没有匹配文档](04_distinguish_a_missing_document_from_a_failed_query.xl)
1. [用 JSON 生成含引号的查询值](05_build_a_filter_for_an_id_containing_quotes.xl)
1. [处理重复键并读回原文档](06_report_a_duplicate_key_and_read_the_original_document.xl)

检查 `Reply.ok()` 后再读取 `document`。第三课的命令回包采用规范扩展 JSON，其中 `$numberDouble` 的值是十进制文本。成功查询时，`document == null` 表示没有匹配项。每节写入课使用自己创建并清理的集合。 [MongoDB 扩展 JSON](https://www.mongodb.com/docs/manual/reference/mongodb-extended-json/) · [Windows 原版对照](../legacy-topics.md)
