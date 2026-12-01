# MySQL 客户端

使用 [MariaDB Connector/C](https://mariadb.com/docs/connectors/mariadb-connector-c) 连接 MySQL。`Connection.query` 执行同步单条 SQL 并读取缓冲结果。`executePrepared` 使用真正的 MySQL 预处理协议执行无结果集语句，接受可空文本参数。通过 `START TRANSACTION`、`COMMIT`、`ROLLBACK` 使用事务。

`Result.cell()` 返回独立的可空字节串，保留 SQL NULL、空串和二进制 NUL。状态提供 Connector/C 错误码、SQLSTATE 和诊断。连接关闭后仍可读取结果快照。存储过程有多个结果时，`query()` 返回首个结果并清理后续结果，后续结果的错误仍会返回给调用方。

使用 `tools/stage_service_extlib.py mysql` 构建候选。范例需要独立测试数据库，它从 `XLANG_MYSQL_HOST`、`XLANG_MYSQL_PORT`、`XLANG_MYSQL_USER`、`XLANG_MYSQL_PASSWORD` 和 `XLANG_MYSQL_SOCKET` 获取连接设置。`examples/query.xl` 预期输出 `MySQL query ok`。`test/integration.xl` 使用临时表覆盖参数、二进制结果、错误和回滚。

Linux 的 Connector/C 若将 `caching_sha2_password` 或 `sha256_password` 编译为独立插件，请在打包时用 `--plugin` 提供同批次的插件文件。连接从扩展库的原生目录加载这些插件。

首次打开连接时，绑定会串行初始化 Connector/C。每个连接由单一线程使用，跨线程共享连接时由调用者负责同步。
