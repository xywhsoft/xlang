# lmdb 2.0.0

使用 LMDB 0.9.35 读写现有目录中的默认数据库，按原始字节顺序存储键值。首次以可写方式打开会创建 data.mdb 和 lock.mdb。目录由调用者准备。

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

## 环境与事务

- `Environment(directory, mapSize = 0, readOnly = false)` 接受绝对或相对路径。映射大小单位为字节，传 0 使用 LMDB 的默认或已记录大小，显式设置时至少为 65536。应按数据量和并发快照保留余量，空间不足时结束事务、关闭环境、以更大容量重新打开。只读打开要求已有数据库，仍可能写入锁文件。
- `begin()` 获取独立的只读快照，`begin(write = true)` 开启写事务。只有 `commit()` 提交修改。`abort()` 或析构放弃未提交事务，重复取消安全。尽快结束快照，避免旧页面长期无法回收。
- 每个进程对同一环境只打开一次。本绑定检测重复目录及本环境内的第二个写事务。跨进程写锁等待由 LMDB 管理。环境和事务对象请在单个线程内使用。勿在同进程的其他模块重复打开同一目录。
- `sync()` 强制同步可写环境。`close()` 禁止新事务，已有事务仍可结束，最后一个事务结束后才释放映射。先关闭事务再关闭环境，随后才能安全删除目录。
- 仅覆盖使用标准字节排序的默认库。命名子库、多值排序、自定义比较器、在线扩容和跨线程共享不在本次验证范围。请勿把带命名子库的主库当作普通键值表编辑。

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

脚本核对上游源码包摘要，在外部目录构建动态库和独立的 mdb_load、mdb_dump，解包后运行原用例、教程、范例与事务测试。上游工具向 JIT 和 AOT 分别提供数据库，并将处理结果导出逐项核对。候选携带上游 LICENSE、COPYRIGHT。解包后将 `XLANG_PACKAGE_PATH` 指向解包的 `extlibs`，执行 `xl run lib/bindings/lmdb/examples/ledger.xl`。部署 AOT 程序时请附带 native 目录下的动态库。
