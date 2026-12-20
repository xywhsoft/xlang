# appdb

面向应用的 SQLite 文件数据库，依赖 appstorage 和 sqlite。Windows x64、Linux x64 和 Android ARM64 使用同一份源码。数据库位于应用的 data 区，文件名由 `appdb.pathFor(name)` 返回。名称只接受一个符合 `path.isSafeEntry` 的路径分量。

```xl
import appdb

func main(...) as int
    auto db = appdb.open("游戏进度")
    try
        db.migrate(["CREATE TABLE scores (id INTEGER PRIMARY KEY, points INTEGER NOT NULL)"])
        db.transaction(func(appdb.Database tx)
            tx.execute("INSERT OR IGNORE INTO scores VALUES (1, 0)")
            tx.execute("UPDATE scores SET points = points + 10 WHERE id = 1")
        end)
        println(db.query("SELECT points FROM scores WHERE id = 1")[0]["points"])
    finally
        db.close()
    end
    return 0
end
```

## 连接与事务

- `open(name, busyMs = 3000, wal = true)` 创建目录和数据库，开启外键检查。默认要求 WAL 模式，传 false 则保留 SQLite 已有日志模式。设置 busyMs 为零可在发生锁冲突时立即报告错误。请在同一线程内依次使用一个连接，工作线程可各自打开连接。
- `execute(sql)` 在失败时抛出异常。`query(sql)` 收集全部行。用户输入或大量数据用 `prepare(sql)` 和 `sqlite.Statement` 绑定、遍历，并在 finally 中 finalize。未结束的语句会导致 close 抛出异常，释放语句后可重试。
- `transaction(action)` 使用 BEGIN IMMEDIATE，嵌套调用使用 SAVEPOINT。回调正常结束时提交，未处理的异常或提交失败会触发回滚。想要回滚的错误必须传出回调。应用 SQL 不能直接控制事务、附加数据库或改写 PRAGMA。SQL 来自应用自身，不能把这个接口当作执行不可信脚本的沙箱。

## 版本升级

`version()` 读取 user_version。迁移数组中第一个脚本把版本 0 升到 1，后续按位置递增。发布后只在末尾追加脚本。调用 `migrate(steps)` 时先获得写锁，再读版本，依次执行缺少的脚本并更新版本号。整批位于同一个事务中，失败会撤销本次升级。再次执行相同的迁移数组会跳过已应用的版本。遇到比脚本列表更新的数据库时会报错。

## 存档

数据库预留 appdb_saves 表，迁移脚本请勿改名或删除该表。writeSave(key, bytes) 新增或覆盖一个存档。readSave(key) 返回可空的 bytes，缺失时返回 null，空数据返回零长度 bytes。deleteSave(key) 返回是否删除了记录。键是非空文本，允许中文和引号。数据通过绑定参数写入，支持二进制和内嵌零字节。一次读写需要将单个存档放入内存。

存档和业务表可使用同一个事务。示例中两次更新会同时提交或回滚。

```xl
db.transaction(func(appdb.Database tx)
    tx.writeSave("slot1", b"v1\0data")
    tx.execute("UPDATE scores SET points = points + 10 WHERE id = 1")
end)
```

## 备份和恢复

`backup(slot)` 和 `restore(slot)` 操作整个数据库，包括业务表、版本号和所有存档。备份槽名也只允许单个路径分量，文件路径见 `appdb.backupPath(name, slot)`。备份和恢复前须结束本连接的所有预备语句和事务。请在工作线程上运行，并协调其他写入者，避免在恢复时覆盖它们的新数据。

```xl
int pages = db.backup("before-update", func(int copied, int total) as bool
    println(copied, "/", total)
    return true
end)
// 需要回退时再调用
db.restore("before-update")
```

- 备份固定已提交的读快照，使用 [SQLite Online Backup API](https://sqlite.org/backup.html) 分批复制到同目录的临时文件。重新打开副本并关闭 WAL，校验后替换目标。导出时只需复制成功发布的备份文件，不要直接复制正在使用的主库。
- 恢复只读打开备份，在复制前检查存档表字段、`quick_check` 和外键。只恢复本应用可信的备份，这些检查无法验证文件来源或判断业务表是否匹配。恢复旧版本后，在读写业务数据前重新运行 `migrate`。
- 两个操作都返回复制的页数。可选回调在每批 32 页完成后且仍有剩余页时收到已复制页数和总页数。小库可能没有回调。返回 false 或抛出异常会取消操作并向调用方报告异常，保留原备份或回滚当前恢复。回调内不可重入本连接。取消机制见 [sqlite3_backup_finish](https://sqlite.org/c3ref/backup_finish.html)。
