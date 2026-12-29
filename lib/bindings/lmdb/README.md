# lmdb 2.2.0

使用 [LMDB 0.9.35](https://github.com/LMDB/lmdb/tree/LMDB_0.9.35/libraries/liblmdb) 读写现有目录中的默认库或多个命名子库，按原始字节顺序存储键值。首次以可写方式打开会创建 data.mdb 和 lock.mdb。目录由调用者准备。

```xl
import lmdb

auto env = lmdb.Environment("store", mapSize = 67108864)
try
    auto txn = env.begin(write = true)
    try
        txn.put(b"user:1", Buffer("小林").toBytes())
        txn.put(b"user:2", b"")
        txn.commit()
    finally
        txn.abort()
    end
    auto snapshot = env.begin()
    try
        auto value = snapshot.get(b"user:1")
        if value != null then println(Buffer(value).text()) end
    finally
        snapshot.abort()
    end
finally
    env.close()
end
```

## 在多个子库之间提交或回滚

[余额和流水范例](examples/transfer.xl) 在临时目录里建立两个子库。在同一写事务中更新余额、写入流水，再从同一个只读快照核对两边的数据。运行 `xl run examples/transfer.xl` 即可验证，成功时无输出。

```xl
import lmdb

auto env = lmdb.Environment("store", databases=["库存", "销售"], createMissing=true)
try
    auto txn = env.begin(write=true, database="库存")
    try
        txn.put(b"tea", b"18")
        txn.useDatabase("销售")
        txn.put(b"order-7", b"tea:2")
        txn.commit()
    finally
        txn.abort()
    end
finally
    env.close()
end
```

- 提供 `databases` 时，环境在打开阶段把所有子库句柄一起登记。名称区分大小写，每个名称为 1 至 511 个 UTF-8 字节，不含 NUL，最多登记 1024 个不同名称。重新打开时可只列需要的子库。
- `createMissing` 默认为 false。只读环境不能创建子库。可写环境显式传 true 时，在同一事务中创建所有缺少的子库。若某个名称冲突或库的排序方式不兼容，撤销该次所有创建。创建事务独立于后续的数据事务。
- 命名模式下，`begin(write=false, database="库名")` 要求明确指定已登记的库。使用 `txn.useDatabase(name)` 切换时保留事务的快照和未提交修改。换库会重置游标，指定未登记的名称抛出 `ValueError`，原游标不变。读写、计数和游标只针对当前库，`commit()` 和 `abort()` 作用于整笔事务。
- 命名模式下主库存放子库目录，绑定禁止切回主库。请勿用默认模式修改带有子库目录的数据库。不要从其他进程删除正在使用的子库。

## 复制整个数据库

`env.copyTo(directory, compact=false)` 调用 [LMDB 的 mdb_env_copy2](https://github.com/LMDB/lmdb/blob/LMDB_0.9.35/libraries/liblmdb/lmdb.h)，同步复制整个环境。目标目录须已存在、可写且为空。不会覆盖已有备份。成功后可用 `lmdb.Environment(directory, readOnly=true)` 打开副本，锁文件在需要时重新创建。

```xl
auto source = lmdb.Environment("store", readOnly=true)
try
    source.copyTo("empty-backup", compact=true)
finally
    source.close()
end
```

- 默认复制保留空闲页，`compact=true` 省去空闲页并重新编号，通常需要更多计算。两种方式都保留二进制键值和全部命名子库，即使当前环境仅登记了部分子库。按命名模式访问副本时仍需提供对应的 `databases`。
- 复制读取开始时的已提交状态，已有读事务仍可持有较早的快照。请先结束当前环境的写事务，避免复制等待自身写锁。只读环境也可复制。其他进程在复制期间持续写入可能使源文件增长，请预留空间。
- 只有调用正常返回才能使用副本。写入中断或磁盘空间不足时可能留下不完整的文件，请换用新的空目录再试。[可运行范例](examples/backup.xl)在临时目录内创建压缩副本，更新原库后再打开副本核对旧值。

## 环境与事务

- `Environment(directory, mapSize = 0, readOnly = false, databases = [], createMissing = false)` 接受绝对或相对路径。映射大小单位为字节，传 0 使用 LMDB 的默认或已记录大小，显式设置时至少为 65536。应按数据量和并发快照保留余量，空间不足时结束事务、关闭环境、以更大容量重新打开。只读打开要求已有数据库，仍可能写入锁文件。
- `begin()` 获取独立的只读快照，`begin(write = true)` 开启写事务。只有 `commit()` 提交修改。`abort()` 或析构放弃未提交事务，重复取消安全。尽快结束快照，避免旧页面长期无法回收。
- 每个进程对同一环境只打开一次。本绑定检测重复目录及本环境内的第二个写事务。跨进程写锁等待由 LMDB 管理。环境和事务对象请在单个线程内使用。勿在同进程的其他模块重复打开同一目录。
- `sync()` 强制同步可写环境。`close()` 禁止新事务，已有事务仍可结束，最后一个事务结束后才释放映射。先关闭事务再关闭环境，随后才能安全删除目录。
- 仅覆盖标准字节排序。多值排序、自定义比较器、在线扩容、删除子库和跨线程共享未提供。

## 数据与游标

- 键为 1 到 511 字节，值允许空字节串。键和值都可含零字节。`get(key)` 返回独立的 `bytes` 副本，缺失时为 `null`。`count()` 和 `pageSize()` 获取该事务视图中的记录数和实际页大小。
- `put(key, value, overwrite = true)` 默认允许覆盖。传入 false 且键已存在时返回 false。`remove(key)` 删除已有键时返回 true。参数错误抛出 `ValueError`。原生写入或删除出错时自动取消事务并抛出 `RuntimeError`，包含错误码。
- 每个事务一个游标。`first()`、`last()`、`seek(key)` 分别定位首项、尾项和首个大于等于给定键的项。`next()`、`prev()` 从当前位置移动。结果为包含 `key`、`value` 副本的 `Entry`。没有记录时返回 `null`。越界或尝试写入后需要重新定位，单键读取不移动游标。
- 兼容 1.0 的 16 个辅助函数。`encodeKV` 继续采用两字节大端键长、UTF-8 键、四字节大端值长、UTF-8 值的十六进制表示。这是独立文本记录格式。`pageSize()` 和 `maxDbsDefault()` 保留历史常量，实际页大小请从事务读取。

## 验证

在仓库根目录使用 Python 3.12、gcc 和支持 C++17 的 g++，Windows 使用 MinGW-w64。

```text
python -B tools/check_lmdb_extlib.py --work D:/xlang-dev-materials/core-extlibs --fetch --verify-rebuild
```

脚本核对上游源码包摘要，在外部目录构建动态库和独立的 mdb_load、mdb_dump，解包后运行原用例、教程、范例与事务测试。上游工具向 JIT 和 AOT 分别提供数据库，并将处理结果导出逐项核对。[跨进程快照测试](test/snapshot.xl)在只读事务仍持有旧版本时，另起 mdb_load 进程更新库存，核实新旧事务各自看到的内容，再跨库提交并用 mdb_dump 分库导出比对。[命名子库测试](test/named.xl)覆盖中文名称、创建失败回滚、切库与游标生命周期。候选携带上游 LICENSE、COPYRIGHT。解包后将 `XLANG_PACKAGE_PATH` 指向解包的 `extlibs`，执行 `xl run lib/bindings/lmdb/examples/ledger.xl`。部署 AOT 程序时请附带 native 目录下的动态库。
