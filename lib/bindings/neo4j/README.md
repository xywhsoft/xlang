# neo4j 2.1.0

通过 [Neo4j Query API v2](https://neo4j.com/docs/query-api/current/) 执行参数化 Cypher 语句及[显式事务](https://neo4j.com/docs/query-api/current/transactions/)。使用标准库的 HTTP/1、TLS、Basic 身份认证和 JSON，无需在客户端安装 Java。

## 从查询开始

[只读范例](examples/station.xl) 在本机 HTTPS 服务上查询两个参数，命令的三个参数是 HTTPS 端口、保存密码的文件和 DER 格式的受信任根证书。示例假设使用 `neo4j` 账号，密码文件中不含尾随换行。

```powershell
xl run examples/station.xl -- 7473 D:/private/neo4j.pass D:/private/root.der
```

下列函数接受一个已连接的客户端，创建两座站点和一条有向路线。每次运行都会新增数据。

```xl
import neo4j

func addRoute(neo4j.Client db, string start, string finish)
    db.begin()
    try
        string query = "CREATE (a:Stop {name:$a})-[:ROUTE]->(b:Stop {name:$b}) RETURN a, b"
        auto result = db.query(query, {"a":start, "b":finish})
        assert result.counter("nodesCreated") == 2
        db.commit()
    finally
        if db.inTransaction() then db.rollback() end
    end
end
```

## 连接与结果

- `Client(user, password, host="127.0.0.1", port=7474, database="neo4j", tls=null, timeoutMs=30000)` 使用 HTTP 或 HTTPS 端口。主机名不含协议和端口。仅回环地址 `127.0.0.1` 和 `::1` 允许明文，其他主机必须提供 `TlsClientContext`，按主机名验证证书。不要把真实密码写入源码、URI 或命令行。
- `query(statement, parameters)` 执行一条语句。参数可省略，传入时必须是字典。值以 JSON 发送。请用参数传递数据，避免把外部内容拼进 Cypher。
- `rowCount()`、`columnCount()`、`column(index)` 描述结果。用 `value(row, index)` 或 `get(row, name)` 访问单元格，下标从 0 开始。查询返回的节点、关系、列表、路径和空值都保留为服务端的 JSON 结构。节点的属性可通过 `result.get(0, "a")["properties"]` 取出。
- `counter(name)` 读取整数更新统计，例如 `nodesCreated`、`relationshipsCreated`。读取不存在的计数器、列或越界的行会抛出 `ValueError`。结果在客户端关闭后仍可读取。

## 跨客户端传递书签

如果第二个客户端需要看到第一个客户端已提交的更改，可以把 [Query API 书签](https://neo4j.com/docs/query-api/current/bookmarks/)随下一次查询发送。以下两个客户端连接同一数据库。

```xl
sender.query("CREATE (:Parcel {batch:$batch})", {"batch":"A01"})
auto marks = sender.lastBookmarks()
assert marks.length > 0
auto result = receiver.query("MATCH (p:Parcel {batch:$batch}) RETURN count(p) AS n", {"batch":"A01"}, bookmarks=marks)
println(result.get(0, "n"))
```

- `lastBookmarks()` 返回最近一次成功自动提交或显式提交的书签副本。初始状态或自动提交应答未提供书签时返回空数组。修改副本不会改变客户端状态。
- `query(..., bookmarks=marks)` 用于自动提交。显式事务请在 `begin(bookmarks=marks)` 时传入，事务中的语句不能再附加非空书签列表。只接受非空字符串组成的数组。省略参数、传入 null 或空数组均不发送书签。客户端不自动附加历史书签。
- 事务中的中间结果、回滚和失败不会覆盖上次确认的书签。提交应答丢失时，旧书签不能证明这次写入是否成功。按下文的方法核对数据库。

[交接范例](examples/handoff.xl)接收本机 HTTP 端口、密码文件和唯一批号。请在专用测试库运行。发件端创建一个包裹节点并交出书签，收件端带着书签启动事务并签收。发件端再使用收件端的提交书签查询状态。范例保留该节点，每次运行请使用不同批号。

## 事务和失败处理

- 每个客户端串行使用，默认自动提交。调用 `begin()` 后的查询共享一个事务，直到 `commit()` 或 `rollback()`。不支持嵌套。请在 `finally` 中调用 `close()`，关闭时会尝试回滚未提交的事务，需要明确确认时请先显式回滚。
- 成功的 HTTP 状态也可能包含查询错误，客户端检查完整响应。HTTP 和结果格式异常抛出 `IOError`，连接、TLS 和超时异常向调用方传播。语句出错后客户端拒绝继续在该事务读写，调用 `rollback()` 清理后可复用。已结束的事务会按服务器返回的事务错误码或明确的缺失提示识别。
- 提交请求发出但没有拿到提交确认时，写入结果未知。客户端不会重发，并拒绝后续查询。请关闭客户端并使用新连接核对数据库。客户端也不会跟随重定向或自动重试写入。
- 单次请求最多 4 MiB，响应最多 16 MiB，结果全部载入内存。当前验证覆盖单实例、基本 JSON 数据和两个客户端之间的书签传递。集群路由、跨实例等待和带类型的扩展 JSON 尚未验证。未实现原生 Bolt 会话。旧版的消息名称、URI 和标签等七个辅助函数保留原调用方式。

## 复查

使用 Python 3.12+ 和 `cryptography`，从仓库根目录执行以下命令。

```powershell
python -B tools/core_package_store.py --store D:/xlang-dev-materials/core-extlibs/packages --check neo4j --fetch
```

验证器校验 Neo4j Community 5.26.21 和 Temurin JRE 21.0.11+10 的下载摘要。只在外部目录启动带身份认证的 Windows x64 临时数据库，HTTP、HTTPS 和 Bolt 均绑定到回环地址。Python 写入种子数据并核对最终节点、关系和精确的 64 位属性。另测异常响应、丢失的提交应答及事务状态。数据库、运行时、证书和密码不进入扩展包。其他平台待验证。
