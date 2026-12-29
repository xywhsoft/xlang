
## 直接读写扫描记录中的两个字段

[调整发货月台](examples/decode_manifest.xl)把记录中的运单号和月台号直接作为键和值，
改派时从快照读取原月台，从数据库读取新月台。默认使用内存数据库，设置
`XLANG_KV_PATH` 后可在新目录中运行。

- `Database.put(key, value)` 和 `putStatus` 可以接收两个 `Slice`，允许两个字段共享同一份输入。
  `remove`、`removeStatus`、`get` 和 `getStatus` 可以接收单个 `Slice` 键。
  写操作的末尾可以传 `WriteOptions`，读操作可以传 `ReadOptions`。
- `Snapshot.get(key)` 和 `getStatus` 也接受 `Slice`。查询结果独立于原记录和视图游标。
  视图只在这次调用中借用原始数据，不会先用 `data()` 复制字段。写入仍按 LevelDB 的规则复制数据。
- 保留嵌入的零字节。空键与空值都有效。查不到键时，`get` 返回 `null`，
  `getStatus` 返回 `isNotFound()` 为真的状态与 `null`。其他读取错误会让 `get` 抛出异常。
  读取选项中的快照必须来自同一数据库。

## Database operations with native status

Use `db.getStatus(key, reads)` for a pair of `Status` and optional bytes.
A successful empty value has `status.ok()` and a non-null, zero-length result.
A missing key has `status.isNotFound()` and null data. Other failures also
return null data. Inspect the status category and its owned `detail` bytes
before deciding whether to retry. The original throwing methods remain available.

```xl
auto status, value = db.getStatus(b"note")
if status.isNotFound() then
    println("Use the default note")
elseif status.ok() then
    println("Stored bytes", (value ?? b"").length)
else
    println("Read failed", int(status.code))
end
```

`db.putStatus(key, value, writes)`, `db.removeStatus(key, writes)` and
`db.writeStatus(batch, writes)` return a status. Omit the final options
argument to use the database defaults. Deleting a missing key succeeds.
`snapshot.getStatus(key)` uses the retained snapshot even after closing the
database. Closed handles and snapshots from another database remain usage
errors and raise exceptions. The adapter copies status details including
embedded NUL bytes before releasing the C++ result.

Run `examples/optional_note.xl` with `XLANG_KV_PATH` pointing to a fresh
directory. The example distinguishes inheriting a default note from
intentionally hiding it with an empty value.

The C ABI exposes opaque handles for the database and options. These
status methods use the exact handle layouts of the two pinned LevelDB 1.23
builds. The staging tool checks the vendor library digest before compiling.

### Open, repair and destroy

Use `auto state, db = leveldb.openStatus(path, exclusive=true)` to create
a catalog only if it does not exist. On failure the database is null.
`createIfMissing=false` prevents accidental creation. In LevelDB 1.23 an
absent database in this mode and an already existing database in exclusive
mode both produce InvalidArgument. An open database may retain its lock
while a snapshot or iterator survives. Check `state` before using the handle.
`examples/start_catalog.xl` uses a fresh `XLANG_KV_PATH` for this workflow.

Pass an `OpenOptions` object as the second argument to specify a custom
environment or other settings. Both overloads accept `syncWrite`.
`leveldb.repairStatus(path, options)` and `leveldb.destroyDatabaseStatus(path, options)`
return the SDK status. Omit the options to use defaults. Close all users
and back up the directory first. Repair can discard data and destroy
removes the database. Invalid paths containing NUL and closed options
are usage errors and still throw.

### 用自定义 DB 检查库存

[盘点范例](examples/stock_review.xl)要求将 `XLANG_KV_PATH` 指向一个新的目录。
它先写入 A17 的库存 24，再以 `writeGuard()` 打开数据库。程序尝试将数量改成零，
核对状态为 `NotSupported`，并确认原值仍是 24。

`openWithProvider(path, options, provider, syncWrite)` 返回状态和可空数据库。
内置写入限制拒绝 `Put`、`Delete`、`Write`。普通写入方法抛出异常，
`putStatus`、`removeStatus`、`writeStatus` 则保留原生状态。读取、快照、
迭代器、属性、大小估计和手动压缩都转发给底层数据库。打开过程仍会加锁，
可能创建文件、恢复日志或压缩数据。需要保护原始目录时请先制作副本。

自定义策略通过 [C++ 工厂](include/leveldb_dependencies_abi.h) 提供 `XlLevelCppDatabase`，
示例见 [原生实现](test/leveldb_providers.cc) 和 [调用代码](test/leveldb_providers.xl)。
请使用相同的 LevelDB 1.23 头文件、运行库与 C++ ABI。

- 数据库打开成功后同步调用一次 `create(state, delegate)`。工厂记录和状态在这次调用期间借用。
  返回新分配的 `leveldb::DB` 子类实例。若需长期访问工厂状态，实例必须自行保持其有效。
- 实例借用底层数据库，不负责删除它。返回空指针、直接返回底层数据库或抛出异常时，
  适配层释放打开的数据库和锁。已发生的磁盘操作不会回滚。运行时虚方法和析构函数不得抛出异常。
- 快照和迭代器可在上层句柄关闭后继续使用。最后一个引用释放时，依次销毁自定义实例、
  底层数据库及选项依赖。使用同一原生句柄时，调用方须协调并发操作与关闭。

## LevelDB batches, snapshots, and iterators

- Create a `WriteBatch` to queue `put` and `remove` calls. `Database.write(batch)` commits the
  entire batch atomically using the database's sync setting. The batch is reusable after
  a write, and `clear` resets it. `append` copies another batch's operations in order.
- `Database.snapshot(verifyChecksums=false, fillCache=true)` captures a stable read view.
  Use `Snapshot.get` and `Snapshot.iterator` to read it. A snapshot and an iterator each
  keep the native database open. Release them before reopening its path.
- `Database.iterator(verifyChecksums=false, fillCache=true)` captures the visible keys at
  creation. It starts unpositioned. Call `first`, `last`, or `seek` before reading.
  `seek` uses LevelDB's lower-bound ordering. Check `valid` after each move and
  `checkStatus` after traversal. Calling `next`, `previous`, `key`, or `value` without a
  current entry raises an error. Each returned key or value owns one copy of the native
  slice so it remains readable after a move or close.
- `close` is idempotent. Close each child when finished. Coordinate closing a child
  or database with calls that use that same object. Coordinate mutation of a shared
  write batch or iterator with other calls on it.

`WriteBatch.assign(source)` replaces the contents without invalidating an outstanding
native handle. `approximateSize()` reports LevelDB's encoded size, including its
header. The count helps choose a flush threshold in [the batch example](examples/batch_budget.xl).
It does not predict disk usage. `visitStatus(visitor)` returns both the native
`Status` and the first nonzero visitor result. A nonzero result suppresses later
visitor calls. LevelDB can still check the remaining records. Exceptions propagate
after the synchronous visit. Do not retain the borrowed slices beyond the call.

`Iterator.status()` preserves the driver's status category and counted message.
An exhausted iterator can have an OK status. The native batch, iterator, environment, option,
comparator and filter methods use the C handle definitions from LevelDB 1.23 `db/c.cc`. Keep the staged engine,
C++ runtime and bridge together. Revalidate the handle ABI and update the library
hashes in the staging tool before changing the engine build.

Run `xl run examples/snapshot.xl` with `XLANG_KV_PATH` set to a fresh directory,
as for the basic example. It verifies that a snapshot and its iterator still see
the original bytes after a batch replaces the current value. The example prints
`leveldb snapshot ok` and releases its handles before returning.

## Options and maintenance

- `OpenOptions()` starts with LevelDB's defaults, including `createIfMissing=false`.
  Configure creation, exclusive opening, paranoid checks, buffer and block sizes,
  the maximum number of open files, block restart interval, maximum file size
  and compression, then pass the options to `open(path, options)`.
- Pass `ReadOptions` to `get` or `iterator` to control checksum verification and
  cache population. `setSnapshot(snapshot)` retains that snapshot until it is
  replaced, cleared by `setSnapshot()` or released by `close()`. An attached
  snapshot can only be used with its original database. An iterator keeps its
  captured view after its options are changed or closed.
- Pass `WriteOptions` to `put`, `remove` or `write` to select synchronous writes
  for that call. Coordinate closing or changing shared options with other calls
  that use them.
- `property(name)` returns null for an unknown property such as
  `leveldb.no-such-property`. `compact(start, limit)` accepts nullable bounds;
  `null` leaves a bound open and empty bytes select an actual empty key.
  `approximateSizes(starts, limits)` returns the estimated on-disk byte count
  for each corresponding pair of keys. The arrays must have the same length.
- `repair(path, options?)` and `destroyDatabase(path, options?)` run the upstream
  directory operations. Release the database, snapshots, iterators and any
  read options holding snapshots before operating on a path.
- `WriteBatch.visit(visitor)` visits operations in order. The callback receives
  a borrowed key, a borrowed value and an integer that is 1 for puts or 0
  for deletes. A delete has an empty value view. Save the `copy` property to
  retain bytes. A nonzero return stops further callback delivery and becomes
  the traversal result. The visitor cannot mutate, close or commit that batch.

Run `xl run examples/maintenance.xl` with `XLANG_KV_PATH` set to a fresh directory.
It configures the database, writes data, compacts its files, and queries a range
estimate and statistics. It prints `leveldb maintenance ok`.

## Open-time dependencies and native providers

`Cache(capacity)`, `Environment()` and `FilterPolicy(bitsPerKey)` create a
shareable LRU cache, a default environment handle and a Bloom filter. An explicit
environment can report its upstream test directory with `testDirectory()`.
An `OpenOptions` instance retains each resource set on it. Every database keeps
its own references to the selected resources at open. Replacing an option or
closing the original handles and options leaves earlier databases usable.
The retained objects are released after the last database reference, including
references held by its iterators and snapshots.

`Comparator(ComparatorProvider)`, `FilterPolicy(FilterProvider)` and
`Logger(LoggerProvider)` accept native providers with the exact signatures in
`include/leveldb_dependencies_abi.h`. The provider descriptor is read during
construction. A successful construction takes ownership of its state, including
the obligation to call its destructor exactly once. Keep the provider's native
code loaded through that destructor. Comparators and filters must work on
LevelDB's background threads. The comparator name and ordering must match when
reopening the database. Filter output must be allocated with a C allocator
compatible with the linked LevelDB's `free`. The logger provider supplies a
valid `leveldb_logger_t*` from its matched native SDK. The LevelDB 1.23 C API
offers the logger setter and leaves logger construction to a native provider.
`setFilterPolicy()` and `setLogger()` clear those dependencies for future opens.
Coordinate mutation or closing of shared options with calls that use them.

Run `xl run examples/dependencies.xl` with `XLANG_KV_PATH` set to a fresh
directory. It closes the resource handles and the open options, then uses
the database and prints `leveldb dependencies ok`. Use
`tools/check_leveldb_providers.py --cli <xl> --package-root <packages> --sdk-headers <1.23/include>`
to build the matched C++ test provider and verify callback delivery and final
release in JIT and standalone AOT.

## 读取后台压缩日志

`MemoryLogger(records=128, limit=1024)` 将 LevelDB 的诊断消息留在内存中。
[发货复核](examples/dispatch_trace.xl)只保留最近两条记录，
再将数量和放行结果成批存入 `XLANG_KV_PATH` 指定的新数据库。
[压缩测试](test/leveldb_log_compaction.xl)演示如何通过 `options.setLogger(log)`
接收数据库的后台日志。先指定日志，再打开数据库。后续替换选项只影响新开的数据库。

- `records` 是保留的条数，`limit` 是单条消息的字节上限。两者均为 1 到
  65,536 的整数，乘积不超过 16 MiB。除此之外还有每条的元数据、结束符及
  一个用于格式化的备用位置。初始化时分配，队列满后淘汰最早的未读记录。
- `writeLine(message)` 原样写入文本。百分号无需转义。含零字节的输入会抛出
  `ValueError`。引擎通过 C++ 的 `Logv` 回调写入，后台线程不调用 xlang。
- `take()` 返回消息字节副本、从 1 开始的序号和截断标记，并移除最早的未读记录。
  空队列返回 `null, 0, false`，空消息仍有序号。消息没有额外时间戳和换行。
  截断按字节计算，可能落在多字节字符中间。原生复制分配失败时保留原记录。
- `activity()` 返回快照。`received` 累计成功入队的条数，
  `pending` 是当前未读条数，`evicted`、`truncated` 和 `rejected` 分别累计
  淘汰、截短和原生写入失败的次数。读取快照不会清零。
- 数据库和打开选项持有独立引用。需要收齐后台消息时，先关闭数据库及其游标和
  快照，再读完剩余记录，最后关闭日志。不要并发关闭正在使用的 xlang 句柄。
  从日志取出的字节副本可在关闭后继续使用。

## Key order and filter policies

- `Comparator()` selects the SDK bytewise order. Its `name()`, `compare(a,b)`,
  `shortestSeparator(start,limit)` and `shortSuccessor(key)` handle binary
  keys. The shortening methods return independent bytes. Custom comparators
  created through the LevelDB C API leave the key unchanged in these two
  methods. Use `options.setComparator(leveldb.Comparator())` to restore the
  default for future opens. Reopen existing databases with their original order.
- `FilterPolicy(bitsPerKey).createFilter(keys, prefix=b"")` appends encoded
  bytes to the optional prefix. Give `keyMayMatch` the filter portion without
  the prefix. A negative result rules out a key in that exact key set. A
  positive result requires a database check. Rebuild after inserting keys.
  Native providers expose the same methods and `name()`. The C provider
  adapter in 1.23 needs at least one key. The built-in Bloom filter accepts
  an empty array.
- `OpenOptions.settings()` returns a snapshot of numeric options including
  the compression mode and boolean fields encoded as C integers.
  `setReuseLogs(true)` asks the SDK to reuse logs when opening an existing
  database. Whether it reuses a particular file depends on recovery and the
  environment's append support.

Set `XLANG_KV_PATH` to a fresh directory and run
`xl run examples/catalog_filter.xl` to check product codes against a small
catalog. The differential test in `test/leveldb_policies.cc` compares key
shortening and Bloom filter bytes against the pinned C++ library.

### C++ comparators and filters

[Route an index lookup](examples/index_route.xl) writes five aisle keys to a fresh
database under `XLANG_KV_PATH`. It chooses a separator between the last A key
and the first C key. Seeking to `aisle/B` reaches the first record on the
right, with two records to its left and three on the right.

For a matched native implementation, pass a `CppComparatorProvider` to
`Comparator` or a `CppFilterProvider` to `FilterPolicy`. Their records in
`include/leveldb_dependencies_abi.h` take a typed base pointer, an opaque
owner and a destruction function. Supply the base pointer through a normal
C++ conversion. A multiple-inheritance implementation may have a different
address from its owner. All components must use the same LevelDB version,
C++ ABI and compatible standard library.

- The constructor copies the pointers and takes ownership of the state only
  on success. Do not reuse a transferred record. Keep the provider module
  loaded while any database, standalone table, iterator or option can still
  reference the implementation. Callbacks can run on LevelDB worker threads.
  Use thread-safe native code and keep exceptions inside the provider.
- A C++ comparator supplies both shortening operations. A C++ filter may
  receive zero keys and must append to the supplied string. Returning a
  false negative for an inserted key can hide existing data.
- The provider test in `lib/bindings/kv_native/test/leveldb_providers.cc`
  shows both interfaces on secondary bases. Its xlang companion checks
  that database and table handles outlive the original policy wrappers.

## Binary keys and ranges

[Scan tenant keys](examples/tenant_keys.xl) seeks to a bytewise prefix,
checks the prefix on each key and estimates the space used by that interval.
Set XLANG_KV_SHOW_ESTIMATE=1 to print the optional disk estimate.

- `Slice(value)` retains the full byte string, including zero bytes.
  `view(start=0, length=-1)` shares the storage with its own cursor.
  Use `view()` when you need an independent position. Assigning an xlang
  object variable to another variable shares the cursor.
- `removePrefix(n)` advances the cursor. `clear()` releases the reference.
  `size()` and `empty()` report the remaining span. `at(index)` returns
  an unsigned byte as an integer. Invalid bounds raise `ValueError`.
- `equals`, `startsWith` and `compare` use the SDK's byte order, even if the
  database has a custom comparator. Check the sign of the comparison.
  `data()` copies the current span to independent bytes.
- `Range(start, limit)` takes bytes. `Range.fromSlices(start, limit)` keeps
  independent views. Pass an array of ranges to `Database.approximateRanges`.
  Intervals include the start and exclude the limit, using the database's
  order. Results are approximate disk usage. Small intervals may report zero.
- `Status()` creates an OK snapshot. Use `makeStatus` for native formatting
  and `copy()` to keep a separate copy of the category and byte message.

## 观察和定制数据库块缓存

[货架查询](examples/warehouse_cache.xl)在本地临时目录中生成表文件。
运行 `xl run examples/warehouse_cache.xl` 会先写入库存，再压实并清除未被占用的缓存块。
程序依次核对冷读未命中和第二次查询命中。将 `XLANG_KV_PATH` 指向尚不存在的临时目录，范例会在其中新建 `warehouse` 数据库。

- `Environment.bufferedReads()` 让随机文件将结果写入调用方的缓冲区。默认环境可以直接
  返回内存映射区，LevelDB 1.23 对这种未压缩的数据块会跳过块缓存。这个可选包装器
  使这类块也可缓存，代价是一次复制和额外的缓存内存。按需启用，默认环境不变。
- 用 `Cache(capacity).observe()` 包装数据库块缓存，将返回对象交给 `OpenOptions.setCache`。
  同一个缓存可以用于多个数据库。数据库和打开选项各自持有引用，
  关闭原包装对象后已经打开的数据库仍可访问缓存。
- 在观察层调用 `activity()` 取得独立快照。`hits` 和 `misses` 只统计经过本层的块查找，
  `insertions` 统计插入，`releases` 统计归还的句柄。`erases`、`prunes` 和 `ids`
  分别统计显式删除、整批清理和分配缓存 ID 的次数。`charge` 为底层缓存当前的计费总量。
  各字段可并发读取，不能假设所有数值来自同一时刻。
- `prune()` 清除可回收条目，仍被迭代器占用的块可以继续存活。
  `ReadOptions(fillCache=false)` 允许使用已缓存的块，未命中时不会将新块加入缓存。
  `LruCache` 继续存储应用自己的字节串，不与数据库块混用。

### C++ 缓存工厂

`Cache.withProvider(provider)` 接受 `CppCacheProvider`。按 `leveldb_dependencies_abi.h`
实现 `XlLevelCppCache.create(state, delegate)`，用同版本、同 ABI 的运行库创建新的
`leveldb::Cache` 实例。工厂只在创建期间借用 `state`，返回的对象可以在整个生命周期内借用
`delegate`。不要自行删除下层缓存。工厂返回空、返回链中已有对象或抛出异常时，原缓存仍可使用。

LevelDB 可以在后台线程调用虚函数。实现必须线程安全，虚方法不得抛出异常或直接调用
xlang 回调。遵守原生 `Insert`、`Release` 和删除器契约。缓存 ID 应确保共享底层空间的
各数据库不会读到彼此的数据。保留工厂所在模块直到最后一个使用者关闭，虚析构先于下层缓存释放。
`test/leveldb_providers.cc` 展示了多重继承、真实块访问和析构顺序。

## General-purpose LRU cache

Use `LruCache(capacity)` for application bytes. Keep using `Cache(capacity)`
with database open options. LevelDB owns the block pointers in that cache.
Application data lives in a separate native LRU so arbitrary binary keys can
never collide with the database's block keys.

[Look up a bin](examples/bin_lookup.xl) keeps shelf locations in the database
and caches the two fields from each scan. Run it without `XLANG_KV_PATH` for
an in-memory database, or set the variable to a new database directory.

- Use `insert(key, value, charge, deleter)` with two `Slice` objects to copy
  just their visible ranges. A key and value can share the same input. The
  cache does not move the slice cursors or keep the original buffer alive.
- `lookup(key)` and `erase(key)` accept a `Slice` or a byte string. A lookup
  with a matching byte string finds an entry inserted with a slice. Empty
  ranges and embedded zero bytes are valid. An erased entry remains readable
  through an existing handle until you close it.
- The deletion callback sees the retired key and value, even if the original
  views have been cleared. To keep either field past the callback, copy it
  before returning.
- `insert(key, value, charge, deleter=null)` copies the bytes and returns a
  pinned `CacheEntry`. The caller chooses the charge units. The pinned 1.23
  implementation divides capacity among shards. A capacity of zero keeps
  inserted values accessible only through the returned handles.
- `lookup(key)` returns another pin or `null`. Each pin can read an independent
  copy through `value()` until `close()`. Replacement and `erase(key)` remove
  the old mapping while existing pins still read the old bytes. `prune()`
  removes unpinned entries. `totalCharge()` reports the native cache estimate.
  `newId()` allocates an ID for a client sharing this cache.
- Closing the cache rejects new operations. Outstanding pins retain the
  native cache until the final pin closes. Closing a pin twice is safe.
- The optional deletion callback receives two borrowed `BatchSlice` values.
  Save `.copy` inside the callback to keep either one. The binding defers
  callbacks until LevelDB releases its shard locks, so handlers can reenter
  the cache. A callback exception during replacement propagates after the
  mapping has changed. Keep handlers nonthrowing during destruction.
  Explicitly release pins and close the cache if handlers capture the cache.
  Synchronize closing with other callers using the same wrapper.

Set `XLANG_KV_PATH` to a fresh directory and run `xl run examples/response_cache.xl`
to refresh a stored response while a reader still uses the previous version. The native fixture `test/leveldb_cache.cc`
compares charges, lookup hits and deletion counts with a second native cache
for capacities 0, 1, 128 and 65536.

## Standalone tables and files

[Restock table](examples/restock_table.xl) rejects an incomplete delivery
and reads a previous catalog. Set `XLANG_KV_PATH` to a new directory. The
expected output is `Previous catalog has 18 tea packs`.

`Table.openStatus(file, size, options, dependencies)` and
`TableBuilder.openStatus(file, options, dependencies)` take the same
arguments as the constructors. Each returns a status and an optional handle.
On failure the handle is null. Check `isCorruption()` for a truncated or
invalid footer and `isInvalidArgument()` for a conflicting option or a
writer already in use. An open failure leaves the input file with the caller.
The constructors still raise on open failure. A closed writable file reports
an invalid argument through the builder status method. Closed random access
files and closed options raise in both forms. A successful open checks the
table footer and index. Check the iterator's
status as well when reading data blocks.

[Price table](examples/price_table.xl) writes a sorted list of prices and looks
up two entries using separate readers with a shared block cache. Set
`XLANG_KV_PATH` to a fresh directory before running it.

`TableBuilder(file, options, dependencies)` and
`Table(file, size, options, dependencies)` accept an optional `OpenOptions`
object as the last argument. Use the same comparator and filter format to
write and read the file. A standalone table does not verify comparator names.
Each handle retains the selected comparator, filter, block cache, environment
and logger. Reconfiguring or closing the options leaves existing handles
unchanged. A table iterator retains its table and providers until closed.
The file itself is selected when you open the file handle.

- Use `TableOptions` for block layout, compression and paranoid checks.
  Database creation flags and database tuning values in `OpenOptions` do not
  affect standalone tables.
- Supply either a shared cache or a positive `cache_bytes` value. Likewise,
  choose a filter policy or a positive `bloom_bits` value. Supplying both
  sources for the same dependency raises `RuntimeError` at construction.
  Leaving both unset disables the corresponding feature.
- For a custom comparator, add keys in its strict ascending order. The
  native provider test builds a reverse-ordered table, rejects a misplaced
  key and seeks after closing the file, table and original providers.
  LevelDB writes filters during table building. Its ordinary iterator does
  not call the point-lookup filter for each seek.


The LevelDB stage command accepts the matching SDK include directory with its
public C and C++ headers. A separate C++ module links to the same LevelDB
library. The pinned Windows build compiles this module for UCRT.

- `WritableFile(path, append=false)` opens a new or appendable file. Use its
  `append`, `flush`, `sync`, and `close` methods to inspect native status.
  `SequentialFile.read` and `RandomAccessFile.read` return a status and optional
  bytes. A successful read at EOF returns empty bytes. Sequential files also
  support `skip`.
- [Join warehouse labels](examples/join_labels.xl) reads two files into a shared
  buffer. It runs in memory by default. Set `XLANG_KV_PATH` to a new directory
  to inspect both inputs and the resulting labels on disk.
  Use `SequentialFile.readInto(buffer, start=0, count=-1)` or
  `RandomAccessFile.readInto(offset, buffer, start=0, count=-1)`. The result
  is a status and a byte count. The file offset and buffer start are in bytes.
  Set the writable length with `resize()` first. A count of -1 selects the
  remaining buffer. Invalid ranges return `InvalidArgument` before any I/O.
  Reads leave the buffer length unchanged. After a short read, use only the
  reported bytes. On a file error, discard the requested region by default.
  A provider may use it as scratch even when the read fails.
- Set `keepPartial=true` on `read` or `readInto` to preserve a nonempty
  prefix returned alongside a file error. Check the status even when bytes
  are available. For `readInto`, only the reported prefix at `start` is
  usable. Errors without data return null or zero. A successful zero-byte
  read returns empty bytes or zero. The option does not retry or rewind.
  A positional read past EOF can return a short prefix from the memory
  environment or an I/O error with no data from the Windows disk backend.
  Bound the request by the remaining file size when possible.
  [Recover scan records](examples/recover_records.xl) writes only complete
  records from a truncated page. The [custom file test](test/leveldb_providers.xl)
  injects actual non-OK results, including borrowed and shifted slices.
- Use `tableOptions()` to initialize the native default table settings.
  `TableBuilder(file, options?)` writes entries in ascending binary key order.
  `add` rejects duplicate or out-of-order keys before writing. Inspect
  `numEntries`, `fileSize`, and `status` during a build. Use `finish` before
  closing the file, or `abandon` if discarding the result. Closing the builder
  while active implicitly abandons it. Decreasing the restart interval flushes
  the current block before the new setting takes effect.
- `Table(file, size, options?)` opens a standalone table through a
  `RandomAccessFile`. Use `fileSize(path)` to obtain the byte extent.
  `Table.iterator` supports checksum verification and cache population.
  An iterator pins its table, which pins the underlying file. Returned keys
  and values are independent copies. Use `approximateOffsetOf` for byte
  estimates and `dumpFile(path, destination)` for LevelDB's textual dump.
- `Status.code` provides the native category and `detail` preserves the exact
  bytes of the native status string, including embedded NULs. Constructor
  failures raise `RuntimeError`. `makeStatus` creates a native status snapshot
  with the corresponding LevelDB constructor.

Run `xl run examples/table.xl` with `XLANG_KV_PATH` set to a fresh
directory to write a table and read it back. The example prints
`leveldb table ok`. It creates files only inside that directory.

## In-memory databases

`Environment(memory=true)` owns a new LevelDB 1.23 `NewMemEnv` instance.
Call `options.setEnvironment(memory)` before opening a database. Reusing that
environment preserves files across database reopens. Each new environment
has an independent file map. The last dependent handle releases it. Options
and databases keep their own references, and a file lock keeps its issuing
environment available for unlock.

The same selection applies to `readFile`, `writeFile`, `fileSize`, `children`,
`dumpFile`, file factories, loggers and locks. Direct file constructors can
also take `environment=memory`. Readers retain the file contents after
removal. Use forward slashes between logical path components when enumerating
children. On Windows, the binding uses the same file code page conversion as
database paths. Renaming a memory file onto itself preserves the existing file
and returns an I/O error if the source is missing.

The SDK's memory backend treats directory creation and removal as no-ops.
File locks do not enforce exclusivity, the logger discards messages and
`sync()` does not persist bytes to disk. Clocks and background tasks use the
default environment. Keep one database open per logical path at a time.
The memory environment is intended for testing or temporary work.

Set `XLANG_KV_PATH` to a fresh database directory and run
`xl run examples/preview.xl` to try a change against a separate memory copy
of a stored value. The example checks that the disk value is unchanged.

## Inspecting file open results

[The receipt example](examples/inventory_note.xl) tries an append in a
read-only preview, keeps the pending record when the environment says
`NotSupported`, then writes it once and reads it back. Run
`xl run examples/inventory_note.xl` with `XLANG_KV_PATH` set to a fresh
directory for a disk run. Leave it unset for an in-memory demonstration.

Use the following operations to branch on native status codes. They return
a pair of `Status` and an optional handle. The existing constructors and
environment methods without the `Status` suffix still throw on open errors.

| Environment method | Equivalent factory |
| --- | --- |
| `newSequentialFileStatus(path)` | `SequentialFile.openStatus(path, env)` |
| `newRandomAccessFileStatus(path)` | `RandomAccessFile.openStatus(path, env)` |
| `newWritableFileStatus(path)` | `WritableFile.openStatus(path, false, env)` |
| `newAppendableFileStatus(path)` | `WritableFile.openStatus(path, true, env)` |
| `lockFileStatus(path)` | `FileLock.openStatus(path, env)` |
| `newLoggerStatus(path)` | `FileLogger.openStatus(path, env)` |

Omit the environment in a factory to use the default filesystem. A failed
open returns a null handle. Missing files in the pinned memory environment
produce `IOError`. A read-only view returns `NotSupported` for writers,
locks and loggers. Paths containing NUL and closed environments still
raise exceptions. A custom provider reporting success without a handle
produces `IOError`. Its transferred outputs are released on failure.

A successful handle retains the environment. Check the status from
`WritableFile.close()` and `FileLock.release()` as well. A failed append or
close can leave partial data, so retry only after checking the file.

The LevelDB 1.23 memory backend leaves a null file entry when appending to
a new path. The binding serializes file creation, removal and renaming
within that environment, opens a missing path with `NewWritableFile` and
uses `NewAppendableFile` for existing files. This also applies to DB calls
and delegated operations through environment wrappers. Concurrent writes
to an individual file still require application coordination.

## 用已排序的记录生成只读索引

[货架索引](examples/shelf_index.xl)把每条记录的 4 字节包裹号和 2 字节货架号作为两个
`Slice` 交给 `TableBuilder.add`，生成一个独立的 SSTable。默认使用内存文件系统。
将 `XLANG_KV_PATH` 指向尚不存在的目录，会在其中创建 `shelves.ldb`。

- `add(key, value)` 接收两个 `bytes` 或两个 `Slice`。视图只在本次调用期间借给原生层，
  写入成功即可移动或清空原视图。字段允许为空，也可以包含零字节。每个字段最多
  2³² − 1 字节。键必须按配置的比较器严格递增，重复和逆序都返回无效参数状态。
- `table.approximateOffsetOf(key)` 估算数据在文件中的位置，不能用它判断记录是否存在。
  `it.seek(key)` 定位到首个大于或等于目标键的条目。精确查找还要检查 `status()`、
  `valid()` 和键是否相等。这两种查询都支持 `bytes` 和 `Slice`。
- 从切片一侧也可调用 `key.addTo(builder, value)`、`key.approximateOffsetIn(table)`、
  `key.seekIn(it)`。操作不会推进切片。表关闭后已创建的迭代器仍持有文件和表的依赖。
  `nativeHandle()` 返回的指针只供同步桥接，不能自行释放或跨越对应对象的关闭操作。

## 按扫码记录批量更新库位

[扫码清单](examples/scan_manifest.xl)每次取出 7 个字节，依次读取操作符、4 字节包裹号和
2 字节库位。程序把两次入库和一次出库放进同一批，整帧解析成功后才提交。默认在内存中
运行。设置 `XLANG_KV_PATH` 可以写入新数据库，遇到已有数据库会拒绝打开。

- `batch.put(key, value)` 可以接收两个 `Slice`，`batch.remove(key)` 接收一个。
  等价的调用为 `key.putInto(batch, value)` 和 `key.removeFrom(batch)`。
- 每个字段都取当前视图，支持空字段、内嵌零字节和共享同一帧的多个字段。无需先调用
  `data()`。LevelDB 在调用返回前把字段复制进批次。原切片的游标不动，之后可以清空或前移。
- 单个字段的长度必须能用无符号 32 位整数表示。字段越界、遍历期间修改或批次已关闭
  都会在写入前报错。若原生写入在追加记录途中抛出异常，适配层会清空该批次并报错。
  此时需从第一条记录重新组批。只有调用 `db.write(batch)` 才会写入数据库。

## 追加一段二进制数据

[运单日志](examples/shipment_journal.xl)从扫码帧和补录单中各截取四个字节，
写入后重新读取 `B017B018`。直接运行使用内存文件。将 `XLANG_KV_PATH`
设为尚不存在的目录，可在其中查看 `shipments.bin`。

- `file.appendFrom(buffer, start=0, count=-1)` 从字节偏移 `start` 开始写入。
  `count=-1` 表示直到缓冲区末尾。越界时返回 `InvalidArgument`，不会调用文件对象。
- `slice.appendTo(file)` 只写当前视图，保留原游标。两种写法都只在同步调用期间
  借用源数据，支持零字节和空区间。空区间仍交给文件处理。
- 一次追加返回一个 `Status`。失败时可能已写入前缀，不能据此推断已写入的字节数。
  不要直接重试，应先检查文件内容。`flush()`、`sync()` 和 `close()` 各自返回状态。
  文件实际执行关闭后即使报错也会释放底层对象。再次关闭返回成功，不能代替首次关闭的结果。
  正在生成表时，文件先返回 `InvalidArgument`，待构建完成或放弃后仍可关闭。

## Default environment

- `Environment.fileExists`, `children`, `createDir`, `removeDir`,
  `removeFile`, `renameFile`, and `fileSize` use LevelDB's default filesystem.
  `children(path)` returns a status and an array of independent relative name
  bytes. It keeps the engine's order and entries, including any dot entries.
  On Windows those bytes are UTF-8 converted from the native file code page.
  On Linux they are the original filename bytes.
- `writeFile(path, bytes)` and `readFile(path)` use the native whole-file
  helpers with explicit byte lengths. `readFile` returns a status and optional
  bytes. Empty files produce empty bytes. For incremental I/O, use
  `newSequentialFile`, `newRandomAccessFile`, `newWritableFile`, or
  `newAppendableFile`.
- `lockFile(path)` returns an owning `FileLock` or raises `RuntimeError`.
  Acquisition returns immediately when the file is already locked.
  `release()` returns the native status and retains the acquired lock after
  an unlock error so the operation can be retried. Repeated successful releases
  are safe. Destruction attempts to unlock any remaining lock. Coordinate
  concurrent releases of the same object. Locking can create a file, and
  releasing the lock leaves that file in place.
- `newLogger(path)` returns a `FileLogger`. Both `FileLogger` and a `Logger`
  created from a native `LoggerProvider` support `writeLine(message)` and
  `OpenOptions.setLogger(logger)`. Messages go to `Logger::Logv` as literal text.
  Embedded NUL is rejected. A successful status means the call returned normally.
  The SDK does not report I/O errors from Logv or guarantee durable delivery.
- The options, open databases and logger handle each retain their own reference.
  A file logger retains its environment until the last reference is released.
  Close each handle after use and coordinate close with concurrent writes.
  Clearing the logger on the options affects future opens.
- Run [receiving_log.xl](examples/receiving_log.xl) with a fresh path in
  `XLANG_KV_PATH`. It creates a receipts database and writes the B17 receipt
  and database diagnostics to `receiving.log` in that directory. Engine paths
  may use the system encoding, so the example checks the record bytes directly.
- `nowMicros()` reads the engine clock in microseconds.
  `sleepForMicroseconds(n)` delays the calling thread.

Set `XLANG_KV_PATH` to a fresh directory path and run
`xl run examples/environment.xl` for a binary read/write, lock, and log
example. It prints `leveldb environment ok`.

## 按二进制前缀盘点

[库位盘点](examples/bin_audit.xl)从快照读取 `N12/` 的两批货物。盘点期间写入的数量只影响新读者。
程序排除名字相似的 `N120/`，输出 `N12 2 lots 23 crates`。将 `XLANG_KV_PATH` 指向一个不存在的目录，
运行 `xl run examples/bin_audit.xl`。

数据库、快照和独立表的迭代器以及空迭代器、错误迭代器都支持以下操作。

- `filterPrefix(prefix)` 在当前迭代器上增加一层筛选，复制给定的字节串，返回安装状态。
  可使用空前缀、含零字节的前缀或叠加多个条件。指向同一迭代器的所有别名都看到筛选结果。
- 安装时游标必须未定位。`valid()` 为真时返回 `InvalidArgument`，当前位置保持不变。
  关闭后再调用会抛出异常。安装成功后用 `first()`、`last()` 或 `seek(key)` 定位。
  `seek` 在原比较顺序中从目标键开始向后找，`previous()` 沿相反方向找。
  即使比较器将匹配键分散到不同位置也能正确遍历，最坏情况下需扫描所有剩余记录。
  遍历结束后仍应检查 `status()`。安装成功只表示包装完成，原有读取错误仍可查询。

### 自定义 Iterator

`wrap(provider)` 接受 [CppIteratorProvider](include/leveldb_dependencies_abi.h)。
[原生工厂](test/leveldb_providers.cc)与[调用范例](test/leveldb_providers.xl)演示如何隐藏每条记录的值。
请使用与扩展包一致的 LevelDB 1.23、运行库和 C++ ABI。

- `create(state, delegate)` 同步借用工厂状态，返回新分配、未定位的 `leveldb::Iterator` 子类实例。
  工厂不得移动、发布或释放底层游标。实例若要复用工厂状态，应自行保持它的有效性。
  虚方法、清理函数、析构函数不得抛出异常。同一游标的调用与关闭须由调用方串行化。
- 返回空指针、原指针、已定位的实例或工厂异常都以状态报告。失败时原游标和既有清理登记仍归原句柄所有。
  已交付但被拒绝的新实例由适配层销毁。
- 成功后，适配层先销毁自定义实例并运行它自己的原生清理函数，再删除底层游标。
  包装前后登记的语言清理回调均在迭代器关闭时执行一次。表或数据库依赖由原句柄继续保持。

## Batch copies and iterator cleanup

- `WriteBatch(source)` copies the buffered operations into a fresh native
  batch using LevelDB's append. The batches can be modified and closed
  independently. Use `Database.write(copy)` to commit the copied operations.
- `emptyIterator()` returns an unpositioned `NativeIterator` with OK status.
  `errorIterator(code, first, second=b"")` returns an unpositioned iterator
  carrying the specified native status. Inspect `status()` for the category
  and exact message bytes. Position-dependent methods raise on an
  unpositioned iterator.
- Database, snapshot, table, and standalone iterators accept
  `registerCleanup(callback, first=null, second=null)`. The callback receives
  the two pointer values when the iterator closes. Keep any referents alive
  through that call. LevelDB controls the cleanup order. Multiple
  registrations remain independent. Closing again does not invoke them
  again. Use explicit `close()` when a callback captures its own iterator.
- Standalone and table iterators register with their C++ iterator directly.
  Database and snapshot iterators use an auxiliary native iterator created
  on the first registration. It runs user cleanup after the C iterator has
  been destroyed and before releasing the database reference. An exception
  from a cleanup callback propagates through explicit `close()` after the
  registered callbacks have run.

Set `XLANG_KV_PATH` to a fresh directory path and run
`xl run examples/iterators.xl`. The example prints `leveldb iterators ok`.
For staging outside the repository runtime layout, pass `--runtime-include`
with the target xlang SDK's include directory so the callback ABI matches.

## Read-only file inspection

`Environment.readOnly()` returns a live view of its delegate. The
[inventory audit](examples/inventory_audit.xl) example saves a count in
a fresh directory specified by `XLANG_KV_PATH`. It closes the original
environment, tries to replace the count through the view and reads the
unchanged file. No external database is required.

- File reads, size queries and directory listings use the delegate.
  Creating or appending files, renaming, removing files, creating or removing
  directories, obtaining locks, opening loggers and requesting a test directory
  are refused. A test directory query can create a directory in some backends.
- Status-returning calls report `isNotSupported()`. Constructors such as
  `newWritableFile` propagate a `RuntimeError`. The wrapper does not implement
  a read-only DB open. Opening a DB normally requires a lock and may write files.
- Changes made through another handle remain visible. `target()` still returns
  the underlying environment. Use this view to avoid accidental writes during
  inspection, never as an access control boundary.

## Supplying a C++ environment

`Environment.withProvider(factory)` accepts a `CppEnvironmentProvider` from
a native module built with the matching LevelDB 1.23 headers, C++ ABI and
runtime. See [the compiled provider](test/leveldb_providers.cc) and
[its xlang test](test/leveldb_providers.xl). Include
`leveldb_dependencies_abi.h` in the provider and return a pointer to an
`XlLevelCppEnvironment` descriptor.

- The factory receives the descriptor's state and a borrowed `leveldb::Env *`.
  The descriptor and state need to live through the synchronous call.
  Return a newly allocated `Env` or `EnvWrapper` with a virtual destructor.
  Returning null reports a construction failure. Never return a borrowed
  environment, another live wrapper or a singleton. The bridge rejects the
  immediate delegate, original backend and default environment.
- The returned object owns any additional state it needs. Keep the provider
  module loaded for the lifetime of those objects. Implement thread-safe
  operations and report errors with LevelDB statuses. A factory exception
  becomes a construction error. Methods called by LevelDB must not throw.
- Closing the xlang handle releases one reference. Files, loggers, locks,
  DB options and open databases retain their environment. Table iterators
  retain their random access file even after both file and table handles close.
  Queued work holds the environment through the callback. The last release
  deletes the custom environment before releasing its delegate and can run
  on a worker thread. A scheduler that needs its own resources after a callback
  returns must manage that additional lifetime itself.

## Monitoring environment operations

Use `Environment.observe()` to forward work through a LevelDB `EnvWrapper`.
The wrapper keeps the original environment alive. `target()` returns an
independently closable reference to the immediate delegate, or `null` on a
plain disk or memory environment. Nested wrappers have separate counters.
Calls through an outer wrapper pass through its inner wrapper as well.

`activity()` returns an `EnvironmentActivity` snapshot. It requires an observed
environment. Each field counts calls to one of the 19 forwarding methods,
including unsuccessful attempts. File counters measure opens or creations.
They do not measure bytes or individual reads and writes on returned files.
The memory backend's protected self-rename checks existence without issuing
a rename. Each counter is atomic. For a consistent final reading, finish
background work and close the database before taking the snapshot.

The [stock handoff](examples/stock_handoff.xl) example uses a fresh directory
specified by `XLANG_KV_PATH`. It writes a quantity, checks the active lock
and verifies that lock and unlock calls balance after closing the database.
Set `XLANG_LEVELDB_REPORT=1` to print file and lock counts.

## Background work

- `Environment.schedule(work, argument=null)` queues a callback in LevelDB's
  default environment. `startThread(work, argument=null)` starts a detached
  native thread. The callback receives the pointer argument once. Coordinate
  shared data with the usual concurrency primitives and keep any pointer
  referent alive through the callback.
- A submission retains the closure until the callback returns. Closing
  the `Environment` handle leaves already submitted work active. A background
  callback error reaches xlang's pending callback error channel and can be
  delivered at a later checked call.
- Use `scheduleTracked` or `startThreadTracked` with the same arguments to
  obtain a `BackgroundTask`. `wait(timeoutMs)` accepts 0 through 2147483647
  milliseconds and returns false on timeout. Poll with zero. A true result
  means the callback returned and the adapter released its closure and
  environment lease. It does not report success of the application work or
  join the native thread. The completion state can be read repeatedly.
- `close()` drops the ticket without cancelling work. Waiting on a closed
  ticket raises `RuntimeError`. Serialize close and wait on the same ticket.
  Before exiting a JIT session, wait for all submitted callbacks to finish.
  An event set inside a callback can fire while its native code is still
  returning. See [task lifetime tests](test/leveldb_tasks.xl).
- Opening a database keeps the LevelDB runtime resident until process exit.
  LevelDB 1.23 can start its permanent scheduler during a write or compaction
  even when an application never schedules work explicitly. The first explicit
  submission also keeps the callback adapter resident. Database, cache and
  file handles still close normally. If its native scheduler throws while allocating a queue entry or
  starting its worker, the binding releases the rejected callback. The pinned
  implementation may leave the scheduler mutex locked after that failure.
- `testDirectoryStatus()` returns the native status and optional directory
  bytes. On Windows those bytes are UTF-8 from the active file code page.
  On Linux they are the original directory bytes.

Set `XLANG_KV_PATH` to a fresh directory path and run
`xl run examples/background.xl`. It waits for the scheduled file write and
prints `leveldb background ok`. Run
`python tools/check_leveldb_background_loader.py --package-root <packages>`
to verify native callback retention and residency across a loader close.
