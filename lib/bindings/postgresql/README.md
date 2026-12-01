# PostgreSQL 客户端

使用 PostgreSQL 官方 [libpq](https://www.postgresql.org/docs/current/libpq.html)。`postgresql.connect(connectionInfo)` 建立连接并将客户端字符编码设为 UTF-8。`Connection.query(sql, parameters)` 使用 `PQexecParams` 执行单条语句。参数是 `array<string?>`，`null` 表示 SQL NULL。可以使用 `BEGIN`、`COMMIT` 和 `ROLLBACK` 执行事务，并用 `transactionStatus()` 查询 libpq 的状态。

查询结果复制为语言对象，可在连接关闭后读取。`Result.ok()`、`status`、`sqlState` 和 `errorMessage` 保留命令或查询的诊断。使用 `cell(row, column)` 按零基索引读取可空文本值。参数数组在调用期间投影为 C 指针列表。C 适配只调整 `PQexecParams` 的参数位置，并填入原生文本格式默认值。

首版的 `query` 是同步入口。调用方独占一个连接时可执行查询或关闭连接。查询结果使用文本协议，`COPY` 流不通过此接口执行。

## 构建与范例

`tools/stage_postgresql_extlib.py` 接收同一次构建的 libpq 动态库、开发头文件及许可文件。使用 `--dependency` 提供目标环境需要的额外动态库。生成后，将包根加入 `XLANG_PACKAGE_PATH`，并用 `XLANG_PG_CONNINFO` 提供测试数据库连接串。

```powershell
release/win_x64/xl.exe run lib/bindings/postgresql/examples/query.xl
```

Linux 使用 `release/linux_x64/xl`。在本地测试实例中运行，预期输出 `PostgreSQL query ok`。

`python tools/check_native_extlib.py postgresql --cli release/win_x64/xl.exe --package-root build/pg-packages` 验证语义检查、JIT 和带同批 libpq 的独立 AOT 程序。测试在当前连接中创建临时表，并覆盖参数转义、SQL NULL、事务失败和回滚、SQLSTATE、编码边界以及连接关闭后读取结果。
