
## 按货号的字节长度排序

[拣货顺序](examples/short_codes.xl)需要把 `XLANG_KV_PATH` 设为尚不存在的本地目录。
设置 `options.setLengthFirstComparator()` 后，短键优先，等长时按无符号字节逐个比较。
范例依次读出 Z、A2、C7、A12，再用 `seek(b"A0")` 定位到 A2。长度按字节计算，
UTF-8 多字节字符会占多个位置，空键和内嵌零字节均参与比较。

- 比较器名称会写入数据库。重开时必须使用同一种比较器。普通模式名为 `xlang.LengthFirst.v1`。
  如果从选项文件恢复了配置，请在打开数据库前显式重新设置。已有的默认排序数据库无法直接切换，
  迁移时应逐条读出并写入新库。
- 使用 `options.setLengthFirstComparator(true)` 启用 `xlang.LengthFirst.u64ts.v1`。
  每个时间戳为 8 字节小端无符号整数，不计入货号长度。同一键的新版本排在旧版本之前。
  [历史查询](test/rocksdb_length_order.xl)演示写入、压缩、重开及读取指定时刻的版本。
- 压缩工作器可从匹配的选项构造，也可调用 `worker.setLengthFirstComparator(timestamps)`。
  参数须与原库一致。[压缩测试](test/rocksdb_worker_order.xl)会检查结果已被实际安装。
  两种规则均由原生层持有至模块卸载，可在打开后关闭选项。请在卸载模块前关闭数据库及工作器。
- 该顺序无法保证同一前缀的不同长度键相邻。请勿依赖前缀连续性，或混用按字节序生成的有序文件。

## 在多个数据库和压缩工作器间复用表属性收集器

[停用库位](examples/retire_bins.xl)从一份公共配置取出删除标记收集器，交给另一份选项使用。
用 `XLANG_KV_PATH` 指定新的目录。范例先刷入三个库位，再停用两个并重新刷盘，确认 B03 仍可用。

1. 用 `options.addCompactOnDeletionRatio(100, 60, 0.5)` 添加策略。它允许驱动按滑动窗口内的删除数或文件中的删除比例标记需要压缩的表。后台压缩的时机仍由 RocksDB 决定。
2. 用 `tablePropertiesCollectorCount()` 查询已注册的工厂数量，用 `tablePropertiesCollector(index)` 按从零开始的索引保留其中一个。越界抛出 `ValueError`。用 `factory.name()` 查看类型名。
3. 在打开数据库或执行压缩任务前调用 `options.addTablePropertiesCollector(factory)` 或 `worker.addTablePropertiesCollector(factory)`。每次调用追加一个共享引用。用同一份选项初始化工作器时已继承其工厂，无需重复追加。
4. 关闭来源选项、扩充原列表或关闭调用方的工厂句柄，不影响已安装的引用。关闭后的句柄再次使用会抛出 `RuntimeError`。工作器和数据库分别释放自己持有的引用。

Windows 11.1.1 通过锁定版本的 C++ 选项布局取得已有工厂，交给 C 接口安装和释放。Linux 9.11.2 直接使用同版 C++ 共享引用。打包时同时校验上游头文件和运行库。

## 核对压缩工作进程的子任务

[分区路由](examples/audit_compaction.xl)使用一个尚不存在的绝对路径作为 `XLANG_KV_PATH`。
两个分区各保留一条最新的装货口记录。工作线程完成压缩后先核对子任务事件，主线程安装结果，
检查 A:17 和 B:26 分别指向 dock-5 和 dock-2。

[归档线路](examples/archive_routes.xl)把同一条线路先后派往 A、B、C 三个装货口，另保留两条待发记录。将 `XLANG_KV_PATH` 设为尚不存在的本地目录。安装压缩结果后，主库应读到 R-17 的最新装货口 C，以及另外两条原始记录。

- `worker.setEnvironment(storage)` 替换工作器使用的存储环境。设置成功后可以关闭传入的对象。工作器保留底层环境至再次替换或关闭。工作器需要能够读到主库的文件，另建的内存环境不会包含磁盘上的数据。
- `worker.tryCopyLogFrom(options)` 在 Windows 11.1.1 上共享日志对象，成功返回 `true`。可以随后关闭配置，仍需保留接收消息的 `LogQueue`。从重置过日志的配置复制可清除覆盖。Linux 9.11.2 缺少工作器日志字段，调用返回 `false`，仍可执行压缩。对象已关闭或设置失败会抛出异常。
- 在运行任务前完成配置，同一工作器执行期间请勿修改配置或关闭它。

[包裹跟踪](examples/compact_tracking.xl)使用 `XLANG_KV_PATH` 指向不存在的数据库。它分三次写入并刷盘，再由工作器合并扫码历史，删除过期的取件码，并把分拣口从 north 改为 south。范例关闭工作端的规则对象后执行压缩，等待主库安装结果，再逐项读回。

- `worker.setMergeOperator(history)` 必须和主库使用同一合并模式及分隔符。每次挂接独立持有底层操作符，各实例共享对应的统计状态。
- `worker.setCompactionFilter(rules, allowSnapshotChanges=true)` 要求至少一条规则。压缩过滤会影响快照，所以必须显式同意。挂接成功后规则不可修改。可以用新规则替换，或重新创建工作器来移除覆盖。工作线程只调用原生规则。
- `worker.setFileChecksumCrc32c()` 为新生成的文件启用 CRC32C。`worker.setSstPartitionerFixedPrefix(n)` 用正数个前缀字节设置 SST 分区策略。后者决定文件边界，和用于查找的 `setFixedPrefix` 各自独立。Linux 9.11.2 通过匹配的 C++ 工厂设置这两项。
- 此前写入并刷盘的文件不会因配置工作器而改变。请在调用 `openAndCompact` 前完成配置，按主库和列族的约定设置格式及合并行为。

- `CompactionWorker()` 从上游空白覆盖配置开始，补上生成输出文件需要的默认块表工厂。
  使用其他表格式、自定义比较器或合并规则时，请用与原库匹配的配置构造工作对象。
- `worker.setFixedPrefix(size)` 取正数个字节作为前缀，`worker.setIdentityPrefix()` 使用完整键。
  新规则替换工作对象上的旧规则。读取已有数据时必须与原库使用相同的规则。
- 在开始压缩前调用 `worker.addEventListener(listener)`。一个监听器只能交给一个工作对象
  或一份数据库配置。要分别统计两边的事件，请建立两个监听器。
  工作端可观察 `EVENT_SUBCOMPACTION_BEGIN` 和 `EVENT_SUBCOMPACTION_COMPLETED`。
  整次压缩的开始和完成事件在主库侧报告。
- 可以在关闭工作对象后通过 `listener.take()` 继续读取已复制的事件，最后关闭监听器。
  先关闭监听器会停止收集。统计前请核对 `stats()` 的丢弃数。

## 把压缩交给独立进程

[库存范例](examples/compact_stock.xl)把一份压缩请求写到新库里的私有工作目录，启动同一个脚本或独立程序作为子进程。给 `XLANG_KV_PATH` 设置一个尚不存在的绝对路径，并确保子进程有权读写工作目录。父进程收到响应后调用 `job.complete(result)`，等原库完成安装，再核对两个货位的库存。工作目录会保留，便于复查。

子进程默认最多运行 240 秒，压缩队列另留 60 秒交还结果。用全系统模拟器运行时，JIT 子进程要在来宾内再次编译整个绑定。可在启动前设置 `XLANG_ROCKSDB_EMULATED=1`，把子进程上限改为 1200 秒。超时、没有收到任务、响应被拒绝或子进程异常退出都算失败。只有成功安装子进程的压缩结果并核对库存后才输出通过消息。

- `CompactionWorker(options)` 复制匹配的配置并保留环境。工作进程需要用相同的 SDK 和兼容的比较器、表格式及合并规则重新构造这些设置。每个实例同一时间只处理一个请求。
- `setStatistics(options)` 使用给定配置的统计对象。`setBlockBasedTableFactory` 和 `setCuckooTableFactory` 复制表配置。Windows 11.1.1 的 `setOption(name, value)` 写入上游选项表，未知选项可能被忽略。Linux 9.11.2 无此选项表，会抛出 `ValueError`。
- `worker.openAndCompact(dbPath, outputDirectory, job.input)` 同步执行。只接受可信同版本调度器产生的原始请求。每次指定新的独立空目录，保证主库能访问生成文件，直到安装完成。工作进程无权删除或移动待安装的文件。路径检查无法辨别所有虚拟文件系统别名。
- 返回的字节和 `lastError` 都是独立副本。只把与当前任务对应的原始结果交回调度器。独立调用没有队列的自动取消机制，调用方需管理超时、迟到结果和清理。若子进程失败，父进程可用 `job.useLocal()` 重新处理，见[不可写目录测试](test/rocksdb_worker_rejection.xl)。

## 把压缩任务交给工作线程

先用[库存压缩范例](examples/compaction_plan.xl)了解数据库发出的手动压缩请求。将 `XLANG_KV_PATH` 指向尚未创建的数据库目录。范例刷盘三次，触发压缩，检查最新库存为 18，关闭数据库后再统计请求的输入字节数。这些字节是调度信息，不能据此估算 SST 文件大小。

- 打开数据库前调用 `options.setCompactionService(service)`。同一服务只能挂接一次，复制配置后各副本共享调度队列。RocksDB 后台线程只操作原生队列。使用者在自己的线程上调用 `service.take()`，空队列返回 `null`。取出的元数据和二进制输入在任务关闭后仍可读取。
- `CompactionService(capacity=32, maxBytes=1048576, waitMs=0)` 默认记录请求并立即交给 RocksDB 本地处理。容量限制排队和待答的任务数，字节限制按单个请求的输入、库路径、标识和列族名称合计。超限时交回本地并增加 `stats().dropped`。
- 设置正的 `waitMs` 后，数据库操作可能阻塞。请在独立线程中取出任务并应答，见[实际生成、安装和失败回退](test/rocksdb_service_worker.xl)。`job.useLocal()` 交回本地，`job.fail()` 报告失败。关闭未作答的任务或服务会交回本地。超过期限后应答返回 `false`，等待超时由 `timedOut` 记录。重叠操作前应确保同一任务只有一名使用者，关闭服务前先退出取任务的线程。
- `job.compact(outputDirectory, options)` 调用上游 `OpenAndCompact`。请为每个任务创建独立的空目录，使用与原库和列族匹配的配置副本，保留比较器、表格式及合并规则。Windows 11.1.1 使用空白覆盖配置时曾触发访问异常。不要把数据库目录、其别名或其他任务的输出目录传给工作线程。原生执行失败会请求本地处理并抛出异常，`workerError` 保留返回的原始诊断字节。非 UTF-8 部分在异常文本中使用替换字符。
- 已有独立工作进程时，可用 `job.complete(result)` 交回该任务在相同 SDK 和匹配配置下生成的原始非空结果。结果引用的文件必须对原库可见，直至安装结束。应答返回 `true` 只表示调度器已接收。压缩结束后查看 `installed` 和 `failedInstallations`，这两项只统计上游发出的安装通知。
- Windows 11.1.1 提供列族、输入层、输出层及可选的 `allowResumption`。Linux 9.11.2 使用匹配的 C++ 接口，`hasColumnInfo` 为假，层号为 -1，开启恢复会抛出异常。任务中的原因、优先级按所在 SDK 的枚举解释。

## 按分隔符扫描变长前缀

[分仓出货清单](examples/warehouse_scan.xl)在新库写入四件货物，查询 `west/` 只得到两件。`westlake/` 属于另一个仓库。把 `XLANG_KV_PATH` 指向尚未创建的数据库目录。

- 创建数据库前在 `Options` 上调用 `setDelimitedPrefix(b"/")`。从键开头到第一个完整分隔符的末尾形成前缀。分隔符必须非空，可以是多个字节或包含 NUL。使用默认逐字节顺序，重新打开时使用相同的分隔符。
- 在 `ReadOptions` 上调用 `setPrefixSameAsStart(true)`，用含有完整分隔符的键执行 `seek`。从组内某个键开始时，仍会跳过排在它前面的记录。键中没有完整分隔符时，可用单独的 `ReadOptions` 开启 `setTotalOrderSeek(true)` 做全库扫描。用例见[二进制前缀和重开](test/rocksdb_prefix_scan.xl)。
- 可先构造 `DelimitedPrefix(separator)`，用 `prefixLength(key)` 检查前缀的字节长度，0 表示没有匹配。调用 `options.takeDelimitedPrefix(prefix)` 成功后所有权交给配置，不能再次移交或预览。未移交时用 `close()` 释放。配置副本和打开的数据库保留各自的引用，覆盖原配置的规则不会影响已有副本。见[边界与移交](test/rocksdb_delimited_prefix.xl)。
- 原生回调只借用当前键，在工作线程上读取不可变的分隔符副本。提取器名称含分隔符的十六进制表示。比较器、索引和过滤器也需要与这种前缀分组兼容。加载已有选项文件后仍应显式配置自定义提取器。

## 批量创建列族

[订单发货台账](examples/dispatch_book.xl)在新库中批量创建订单、配送两个列族，再用同一写入批次保存 71 号订单的付款状态和配送城市。将 `XLANG_KV_PATH` 指向尚未创建的数据库目录。

- `db.createColumnFamilies(names, options)` 接收非空名称数组和可选的统一列族配置。提交前会检查全部名称是否包含 NUL。使用完毕后关闭每个返回的句柄。
- 创建多个列族时可能只有一部分成功。`db.tryCreateColumnFamilies(names, options)` 同时返回已创建的句柄和可空错误消息。例如第二个名称已存在时，第一个列族可能已经建好。出错时也要检查并关闭返回的句柄。
- 抛异常的版本会在报错前关闭本批取得的句柄，已创建的列族仍保留在库中。重新打开数据库时要包含全部现有列族。使用锁的 TransactionDB 需要逐个调用 `createColumnFamily`，以便登记各列族的锁。
- `family.nativeName()` 从打开的原生句柄读取名称，按上游返回的实际长度复制并释放原缓冲区。`family.name()` 返回已保存的名字，关闭后也可使用。

## 追加包裹轨迹和合并二进制值

[包裹轨迹](examples/parcel_route.xl) 在全新的 `XLANG_KV_PATH` 上注册 `MergeOperator(MERGE_APPEND, b" > ")`。每次扫描只调用 `db.merge` 写入本次状态。读取 17 号包裹时得到 `received > sorted > shipped`，中间刷盘不会改变记录顺序。

用 `options.setMergeOperator(operation)` 为数据库或列族指定合并规则。数据库重新打开时应提供相同的规则和分隔符。向已有数据库更换规则可能使历史操作数按不同含义解释。

| 规则 | 合并行为 |
| --- | --- |
| `MERGE_APPEND` | 按操作数顺序拼接。默认分隔符为空。已有值即使为空也占一项，键不存在时不会在开头添加分隔符。 |
| `MERGE_LATEST` | 保留最后一个操作数，包括空字节串。 |
| `MERGE_BYTE_MIN`、`MERGE_BYTE_MAX` | 在已有值和新操作数之间逐字节比较，前缀相同时较短的值排在前面。用于数值时应先转换为能保留排序的编码。 |

- 原生回调可以由读操作或后台压缩触发。部分合并先合并相邻的操作数，完整合并再纳入已有值。固定规则在原生线程上执行，不调用托管闭包。需要对八字节小端计数器求和时可继续使用 `setUint64AddMergeOperator()`。
- 同一规则可以赋给多份选项。关闭应用持有的规则或一份选项，不会让仍被数据库引用的规则失效。主动重新配置和关闭应由调用方串行进行。
- `operation.stats()` 返回所有使用该规则的原生完整合并、部分合并和失败次数。一次读取也可能触发合并，不能用调用次数统计写入记录数。另见[二进制与重开](test/rocksdb_merge_values.xl)和[快照与列族](test/rocksdb_merge_lifetime.xl)。

## 日结检查点和离线维护

[日结库存](examples/closing_stock.xl) 使用新的 `XLANG_KV_PATH` 创建业务库。先复用一份 `FlushOptions` 同步刷盘，再把检查点放进同级的 `-reports/closing` 目录。原库库存从 24 减至 21 后，日结副本仍读到 24。范例保留两个目录供核对。

- `Environment.createDirIfMissing(path)` 对已存在的目录也能成功。需要多级目录时请逐级创建。`FlushOptions.setWait` 控制刷盘等待，`wait()` 从上游读取选项。普通数据库和事务数据库均可用 `flushWith(options, family)`，省略列族会刷默认列族。
- 在维护窗口里成对调用 `disableManualCompaction()` 和 `enableManualCompaction()`。建议在 `finally` 中恢复。它们控制手动压缩，后台自动压缩由独立选项控制。
- **`deleteFilesInRange(first, limit, family)` 会直接移除符合条件的完整 SST 文件，现有快照也可能受影响。** 只有文件中的键完全落在范围内才有资格被移除，部分重叠文件里的键会保留。上游还会跳过 L0 等不适用的文件。两端都需要显式传参，`null` 代表无界，空字节串是实际的键。需要按键精确删除时请使用写批次范围删除。参见[文件范围与列族验证](test/rocksdb_range_files.xl)。
- **`repair(path, options)` 可能丢失数据，`destroyDatabase(path, options)` 会删除数据库文件。** 先释放所有使用该路径的句柄并独立备份。两者均可省略 `options`。使用自定义环境、比较器或额外目录时需要提供兼容的选项。[修复测试](test/rocksdb_admin.xl) 只操作本次创建的检查点副本，未覆盖损坏介质上的数据抢救。

## 在多个列族或工作器间共用过滤器

[过期标签](examples/retire_labels.xl)在默认列族和退货列族中各写入两张标签，重复刷盘后执行压缩。两份库存共用同一个原生过滤器，分别清掉过期标签并保留在用标签。查看 `rules.stats()` 可以核对创建次数和累计操作数。

1. 用 `CompactionFilter(manualOnly=false, fullOnly=false)` 定义至少一条规则，构造 `SharedCompactionFilter(rules)`。直接过滤器没有每次任务的上下文，空规则、只处理手动压缩或只处理全量压缩的策略都会被拒绝。需要按任务选择时，使用下节的过滤器工厂。
2. 调用 `options.setSharedCompactionFilter(shared, allowSnapshotChanges=true)` 或 `worker.setSharedCompactionFilter(shared, allowSnapshotChanges=true)`。两个锁定版本都会忽略快照。创建共享实例后规则不可变，回调只读取原生数据，统计采用原子计数。共享对象可由多个压缩线程同时使用。配置、关闭和替换句柄仍需在应用侧串行操作。
3. 选项副本、已打开的数据库和工作器各保留引用。可先关闭规则和共享句柄。关闭数据库后若仍持有列族、快照或迭代器，最后一个子句柄关闭后才可能释放过滤器。动态创建列族之前即保留引用，包括部分成功和失败的情况，同一数据库对每个共享实例只保留一份，直到数据库实际关闭。
4. `options.clearCompactionFilter()` 清除选项的过滤器或工厂，设置新策略会替换原策略。已有数据库继续使用打开时的配置。工作器的直接过滤器优先于继承的工厂，可以替换为另一个共享过滤器。Windows 的工作器接口忽略空指针，切回工厂时请从没有共享过滤器的选项新建工作器。直接切换会抛出 `RuntimeError`。

## 先准备过滤器工厂，再决定是否启用

[分拣路线变更](examples/route_cleanup.xl)先撤销删除 B07 的草稿，再把 N12 从西线调到东线。
将 `XLANG_KV_PATH` 指向新目录，运行 `xl run examples/route_cleanup.xl`。
程序实际刷盘、手动压缩并读回两条路线。RocksDB 的两版过滤器都可能改变快照能读到的内容。

- `CompactionFilterFactory(rules)` 为一组非空规则预建一个原生工厂。成功后规则固定，
  即使取消也不能再修改。可从同一组规则创建多个工厂，统计数据仍汇总到原规则上。
  工厂保留规则，可先关闭规则句柄。
- `factory.pending()` 为真时，调用 `factory.close()` 会立即销毁未安装的原生工厂。
  关闭和移交会同步影响所有别名。重复关闭无副作用。
- 调用 `options.setCompactionFilterFactory(factory, allowSnapshotChanges=true)`
  或工作器的同名方法移交所有权。拒绝快照变化、目标已关闭或工作器已使用直接过滤器时，
  工厂仍可使用。进入原生安装过程后，即使分配失败也不能再次移交。
  多个操作同一工厂或配置的线程需要自行串行化。
- 成功安装后，关闭工厂句柄不会移除配置。选项副本、数据库和工作器按各自的生命周期保留工厂。
  使用 `options.clearCompactionFilter()` 只会清除这份选项的设置。若无需延后决定，
  可以继续直接调用 `setCompactionFilter`。

## 在压缩时清理和更新数据

[整理商品目录](examples/prune_catalog.xl) 在全新的 `XLANG_KV_PATH` 写入三批重叠的商品记录，再手动压缩。最终保留两件商品，清除一条过期记录，并将一件商品的价格从 14.00 改为 12.50。

**两个锁定版本的过滤器都会忽略快照。** 即使先前已经取得快照，压缩后仍可能读到替换值或发现键已消失。注册时必须显式传入 `options.setCompactionFilter(policy, allowSnapshotChanges=true)`。要求保持历史可见性的应用请使用普通写入和删除操作。

1. 创建 `policy = rocksdb.CompactionFilter(manualOnly=true, fullOnly=false)`。默认只处理手动压缩。把 `manualOnly` 设为 `false` 可包含自动压缩，`fullOnly=true` 则只接受引擎报告的完整压缩。两个条件需要同时满足。
2. 按优先级添加 `keep(key, value=null, exact=true, level=-1)`、`remove(key, value=null, exact=true, level=-1)` 和 `replace(key, replacement, value=null, exact=true, level=-1)`。第一条命中规则决定动作。键和值均为原始字节，可含零字节。设置 `exact=false` 可按键前缀匹配，空前缀会匹配所有键。省略 `value` 或传入 `null` 时接受任意值，传入 `b""` 时只匹配空值。替换值可以为空。
3. 在打开数据库前注册过滤器。首次成功注册后规则固定。选项副本和数据库各自保留工厂。关闭 `policy` 只释放调用方的引用。`options.clearCompactionFilter()` 或换用新过滤器只影响这份选项后续打开的数据库。重新打开时需要重新注册。
4. 用 `policy.stats()` 读取累计创建数、因上下文不符跳过的次数、创建失败数及检查、移除和替换的记录数。多个任务或数据库共享同一策略时计数合并，各项独立读取。后台线程创建过滤器失败时该次任务不执行规则，`failures` 增加。关闭句柄后仍可读取已取得的统计副本。

[出库标签归档](examples/label_archive.xl) 在全新的 `XLANG_KV_PATH` 写入三批相互重叠的标签，手动压缩后核对归档、删除和保留的记录。三条规则都指定 `level=0`，优先保留退货标签，然后移除作废标签，最后归档已发货的标签。

`level` 匹配 RocksDB 传给过滤回调的层级，不能据此推断压缩的输出层或某条记录最初所在的文件。默认值 `-1` 接受所有层级。指定非负整数时，层级不符就继续检查下一条规则。超出 `-1..2147483647` 会抛出 `ValueError`。工厂过滤器和共享过滤器使用相同的匹配顺序。

只有引擎实际交给过滤器的记录才应用规则。直接移动文件的压缩可能没有回调。统计值反映回调的决定，不保证修改已写入磁盘。规则在原生线程执行，暂不支持任意 xlang 回调、范围跳过或自定义合并操作数。不要在多个应用线程同时修改或关闭同一配置对象。

## 监听数据库维护事件

在全新的 `XLANG_KV_PATH` 下运行 [库存压缩](examples/stock_events.xl)。范例将两个货号的三个版本分批刷盘，再手动合并文件。读取库存时得到 18，监听器记录三次刷盘和合并后的两条记录。

1. 创建 `EventListener(capacity=256, maxBytes=8388608)`，在打开数据库前调用一次 `options.addEventListener(listener)`。同一监听器只能注册一次，复制选项会共享它。一个选项可以注册多个独立监听器。
2. 在调用线程执行 `listener.take()`。它立即返回一条 `StorageEvent`，没有待取事件时返回 `null`。回调来自不同后台线程，按复制完成的顺序入队。多个数据库共享一个监听器时事件会混在一起，建议为各数据库单独注册。
3. `listener.stats()` 返回待取数和累计丢弃数。容量限 1 至 65536 条。数据预算限 1 字节至 64 MiB，统计路径、列族、错误文本和文件名数组元素的字节数，不含固定结构、分配器开销及正在复制的事件。队满时先淘汰最早的记录。单条超出预算或复制失败时整条丢弃。
4. 数据库关闭后仍可取走排队的事件。显式关闭监听器会清空队列并停止接收。尚未注册的原生监听器立即销毁，已注册的监听器随最后一份配置或数据库释放。已取出的数据独立有效。应用应在同一线程调用监听器方法。

每条事件都有 `kind`。列族名 `family`、路径 `path`、错误文本 `errorText` 和输入输出文件名均为原始字节。非本类事件的数值字段为零，字节和数组为空。`reason` 是 SDK 对应事件的原因编号。

| 事件 | 可用字段 |
| --- | --- |
| `EVENT_MEMTABLE_SEALED` | `firstSequence`、`earliestSequence`、`entries`、`deletes` |
| `EVENT_FLUSH_BEGIN`、`EVENT_FLUSH_COMPLETED` | 路径、原因。完成时另有 `smallestSequence`、`largestSequence`、`writesSlowed`、`writesStopped` |
| `EVENT_COMPACTION_BEGIN`、`EVENT_COMPACTION_COMPLETED` | `baseLevel`、`outputLevel`、`inputFiles` 和原因。完成时另有 `outputFiles`、`inputFileCount`、`inputsAtOutputLevel`、`elapsedMicros`、`corruptKeys`、`inputRecords`、`outputRecords`、`inputBytes`、`outputBytes` 和错误文本 |
| `EVENT_SUBCOMPACTION_BEGIN`、`EVENT_SUBCOMPACTION_COMPLETED` | 层级、原因、`threadId` 和完成时的错误文本 |
| `EVENT_FILE_INGESTED` | 数据库内的目标文件路径 |
| `EVENT_STALL_CHANGED` | `previousStall` 和 `currentStall` 取 `STALL_NORMAL`、`STALL_DELAYED` 或 `STALL_STOPPED` |
| `EVENT_BACKGROUND_ERROR` | 原始原因和错误文本，`backgroundReset` 表示本监听器是否重置了这一次状态。默认只观察 |

文件直接换层时，输入和输出路径可能相同，记录数、字节数和耗时都可能为零。[压缩事件测试](test/rocksdb_events.xl) 用重叠的键区间触发实际的数据重写。
Windows 使用 11.1.1 的 C 监听器，[子压缩通知](https://github.com/facebook/rocksdb/blob/v11.1.1/db/compaction/compaction_job.cc)由上游作业触发。Linux 9.11.2 使用匹配的 C++ 接口，构建时核对头文件和动态库。更换上游版本需重新核对 `db/c.cc` 的选项包装结构及监听器 ABI。

### 观察后台错误与一次性重置

[检查装运单刷盘](examples/flush_health.xl)在新的 `XLANG_KV_PATH` 中记录最后一个单号 A17。
关闭数据库后，范例核对刷盘完成事件、丢弃计数和已重置的错误数。正常使用保留默认错误处理即可。

**重置会改变数据库的错误处理**，可能阻止数据库进入只读模式。上游没有保证失败的刷盘或压缩任务会重新调度。
重置不会修复文件或重放写入。需要确认数据完整性时应保留错误并按应用的恢复流程处理。

- `listener.armBackgroundReset(reason, errorText)` 登记一次规则。只对之后的
  `EVENT_BACKGROUND_ERROR` 生效，原因编号和完整字节文本必须同时相等。已登记时返回
  `false` 并保留原规则。错误文本须非空、无零字节且不超过 `maxBytes`，规则另占最多
  `maxBytes` 的文本空间。参数无效时抛出 `ValueError`。
- 两端都支持 `BACKGROUND_FLUSH`、`BACKGROUND_COMPACTION`、`BACKGROUND_WRITE_CALLBACK`、
  `BACKGROUND_MEMTABLE`、`BACKGROUND_MANIFEST_WRITE`、`BACKGROUND_FLUSH_NO_WAL` 和
  `BACKGROUND_MANIFEST_WRITE_NO_WAL`。`BACKGROUND_ASYNC_FILE_OPEN` 仅适用于 Windows 的 11.1.1。
- 判定在原生回调内完成。原始消息复制失败或事件超出预算时，规则与错误状态均保持原样。
  匹配时只有一个回调能使用规则。Windows 调用 `rocksdb_reset_status`，Linux 9.11.2
  在 `OnBackgroundError` 内设置 `Status::OK()`。状态指针不离开回调。
- `listener.backgroundResets()` 返回是否仍有待匹配规则和累计重置数。事件被淘汰后仍可查计数。
  `listener.cancelBackgroundReset()` 只撤销尚未匹配的规则，撤销成功返回 `true`。
  关闭监听器清除规则。数据库和配置副本共享同一监听器时也会共享规则。请为每个数据库单独注册。
- [原生测试](test/rocksdb_events_native.cc)将真实 SDK 状态对象传入适配器，验证八个线程同时匹配、
  复制失败、取消和关闭。该测试没有让磁盘发生故障，也没有验证真实故障后的数据恢复。

## 接收 RocksDB 日志

`examples/import_log.xl` 在全新的 `XLANG_KV_PATH` 下导入 100 条订单，刷新后关闭数据库，再统计保留记录中的错误。范例不打印日志原文。实际日志可能含文件路径及其他应用数据。

`LogQueue(capacity=256, maxBytes=8192)` 按到达顺序保存最近的消息。容量为 1 至 65536 条，每条最多 1 至 1048576 字节，二者乘积不能超过 64 MiB。另有记录索引和一个供读取使用的交换缓冲区。
在打开数据库前调用 `Options.captureLog(queue, level=LOG_INFO)`。日志级别接受 `LOG_DEBUG`、`LOG_INFO`、`LOG_WARN`、`LOG_ERROR`、`LOG_FATAL`、`LOG_HEADER`，原样传给 SDK 的日志对象。数据库选项的 `setInfoLogLevel` 可单独设置。

- 在单一消费线程读取 `queue.count()` 和 `queue.dropped()`。队满时覆盖最早的一条并累计丢弃数。单条消息截短不计入丢弃数。
- `queue.take()` 在队空时返回 `null`。否则取出最早的一条，返回独立的 `LogEntry`。字段包括 `level`、二进制 `message` 和 `originalSize`，用 `truncated()` 判断字节截断，截断位置可能位于多字节字符中间。
- `Options.copyLogFrom(source)` 共享来源的日志对象。修改来源或关闭选项不影响已复制的设置。`resetLog()` 恢复默认日志选择，只影响后续打开的数据库。
- `Options.logToStderr(prefix="", level=LOG_INFO)` 改为标准错误输出。前缀不能含零字节，[Windows 11.1.1](https://github.com/facebook/rocksdb/blob/v11.1.1/util/stderr_logger.h) 和 [Linux 9.11.2](https://github.com/facebook/rocksdb/blob/v9.11.2/util/stderr_logger.h) 的日志对象在构造时复制前缀。

RocksDB 后台线程只向原生队列复制消息，不进入 xlang。调用方应持有队列，直到数据库关闭并读完所需记录。提前关闭队列会清除未读内容并丢弃后续回调，已有副本仍可使用。即使保留配置再次打开数据库，旧的回调也不会写入新队列。不要在多个应用线程同时读取或关闭同一队列。

## 复用读取缓冲区

把 `XLANG_KV_PATH` 指向全新目录，运行 `xl run examples/label_buffer.xl`。范例用同一个快照读取四个标签，找到三个，合计 11 字节，有一个缺失。缓冲区从 4 字节扩大到 8 字节。空标签也算找到。

`Database.getInto(key, buffer, family, options)` 和 `TransactionDatabase.getInto(key, buffer, family)` 把整个值读入 `ReadBuffer(capacity)`。后者只读取已提交的数据。可以省略列族，普通数据库还可以省略读取选项。读取成功后 `copy()` 返回独立的 `bytes`，可在下一次读取及关闭后使用。

| 结果 | 返回值 | `found()` | `size()` | `copy()` |
| --- | --- | --- | --- | --- |
| 找到且放得下 | true | true | 实际字节数 | 完整值，允许为空 |
| 容量不足 | false | true | 所需字节数 | 抛出异常 |
| 键不存在 | false | false | 0 | 抛出异常 |
| 数据库读取错误 | 抛出异常 | false | 0 | 抛出异常 |

容量可以是 0，最大为 2147483647。`resize` 成功后清空状态，失败时保留原值。重试前请自行设置大小上限。若数据库可能被同时修改，使用绑定快照的 `ReadOptions` 让两次读取看到相同版本。调用前若发现参数错误，例如传入属于其他数据库的列族，原缓冲区不变。

Windows 11.1.1 使用原生 `get_into_buffer` 系列。Linux 9.11.2 和没有对应入口的事务数据库在一次固定读取后复制完整值。缓冲区由调用者独占，无需保持数据库打开。Windows 的普通 `getPinned` 在省略读取选项时使用 v2 句柄，显式选项和旧版 SDK 保留原来的固定切片接口。两种固定值都需及时 `close()` 来释放底层引用。

## Per-thread performance counters

Set `XLANG_KV_PATH` to a new database directory and run `xl run examples/read_cost.xl`.
The sample uses one snapshot for both passes. Ten full record reads return 330 bytes and ten display label
reads return 80 bytes. These are bytes delivered to the caller. Cache hits and bytes fetched from storage
have their own counters. `Snapshot.sequence()` identifies the point in the write history shared by both passes.

- `measurePerformance(work, level=PERF_ENABLE_COUNT, excludeZero=true)` resets the current thread's counters,
  invokes synchronous work, and returns a `PerfSnapshot`. The snapshot contains the SDK's text report in
  `report` and a copy of every named C metric. Use `metric(METRIC_GET_READ_BYTES)` for a single value.
- The callback may inspect live results but cannot reset, change the level or start another measurement on
  the same thread. Exceptions propagate after the previous binding level is restored. Reset discards any
  preceding counters. The new values remain available until another reset or measurement.
- Use `setPerfLevel(level)`, `resetPerf()`, `perfMetric(index)`, `perfMetricName(index)` and
  `perfSnapshot(excludeZero=true)` for manual measurement. Set `PERF_DISABLE` when done.
  `perfLevel()` tracks the last setting made through this binding on the current thread (initially disabled).
  The C API cannot query settings changed by a separate native library.
- Collection covers RocksDB calls on the current thread, including other databases. Background workers
  have separate counters. Use database statistics for process-wide workloads. The pinned C API exposes
  levels 1 through 4. The two headers declare 83 and 77 named metrics on Windows and Linux respectively.
  Iterate up to, but excluding, `PERF_METRIC_COUNT`. Each SDK's `PERF_TOTAL_METRIC_COUNT` sentinel
  is two positions higher. The extra positions have no public C names and are rejected.

## Column families

`openColumnFamilies(path, names, ...)` returns the database and its column family handles in the supplied order. For a writable open, include `default` and every existing family. `openColumnFamiliesReadOnly(path, names, ...)` accepts `default` plus a subset. Use `listColumnFamilies(path)` to discover the names. `Database.createColumnFamily(name)` creates a family and `Database.defaultColumnFamily()` opens a handle to the default family.

Each `ColumnFamily` supports counted-byte reads, writes, deletes and half-open range deletes. `Database.snapshot()` captures a read view for the default and named families. Iterators retain their originating database, family and snapshot. Closing any of those public handles releases its own reference. The underlying database and its lock remain live until the last dependent handle closes.

`WriteBatch` applies mutations atomically across families of one database. Omit the optional family to address `default`. The first accepted operation with a family handle associates the batch with that database until rollback past the operation, `clear()` or `close()`.

Run `examples/column_families.xl` with a fresh `XLANG_KV_PATH` to try a cross-family batch and read its contents through a snapshot.

## Read-only secondary instances

Use `openSecondary(primaryPath, logPath, options)` to read the primary's files
while its writer remains open. Give each secondary its own log directory,
distinct from the primary and other readers. The secondary uses a private
options copy with `max_open_files = -1`. Budget enough open file handles for
the shared SST files. Avoid settings that can truncate shared SSTs.

The reader does not advance automatically. Call `reader.catchUp()` and start
a new read after the writer flushes its WAL or memtables. See
[the order report](examples/read_replica.xl). Keep the WAL enabled to see
updates that have not reached SSTs. A secondary shares local files and cannot
replace a backup. Writes are rejected. Use `isSecondary()` to check the mode.

`openSecondaryColumnFamilies(primaryPath, logPath, options, names, familyOptions)`
accepts the default family plus a subset of existing families. It returns
the database and one handle per requested name. The optional per-family
array must have the same length as the names. Reopen to add new families.

## Column families with TTL

`openColumnFamiliesWithTtl(path, options, names, seconds, familyOptions)`
takes an array of signed 32-bit lifetimes, one per family in name order.
Use zero for unlimited lifetime. `db.createColumnFamilyWithTtl(name, options, seconds)`
requires a database opened with TTL. See [the reopen test](test/rocksdb_ttl_columns.xl).

Always reopen TTL data with the TTL interface. A normal reader can expose
internal timestamp bytes. Expiration is enforced during compaction. An old
value can still be returned before compaction, so enforce any strict deadline
in application logic.

## Write batches

Run `examples/batches.xl` with a fresh `XLANG_KV_PATH`. It rolls back a
removal, serializes the pending changes and writes a restored batch.

- `WriteBatch(reservedBytes=0, maxBytes=0, protectionBytesPerKey=0, defaultTimestampSize=0)`
  reserves initial space, sets an optional encoded size limit and accepts
  zero or eight protection bytes per entry. A rejected append raises an
  error. The underlying C mutators discard the detailed status, so the
  binding checks record count or log length before and after the call.
- `savepoint()` pushes a mark. `rollbackToSavepoint()` undoes later
  appends and consumes that mark. `popSavepoint()` keeps the appends.
  Both report an error on an empty stack. `clear()` removes all marks,
  releases the database reference and resets the default timestamp size
  following the SDK. Savepoints do not undo in-place timestamp edits.
- `putParts`, `mergeParts`, `removeParts` and `removeRangeParts` concatenate
  the byte slices of each argument into one key or value. A range uses
  equal counts of start and end fragments. `singleDelete` requires exactly
  one matching put since the previous deletion. `putLogData` adds an
  ordered WAL record without increasing `count()`.
- `data()` returns an owned copy. `WriteBatch.fromData(data, families)`
  validates the operation stream and requires matching column IDs from
  one database for non-default columns. Supply handles from the intended
  database because the encoding carries IDs without database identity.
  The encoding contains mutations and log data. It omits savepoints,
  size settings and protection checksums. Internal transaction and engine
  records are rejected. See `test/rocksdb_batches.xl`.
- `visit(visitor)` uses the same callback as `IndexedWriteBatch.visit`.
  The upper bound of an `INDEX_RANGE_DELETE` is the value slice. Log data
  arrives in the value slice with an empty key. Return zero to continue,
  or a nonzero status to stop callbacks. Copy slices before returning.
  Mutation, publishing and close are blocked during traversal.
- `putAt(key, timestamp, value, family)`, `removeAt(key, timestamp, family)`
  and `singleDeleteAt(key, timestamp, family)` require a timestamp-aware
  column handle. For deferred timestamps, use `updateTimestamps(stamp, width)`
  before writing. The width callback receives a column ID for each key,
  including both range endpoints. Return zero to skip a column or the
  length of the stamp for an existing timestamp suffix. Existing bytes
  are overwritten in place. Use `defaultTimestampSize` to reserve the suffix
  for default-column puts without a family handle.
  Both SDKs advance the per-key protection index twice for a range
  containing one checksum. Use an unprotected batch to update timestamps
  at or after a range deletion. The binding rejects unsafe updates before
  making any changes. See `test/rocksdb_batch_timestamps.xl`.

## Database configuration

Run `examples/tuning.xl` with `XLANG_KV_PATH` set to a fresh directory.
It creates a database, writes and compacts a record, waits for completion
and reads counters after closing the database.

Use `SavedOptions(path, storage, cache, ignoreUnknown=false)` to read the
latest OPTIONS file. Pass an `Environment` and a `Cache`. The environment
locates the file. The cache is passed to the SDK's options loader. A
missing or unreadable file raises `RuntimeError`. Only allow unknown
settings if the application can tolerate configuration differences.

`count()` is the number of column families and `name(i)` identifies the
family at zero-based index `i`. `databaseOptions()` and `familyOptions(i)`
return separate, independent `Options` copies. Close the saved snapshot
when done. Enter the same family names and their corresponding options in
`openColumnFamiliesWith`. Review create flags and explicitly reattach any
required custom environment, comparator or plugin before opening. The
OPTIONS file describes persisted settings, not every live runtime object.

Run `examples/check_buffers.xl` with a new `XLANG_KV_PATH` to sum the size
of one write buffer per family. This is a configuration check. Actual
memory usage depends on the number and fill level of the buffers.

Use `Options()` for database and column family settings. It starts with
RocksDB defaults, so call `setCreateIfMissing(true)` to create a database.
Call `openWith(path, options, syncWrite=false)` or
`openReadOnly(path, options, rejectWal=false)`. For a TTL database,
use `openWithTtl(path, options, seconds)` every time you open it. The TTL
format stores a timestamp with each value. Expiration is applied during
compaction and an expired value can still be visible before compaction.

- `copy()` makes a native options copy. Scalar assignments on the copy
  are independent. Resources such as statistics and prefix extractors use
  RocksDB's shared ownership. `parse(text)` applies the SDK settings parser
  to a new options object using the current one as the base.
- `openColumnFamiliesWith(path, options, names, familyOptions=null,
  syncWrite=false, readOnly=false, rejectWal=false)` accepts one options
  object per name or applies the common settings to all columns. Set
  `setCreateMissingColumnFamilies(true)` on the common options to create
  missing families. `db.createColumnFamily(name, options)` takes explicit
  settings. Omit them to inherit the common open settings.
- Close options after the open returns. Avoid concurrent mutation during
  an operation. Changing an option after opening does not reconfigure
  that database. For a running database, use
  `db.setOptions(names, values, family=null)` with matching arrays for
  native mutable column settings. A rejected setting raises a runtime
  error. `db.property(name, family=null)` returns null for unknown names.
  `propertyInt` returns a success flag and an unsigned 64-bit value.
- The `rocksdb_options_set_*` and `get_*` scalar pairs map to `setX(value)`
  and `x()` in `src/rocksdb_configuration.xl`. For example, use
  `setWalTtlSeconds`, `setNumLevels` and `writeBufferSize()`.
  The generated surface matches the packaged SDK. See
  `test/rocksdb_configuration.xl` for every accessor and the available
  compression, prefix, memtable, tuning and compaction settings.
  Use the field widths and valid combinations for that SDK. Some native
  setters store values without checking them until the next open.
- Call `enableStatistics()` before opening and use
  `setStatisticsLevel(STATISTICS_LEVEL_ALL)` for detailed metrics.
  `tickerCount(TICKER_NUMBER_KEYS_WRITTEN)`, `histogram(HISTOGRAM_DB_WRITE)`
  and `statistics()` read the shared collector. Histograms are snapshots.
  A disabled collector returns zero counts and a null statistics string.
  Use symbolic IDs from this package because numbering varies by version.

## Tables, cache and write buffer management

Run `examples/cache.xl` with a fresh `XLANG_KV_PATH` to share a block cache
with a database, measure usage, then read after closing the cache handle.
Use the following objects with `Options` and the configured open functions.

- `Cache.lru(capacity, strict=false)` and
  `Cache.hyperClock(capacity, estimatedEntryCharge=0)` use byte units.
  For shard configuration use `Cache.lruWith(LruCacheOptions)` or
  `Cache.hyperClockWith(HyperClockCacheOptions)`. A negative shard bit
  count requests automatic selection. Both SDKs reject 20 or more bits.
  HyperClock uses automatic sizing when the charge estimate is zero.
  `MemoryAllocator()` requests the jemalloc nodump allocator and raises
  the SDK error if that backend was omitted. In that case use the default
  allocator by leaving the option unset.
- Use `capacity()`, `setCapacity(bytes)`, `usage()`, `pinnedUsage()`,
  `occupancyCount()` and `tableAddressCount()` on an open cache.
  Use `close()` to release it. Reserve `disownData()` for process shutdown
  after all consumers have gone away. It can abandon cached allocations
  and closes the xlang handle.
- `BlockBasedTableOptions.setFilterPolicy(policy)` transfers the policy to
  RocksDB. All aliases of that policy become unusable. Call without an
  argument to clear the filter. Choose `FilterPolicy.bloom(bitsPerKey,
  full=false)`, `ribbon(bitsPerKey)` or `ribbonHybrid(bitsPerKey,
  bloomBeforeLevel)`. The SDK determines the actual filter encoding.
  Cache and write buffer handles use shared ownership instead. Call
  `setBlockCache` on the table and `setRowCache`, `setBlobCache` or
  `setWriteBufferManager` on database options. The table factory snapshots
  the settings when attached. Reattach after editing the table object.
- See `test/rocksdb_tables.xl` for two-level indexes, partitioned filters,
  data-block hashing and Cuckoo tables with fixed-width keys and values.
  `setDataBlockHashRatio` uses entries per bucket. A nonpositive value
  selects the SDK default.
  The 11.1.1 C API also has block alignment, index block search mode,
  separate keys and values, file checksum and fixed-prefix partitioning.
  Use `INDEX_BLOCK_AUTO` for the automatic search mode defined in the
  11.1.1 C++ table header and accepted by the C setter.
- `WriteBufferManager(size, cache=null, allowStall=false)` can charge a
  shared cache for memtables. The initial limit can be zero to disable
  size-based flushing. `setBufferSize` requires a positive byte count.
  `RateLimiter(bytesPerSecond, refillPeriodUs=100000, fairness=10,
  mode=-1, autoTuned=false)` uses the SDK default mode when omitted.
  Explicit modes are `RATE_READS_ONLY`, `RATE_WRITES_ONLY` and `RATE_ALL_IO`.
- `setDbPaths(paths, targetSizes)` and `setCfPaths(paths, targetSizes)`
  accept parallel arrays of directory names and unsigned 64-bit target
  sizes in bytes. Empty arrays reset the setting. Use rooted virtual
  paths such as `/mem-store` with `setEnvironment(Environment(true))`.
  Configured databases, their children and options copies keep the
  borrowed native environment alive after the public object closes.
- `approximateMemoryUsage(databases, caches)` returns a snapshot of
  memtable, unflushed, table reader and cache bytes. Pass each database
  once. Repeated cache handles are counted once. Keep inputs open for
  the duration of the call. `db.approximateSizes(starts, limits,
  family=null, flags=-1)` estimates bytes for each half-open range.
  The default measures files. Set `INCLUDE_MEMTABLES`, `INCLUDE_FILES`
  or both flags to choose the sources. Results are estimates.

## Manual compaction

`db.compact(first=null, limit=null, family=null, options=null,
fullHistoryTsLow=null)` distinguishes omitted boundaries from empty keys.
Use `CompactOptions` to configure the target level, path, parallelism and
manual compaction behavior. The native C compact-range functions discard
the underlying status. Verify the intended result with properties,
metadata or a history query. `suggestCompact(first, limit, family)`
requests background work and propagates native errors.

`db.increaseFullHistoryTsLow(family, timestamp)` advances the retained
history boundary. This can permanently remove older versions. Query
`db.fullHistoryTsLow(family)` to inspect it. Passing a timestamp directly
to `compact` requires a `CompactOptions` object. The native options borrow
that buffer only for this call. See `test/rocksdb_history_low.xl`.

### 停止索引任务

[保存货架进度](examples/stop_indexer.xl) 使用 `XLANG_KV_PATH` 指定的新目录，
保存货架数量和扫描位置，等待刷盘，停止后台工作并关闭数据库。重新打开后核对进度。

`Database` 和 `TransactionDatabase` 的 `cancelBackgroundWorkAndClose(wait=true)`
会调用 `rocksdb_cancel_all_background_work`，随后释放当前数据库。
这是终止操作。`wait=false` 仅跳过 SDK 取消阶段的显式等待，最终关闭仍可能阻塞。
正常运行期间需要继续读写时，请用 `waitForCompact` 等待压实。

- 先停止所有并发使用。若数据库仍被快照、迭代器、固定值、列族、事务等引用，
  或数据库尚有未决的恢复事务，调用会抛出异常，当前数据库仍可使用。
- 取消不保证完成待处理的后台工作。应先按业务需要对每个相关列族执行同步 `flush`，
  尤其要注意禁用 WAL 的写入。取消后 `close()` 可重复调用。
- 使用自定义压实服务时先完成或放弃已领取的任务，避免关闭过程等待工作线程。

Pass `WaitForCompactOptions()` to `db.waitForCompact`. The timeout is in
microseconds and zero waits indefinitely. Use `setFlush(true)` to flush
all columns first. When `setCloseDb(true)` is requested, release child
handles and stop other access to the database before waiting. The binding
rejects this mode while children are alive. After a successful close,
the database object rejects subsequent operations.

## Recovery

Use a fresh temporary directory prefix for `XLANG_KV_PATH` and run
`examples/recovery.xl`. It backs up the first value, writes a second value,
and verifies both through separate databases. Use new destinations for
restores. RocksDB can replace existing database files during a restore.

- `db.checkpoint()` retains the database until the checkpoint closes. Call
  `save(directory, logSizeForFlush=0)` for a consistent copy at save time.
- `db.flush(wait=true, family=null)` flushes the default or supplied column.
  `flushWal(sync=true)` flushes the write-ahead log. `latestSequence()` and
  `liveFiles()` report the sequence number and a snapshot of live SST files.
- Open `BackupEngine(directory)` or `BackupEngine(BackupOptions(directory), source)`.
  `BackupOptions.setEnvironment(storage)` selects a backup storage environment.
  `Environment(true)` uses in-memory storage. An open engine keeps its source
  and storage environments alive when their public handles close. Changes
  to options affect subsequent opens. Rate limits are bytes per second.
  Enabling `setDestroyOldData(true)` removes previous backups on open.
- `db.backup(engine, flushBeforeBackup=false)` saves the database. Call
  `engine.backups()` to get independent records with ID, Unix timestamp in
  seconds, bytes and file count. `verify(id)` checks an existing backup and
  `purge(keep)` removes older copies. `restore(id, directory)` and
  `restoreLatest(directory)` also take an optional WAL directory and
  `keepLogFiles` flag. Close the destination database before restoring.

## 只归档一个列族

[拣货归档](examples/archive_picks.xl)把已完成的批次从工作库复制到历史库。
将 `XLANG_KV_PATH` 指向全新路径。范例在同级创建后缀为 `-picks` 的导出目录和
后缀为 `-history` 的目标库。运行成功时输出 `Archived B17 with 24 picks`。
工作库默认列族里的当前批次 B18 留在原库。

1. 从源库取得 `checkpoint()`。调用 `ExportMetadata(checkpoint, family, directory)`
   导出同库的列族。导出成功后可以关闭检查点、列族和源库。
2. `files()` 返回独立的文件记录。文件大小、层级、目录、最小和最大键、序号范围
   均可读取。上游返回的条目数可能为零，即使文件内有键。核对数据时应实际读取键值。
3. 调用 `destination.importColumnFamily(name, metadata)` 导入。默认保留导出文件。
   只有在允许目标库消耗导出文件时才传 `moveFiles=true`。元数据对象不拥有磁盘上的文件，
   请让这些文件至少保留到导入操作完成。导入使用默认列族选项，比较器须匹配。

用 `ExportMetadata()`、`setComparatorName()`、`setFiles()` 可重建清单。
`setFiles` 先填充临时列表，成功后一次替换。列表中任一记录无效时可修正后重试。
清单里的文件名、目录和键范围应来自可信的同一批导出。不要将重建清单视为对任意 SST
文件的完整性验证。导入失败后检查目标库状态，进程中断时不保证回滚。

Windows 使用 11.1.1 的 C 接口。Linux 9.11.2 使用同版 C++ 的
`Checkpoint::ExportColumnFamily` 和 `DB::CreateColumnFamilyWithImport`。
适配层依赖该版本 `db/c.cc` 的句柄布局。更换 SDK 时要重新核对并编译。

## Reading the write-ahead log

[The replay example](examples/wal_replay.xl) applies a bounded range of writes to a
fresh copy. Use `Database.identity()` with `latestSequence()` to identify a
source before resuming. The identity is a counted value, or null when the
driver cannot report one. `updatesSince(sequence)` reads retained log batches
starting with the one that contains the requested sequence, when available.
It can return a *lower* first sequence. Applying that batch twice can duplicate
merges or other non-idempotent changes.

Call `read()` until it returns null. Iterator errors raise `RuntimeError`.
Each `WalRecord` owns its serialized `data` and retains its initial `sequence`
and mutation `count` after both the iterator and database close. A log-data
entry does not increase this count. A record's `batch(families)` uses the
normal validated `WriteBatch.fromData` decoder. Supply matching column IDs for
non-default columns. Engine-internal records may be retained as raw data even
when they cannot be replayed by the user-batch decoder.

The iterator keeps the database open. Close it even after a read error.
Start a new iterator for later writes after exhaustion. Disabled WAL writes,
retention, database replacement, and replication gaps require explicit handling.
Use `holdFiles()` to suspend file deletion temporarily. Balance each guard with
`close()` in a `finally` block. A guard also keeps the database alive and can
increase disk usage. Both methods use the ordinary database handle.
Neither supersedes a consistent checkpoint or a coordinated backup.

## Transactions

Run `examples/transactions.xl` with a fresh `XLANG_KV_PATH` to move a value
between two keys under an exclusive lock. `openTransactionDatabase(path)`
opens a pessimistic store. Pass `optimistic=true` for conflict detection at
commit. `openTransactionColumnFamilies(path, names, ...)` also returns the
ordered column handles. Use `TransactionDatabaseOptions` to set lock limits,
stripe count and timeouts in milliseconds for a pessimistic store. Its writes
reject range deletion because the C write API cannot lock the range.

- `db.begin(setSnapshot=true)` captures the initial view. To read that view,
  pass `snapshot=true` to a transaction read or iterator. Ordinary reads see
  the latest committed data plus local changes. Use `getForUpdate` to track
  a dependency, including on a missing key.
- Use `singleDelete(key, family=null)` only to remove a key with exactly one
  unmatched Put and no intervening Merge or overwrite. Use `remove` when the
  key's history is unknown. The engine does not check this precondition for you.
- `putUntracked(key, value, family=null)`, `mergeUntracked(key, operand, family=null)`,
  `removeUntracked(key, family=null)` and `singleDeleteUntracked(key, family=null)`
  still write through the transaction. Savepoints and rollback apply. The last
  method has the same history requirement as `singleDelete`. Merges require a
  configured operator and a compatible operand.
- Untracked writes do not add a conflict check to an optimistic transaction.
  A concurrent write may be overwritten. A prior tracked read still participates
  in validation. Pessimistic transactions still take locks and may time out.
  Engine errors include the numeric RocksDB status code, subcode and available
  detail. Writes are refused after preparation or resolution.
- [Gate display refresh](examples/gate_refresh.xl) checks the dispatch record
  and writes an expendable display cache in the same commit. A concurrent
  refresh of the display does not cancel dispatch. Use a fresh `XLANG_KV_PATH`.
  See `test/rocksdb_txn_conflicts.xl` for a conflicting record update and
  a failed lock request followed by a successful retry.
- `popSavepoint()` releases the innermost mark and keeps its changes.
  Rolling back an outer mark still undoes those changes. With no remaining
  mark, `popSavepoint()` raises a `RuntimeError`. It keeps the transaction open.
- `putLogData(bytes)` appends binary metadata to the pending WAL batch in
  record order. An empty blob is valid. It takes no key lock, consumes no
  sequence number and does not increment the batch update count. A rollback
  to a savepoint removes later metadata. The transaction respects
  `TransactionOptions.maxWriteBatchSize` including record overhead. Rejection
  leaves earlier edits intact. The WAL can expire, so keep any permanent
  business record under a normal key too.
- `deadlockDetectionEnabled()` reads the live transaction's native setting.
  Optimistic transactions return false. These three methods require an
  active transaction. Close or resolve a prepared transaction first, then
  begin another to write new changes.
- [Loading a sealed shipment](examples/dispatch_seal.xl) uses one mark per
  carton. It keeps the 8 kg and 4 kg cartons, rolls back the 15 kg trial
  and attaches the seal number without adding another key.
- The [native transaction test](test/rocksdb_transactions_native.c) runs
  both transaction modes with separate temporary databases. The Windows
  checker `tools/check_rocksdb_native.py` enables the C++ bridge and checks
  invalid lengths, prepared handles, recovery aliases and allocation cleanup.
- Use `savepoint()` and `rollbackToSavepoint()` for partial rollback. A rollback
  to a savepoint, prepare, commit or rollback attempt expires transaction
  iterators. Close them to release their database and column references.
- Successful `commit()` or `rollback()` closes the transaction. Use `close()`
  in a finally block to roll back after an exception or a failed commit.
  A transaction retains its database even when the public database closes.
- For a named two-phase transaction, set `TransactionOptions.skipPrepare` to
  false, call `setName(bytes)` before writing, then `prepare()` before the
  final commit or rollback. See `test/rocksdb_prepare.xl`.

### Resolving prepared transactions after a restart

Open the pessimistic database with its original column names, then call
`db.preparedTransactions()` before accepting writes. A recovered transaction
may have been rebuilt without acquiring concurrency locks. Consult your
coordinator using each binary `transaction.name()` before calling either
`commit()` or `rollback()`. A second enumeration shares the same decisions.
Use `isRecovered()` to distinguish transactions found at startup from local
transactions that have since reached prepare.

Closing an enumerated handle only releases that reference. An unresolved
recovered transaction remains recoverable on a later open. Explicitly closing
the original locally created transaction still rolls it back. All aliases
reject further decisions after resolution. Serialize access to a transaction
across all its aliases. The integration harness runs `test/rocksdb_restart.xl`
in separate writer and recovery processes and interrupts the writer after
its WAL has been synced.

### 在普通数据库中读写整条到货记录

[打印到货标签](examples/inbound_labels.xl)将状态、件数和库位写到同一个运单号下。
运行前把 `XLANG_KV_PATH` 设为尚未创建的目录。旧程序仍可用 `get` 读取状态，
标签程序用 `getEntity` 一次取回所有列，打印 `IN-31 received 12 pieces at C7`。

```xl
db.putEntity(b"IN-31", [rocksdb.WideColumn(b"", b"received"),
    rocksdb.WideColumn(b"pieces", b"12"), rocksdb.WideColumn(b"bin", b"C7")])
auto fields = db.getEntity(b"IN-31")
if fields == null then throw RuntimeError "Missing shipment" end
```

- `Database.putEntity(key, fields, family=null, options=null)` 通过 SDK 的 `DB::PutEntity`
  整行替换，省略的列会消失。传入 `WriteOptions` 可为本次写入设置同步选项。
  输入字段按名称的原始字节排序，调用方数组的顺序保持不变。重名时抛出 `ValueError`。
- `Database.getEntity(key, family=null, snapshot=null)` 只返回完整键匹配的记录。
  键不存在时返回 `null`。普通键值读作一个空列名及对应的值。返回的数组及各字段都是副本，
  关闭数据库后仍可使用。列族和快照必须来自当前数据库。
- 默认使用默认列族。空列名表示普通 `get` 对应的值。没有空列名时，普通 `get`
  读取为空字节串。再次调用普通 `put` 会覆盖整条记录。
- Windows 和 Linux 绑定通过短期迭代器的 `columns()` 读取全行，定位后核对键，
  每次读取都会新建迭代器。这条路径没有直接调用 `DB::GetEntity`。
  TTL 数据库的普通值包含额外时间戳，两个新方法在这种数据库上都会抛出 `ValueError`。
  需要事务隔离或更新锁时，使用下面的事务方法。

### 按列保存包裹记录

[包裹出库](examples/parcel_record.xl)用同一个键保存状态、重量和路线。
运行前将 `XLANG_KV_PATH` 指向一个尚未创建的目录。旧程序仍可用
`db.get(b"P-17")` 读取状态。出库台用事务锁定整条记录，把状态改为
`loaded`，连同原来的重量和路线一起写回。

```xl
auto fields = tx.getEntityForUpdate(b"P-17")
if fields == null then throw RuntimeError "Parcel not found" end
if fields.length == 0 or fields[0].name != b"" then throw RuntimeError "Missing parcel status" end
fields[0].value = b"loaded"
tx.putEntity(b"P-17", fields)
```

- `rocksdb.WideColumn(name, value)` 的两个参数都是字节串，可含零字节。
  空列名对应普通读取返回的默认值。同一记录内的列名必须唯一。
  写入会按列名的字节顺序排列副本，保留调用者的数组顺序。
- `Transaction.putEntity(key, fields, family)` 整行替换。省略的列在新版本中消失。
  `putEntityUntracked` 跳过冲突跟踪，悲观事务仍需取得锁。两种写入都参与保存点、
  提交和回滚。先检查重复列名，再把请求交给引擎。
- `getEntity(key, family, snapshot)` 读取事务内的待提交修改和底层数据，
  找不到精确的键时返回 `null`。普通键值显示为只有一个空列名的记录。
  返回数组中的列名和值是独立副本，可在事务和数据库关闭后继续使用。
- `getEntityForUpdate(key, family, exclusive, snapshot)` 默认请求独占访问，
  传 `exclusive=false` 请求共享访问。键不存在时也会建立读取依赖。
  在悲观事务中，读取成功取得锁后，复制结果失败仍可能保留锁。可回滚事务释放锁。
  以上方法的 `family` 默认指向默认列族，读操作的 `snapshot` 默认为 `false`。
  设为 `true` 时需要已有事务快照。
- 事务写入使用上游 C++ 的 `PutEntity` 和 `PutEntityUntracked`。Windows 运行库未导出
  构造和销毁 `PinnableWideColumns` 所需的 `Cleanable` 符号。两个平台都用事务迭代器
  定位并核对完整键，读取 `columns()` 后立即复制并关闭迭代器。更新读取先用
  `GetForUpdate` 建立依赖。此路径不计算为直接调用 `GetEntity` 或 `GetEntityForUpdate`。
  读取一个键时需要建立迭代器，大批量查询应先评估成本。

### 在事务中更换快照

[交班盘点](examples/shift_inventory.xl)把第一次写入盘点单时的库存作为期初数量。
第一次补货后开始盘点，记录 18 件。第二次补货后普通读取返回 23 件，
期初视图仍返回 18 件。更新快照后再保存交班数量。运行时请把
`XLANG_KV_PATH` 指向新的测试目录。

- `tx.setSnapshot()` 立即取得新的冲突检查边界。返回的 `TransactionSnapshot.sequence`
  是复制的序列号，空库也可能返回有效的 0。`tx.currentSnapshot()` 在没有快照时
  返回 `null`。这些信息可在事务结束后查阅，不能用于重新打开历史视图。
- 默认读取仍返回当前的已提交数据和本事务的修改。显式传入 `snapshot=true`
  可使用当前快照。没有快照时这样读取会抛出 `ValueError`。更新和清除快照
  不会取消已跟踪的读写。两项操作都会使本事务已创建的迭代器失效，请重新创建。
- `tx.setSnapshotOnNextOperation()` 返回 `SnapshotNotice`。先前的快照仍可读取。
  普通查询不触发通知。RocksDB 实际建立快照时才更新 `notice.deliveryCount()`
  和 `notice.latest()`。后者在第一次通知前返回 `null`。触发更新的
  `getForUpdate`、`getPinnedForUpdate` 或 `multiGetForUpdate` 若指定
  `snapshot=true`，这一次仍读取调用前的快照，下一次读取使用新视图。
- `tx.clearSnapshot()` 清除当前视图和待处理请求。再次预约或立即设置快照
  也会替换当前预约。回滚到保存点会恢复当时的视图和预约，因此同一个
  通知对象可能多次收到更新。释放保存点会保留当前的视图和预约。
- 通知对象只保存次数和最新序列号。`notice.close()` 释放观察方的引用，
  不取消请求。事务结束后仍可读取未关闭的通知。请在同一线程串行使用事务和通知。
  已进入准备阶段或已关闭的事务不允许再取得、更换或清除快照。

### 事务中的操作量和锁

设置一个全新的 XLANG_KV_PATH 后运行 examples/dispatch_changes.xl。调度员更新两个订单，其中一笔发生两次状态变化。程序在提交前检查持锁键数，超出预算就回滚。

Transaction.metrics() 返回独立的 TransactionMetrics 快照。关闭数据库后仍能读取已有快照。请在提交、回滚或关闭前采集，同一事务及其别名不能并发使用。已决事务的所有别名再次采集都会抛出 RuntimeError。

- trackedKeys 按列族和键去重。悲观事务统计当前锁住的键，乐观事务统计提交时要检查冲突的键。getForUpdate 也能增加这个计数。
- puts、putEntities、deletes、merges 分别记录事务内的操作次数。重复写会累计，回到保存点后计数也随之恢复，不能据此推断最终行数。putEntity 和 putEntityUntracked 成功时增加 putEntities。
- elapsedMs 从事务开始计时，单位为毫秒。id 是引擎的事务编号，可能为零，请勿用作持久业务编号。
- state 对应 SDK 的八个 TXN_ 常量。通常可观察到 TXN_STARTED 和 TXN_PREPARED。同步调用不保证能观测到过渡状态，提交或回滚成功后请使用调用结果判断结局。
- 此接口依赖两套已锁定的 C++ 头文件、运行库和 db/c.cc 中的句柄布局。更换 RocksDB 时应一起重新核对。

### Transaction batches and column families

- `createColumnFamily(name)` works on ordinary and transactional databases.
  `flushColumns(families, wait=true)` submits one multi-column flush.
- `transaction.rebuildFromWriteBatch(batch)` replays mutations into the
  current transaction. Use a savepoint before replay if a failed operation
  must be undone. Range deletion is unsupported during replay.
- `transaction.writeBatch()` returns a live, read-only indexed batch. Use
  `count()`, `data()`, `get(key, family)` or `getWithDatabase(key, family)`.
  A copied data buffer survives the transaction. Access to the view expires
  at prepare or transaction end. Close the view to release its owner.
  `target.rebuildFromIndexedBatch(view)` replays another transaction's batch
  in the same database, subject to normal lock conflicts.
- `setReadTimestampForValidation(uint64)` and `setCommitTimestamp(uint64)`
  forward to the upstream void setters. Neither setter reports whether the
  underlying engine accepted the value. The default comparator does not
  enable user-defined timestamps. See `test/rocksdb_replay.xl`.

### UInt64Add

Pass `uint64Add=true` on each open, including reopen and read-only opens,
via `openColumnFamilies`, `openColumnFamiliesReadOnly`,
`openTransactionDatabase` or `openTransactionColumnFamilies`.
The built-in operator applies to the opened families and to new families
created from that database. Keys are arbitrary bytes. Values and operands
are eight-byte unsigned little-endian counters. Use `merge(key, operand)`
on the database or column, or `merge(key, operand, family)` on a transaction
or write batch. Addition wraps modulo 2^64. See `test/rocksdb_merge.xl`.

### 查询月台被哪个事务占用

在全新的 `XLANG_KV_PATH` 下运行 [月台占用诊断](examples/dock_locks.xl)。
第一个事务预订 A17 后暂不提交。第二个事务把锁等待设为零，尝试预订
A17 遇到冲突。程序用 `db.lockOwners()` 查找 A17 上的独占锁，把持有者
和 `booking.metrics().id` 核对，再锁定 B03、检查空位并写入。两个事务
提交后，锁表为空。输出为 `A17 held by truck-1, truck-2 booked B03, 0 locks left`。

- 悲观事务库的 `lockOwners(maxOwners=65536, maxKeyBytes=16777216)`
  调用所配 SDK 的 `TransactionDB::GetLockStatusData()`。每条 `LockOwner`
  有列族编号 `familyId`、二进制键副本 `key`、独占标志 `exclusive` 和
  `transactionId`。同一键有两个读者会返回两条记录，顺序未指定。
  允许空键和含零字节的键。事务结束和数据库关闭不影响已返回的副本。
- 计数和键字节上限都在 0 到 2147483647 之间。每个持有者各计一次键长。
  超出任一上限会抛出 `ValueError`，不会返回部分记录。RocksDB 先复制
  整张锁表，再核对上限。因此上限只能约束交给 xlang 的数据量。
  乐观事务库没有该锁表，调用会抛出 `ValueError`。句柄已关闭或读取失败
  会抛出 `RuntimeError`。
- 诊断结果不包含等待者，查询也不会保留锁。其他事务随时可能释放或
  取得锁。更新前仍需由自己的事务调用 `getForUpdate` 并检查实际结果。

### 释放未选中的月台

[月台预约](examples/choose_dock.xl)需要将 `XLANG_KV_PATH` 设为全新的数据库路径。
第一个事务用 `getForUpdate` 查看 A17 和 B03，选定 A17 后调用
`undoGetForUpdate(b"B03")`。第二个事务此时能订下 B03 并先提交。
范例最后读回两个预约，输出 `A17 truck-1, B03 truck-2`。

- `tx.undoGetForUpdate(key, family=null)` 交还一次对该键的更新读取。
  同一个键读取多次，需要交还相同次数。列族各自计数，键中的零字节保留。
  加锁事务可能释放对应的锁。乐观事务可能在提交时不再检查该键上的冲突。
  调用成功只表示已经向 RocksDB 提出请求。已经写入该键，或读取之后另设了
  保存点，可能使这次请求没有效果。该方法不会回滚写入，也不会移动保存点。
- `tx.setLockTimeout(milliseconds)` 调整当前加锁事务后续等待锁的时间。
  传 0 表示遇到冲突立即返回，传 -1 将该值原样交给上游。上限为
  9223372036854775 毫秒，以便换算为有符号 64 位微秒。乐观事务不使用读写锁等待。
- 两个方法只接收活动事务，拒绝已准备或已结束的事务。列族须属于同一个数据库。
  这两项适配依赖锁定版本的 C++ 接口，验收工具核对两端 `db/c.cc` 中的
  事务与列族句柄定义。

## Independent indexed write batches

Run `examples/indexed.xl` with a fresh `XLANG_KV_PATH`. An
`IndexedWriteBatch()` can be built before opening a database. It indexes
pending edits and supports savepoints. Use `db.writeIndexed(batch)` for an
atomic write, or `transaction.rebuildFromIndex(batch)` to replay into a
transaction with its normal conflict checks.

- `put`, `remove`, `singleDelete` and `merge` accept an optional column.
  Follow RocksDB's single-delete contract of one preceding put and no
  intervening merge or overwrite. The first named write retains the database
  until `clear()` or final release. A rollback preserves this association.
- `putParts`, `mergeParts` and `removeParts` concatenate the supplied parts into
  one logical key and, where applicable, one operand. `putLogData` adds a
  log record that does not contribute to `count()`.
- `batch.get(key, family)` reads only the batch. Use
  `db.getIndexed(batch, key, family, snapshot)` for fallback to stored data.
  The Windows 11.1.1 SDK also provides `db.getPinnedIndexed`. Close each pin
  after use. `db.indexedIterator(batch, family, snapshot)` merges a new base
  cursor with pending changes. It retains the batch, database, column and
  snapshot. A mutation or rollback attempt expires outstanding cursors.
  Close cursors even after expiration.
- The default `overwriteKeys=true` indexes the latest value while keeping
  the operations in the write batch. Set `reservedBytes` to preallocate
  storage, `maxBytes` to bound it and `protectionBytesPerKey` to 0 or 8.
  A custom `comparator` takes two callback-scoped `BatchSlice` values and
  returns a negative integer, zero or a positive integer. Its ordering must match
  any database used with this batch. Do not reenter the batch from its
  comparator. A failed comparison makes the index unusable. Release it with
  `close()`. The comparator stays alive while a cursor still needs it.
- `visit(visitor)` receives key and value slices, record kind and column ID.
  The visitor returns zero to continue. Use `.copy` before retaining bytes.
  Kinds are `INDEX_PUT`, `INDEX_DELETE`, `INDEX_SINGLE_DELETE`, `INDEX_MERGE`
  and `INDEX_LOG`. Log bytes are passed in the value. Neither mutation nor
  close is allowed during a visit.
- `data()` copies the serialized batch. `IndexedWriteBatch.fromData(data,
  families)` recreates its edits with a fresh sequence header. Supply the
  matching column handles for named edits. IDs belong to the source database.
  Both SDKs declare `rocksdb_writebatch_wi_create_from` without exporting it.
  The binding decodes the supported records with bounds and count checks.
  When restoring `transaction.writeBatch().data()`, one leading no-op
  reserved by a pessimistic transaction is skipped. It produces no callback.
  Later no-ops, prepare and commit markers are rejected. The raw
  `WriteBatch.fromData` reader continues to reject internal markers.
  Unsupported tags and missing columns are errors. Both SDKs explicitly
  exclude range deletion on indexed batches.
- `updateTimestamps(stamp, width)` replaces an existing key suffix. The
  callback takes the column ID and returns zero to skip or the exact byte
  length of the stamp. All key lengths are checked before the first change.
  The index is rebuilt afterwards. This does not configure the comparator
  for timestamp-aware database reads.

See `test/rocksdb_indexed.xl`, `test/rocksdb_records.xl` and
`test/rocksdb_comparator.xl` for complete examples.

## External SST files

Run `examples/ingest.xl` with `XLANG_KV_PATH` set to a fresh database path.
The parent directory must already exist and be writable. The example creates
a sibling SST and imports a copy. Use new file names because opening an SST
for writing can truncate an existing file.

```xl
auto writer = rocksdb.SstFileWriter()
writer.open(file)
writer.put(b"alice", b"green")
writer.put(b"bob", b"blue")
writer.finish()
writer.close()
db.ingestExternalFiles([file])
auto info = db.columnFamilyMetadata()
```

- Write point keys in strict comparator order. Binary keys and values may be
  empty. `add` is the older spelling of `put`. The other operations are
  `merge`, `remove` and half-open `removeRange`. Configure the matching merge
  operator on the destination, for example `uint64Add=true` for little-endian
  counters. A writer can open the next file after a successful `finish()`.
  `fileSize()` reports the native size estimate during writes and final bytes
  after finish. Closing an unfinished writer abandons the file. Do not import
  abandoned or failed files.
- `ingestExternalFiles(files, family)` accepts one or more paths for the same
  column. Omitting the column uses the default. With `moveFiles=true` RocksDB
  can remove sources on success. The default is to copy. The defaults for
  `snapshotConsistency`, `allowGlobalSeqno` and `allowBlockingFlush` are true.
  Disabling them can expose ingested keys in older snapshots or reject
  overlapping files. Both `ingestBehind` and `failIfNotBottommostLevel` default
  to false. To backfill without overwriting newer values, use
  `options=rocksdb.ALLOW_INGEST_BEHIND` from database creation onward and
  `ingestBehind=true` on ingestion. This uses universal compaction.
- `columnFamilyMetadata(family)` returns a snapshot of the column name, size,
  file count and levels. Each level includes its number, size and files.
  The relative file names, directories, sizes and binary smallest/largest keys
  remain valid after database close. Physical files can change during compaction.
- `SstFileWriter`, `openColumnFamilies` and `openColumnFamiliesReadOnly` accept
  an `options` string in the locked RocksDB parser's syntax. Open flags and
  an explicitly enabled uint64 merge operator take precedence. Newly created
  columns inherit the configured options. Use the same comparator for writing,
  ingestion and reopening. Both SDKs can silently ignore unknown comparator
  names. Use `rocksdb.REVERSE_BYTEWISE` for descending byte order.
- To export for an external database with a custom order, supply a synchronous
  `comparator` and its persistent `comparatorName` to the writer. The callback
  borrows two `BatchSlice` inputs and returns a signed comparison. The writer
  retains it until close. Reentry is forbidden. A callback exception invalidates
  the writer. The database must implement exactly the same order independently.
  The writer callback is never installed on RocksDB background threads.

## Timestamped data

Use `options=rocksdb.UINT64_TIMESTAMPS` on both the SST writer and database.
Timestamps for this comparator are eight little-endian bytes. Write newest
versions first for each key in an SST. Both writers and databases expose
`putAt(key, timestamp, value)` and `removeAt(key, timestamp)`. The database
also provides `singleDeleteAt` for a key written exactly once since its last
single deletion. Pass a column as the last argument for named columns.

`getAt(key, timestamp, family, snapshot)` reads the newest version at or below
the requested time and returns its value and actual timestamp, or null.
`multiGetAt(keys, timestamp, families, snapshot)` keeps the input order and
duplicates, with separate found, errorMessage, value and timestamp fields.
The optional snapshot also constrains visibility by sequence number. Supply
one family per key or omit the entire family list. See `test/rocksdb_timestamps.xl`.

### Recover a checkpoint at a timestamp

`rocksdb.openAndTrimHistory(path, options, names, timestamp, familyOptions,
syncWrite)` is experimental. **It permanently removes versions newer than the
cutoff from the database at path.** Use a new checkpoint of a healthy database
and keep the original until you have verified the result. A failed operation
does not guarantee rollback. Do not open the target elsewhere during recovery.

Supply every column family exactly once, including `default`. The optional
array of options follows the same order, as do the returned handles. For the
built-in `UINT64_TIMESTAMPS` comparator, pass exactly eight little-endian bytes.
Ordinary column families keep their data. Recovery disables database and
column family creation on a private options copy. The return value is a
writable database and its column handles. Close the handles before the
database. See [recover_stock.xl](examples/recover_stock.xl) for an example
that restores a separate copy and checks both ledgers at the latest time.

The 11.1.1 Windows package also exposes `SstFileManager`. Its
`openColumnFamilies` associates the manager and its environment with the
database. Set the size limit, compaction buffer, deletion rate and trash
ratio and query current usage as in `test/rocksdb_sst_manager.xl`. Closing
the manager or environment does not invalidate existing databases. The
9.11.2 Linux SDK has no C interface for this manager.

## Read and write options

Run `examples/scan.xl` with a fresh `XLANG_KV_PATH`. A lower bound is
inclusive and an upper bound is exclusive. The bounds follow the database
comparator. Call either bound setter with no argument to remove it. An
empty byte string is a real key.

```xl
auto options = rocksdb.ReadOptions()
options.setLowerBound(b"p")
options.setUpperBound(b"q")
options.setFillCache(false)
auto cursor = db.iterator(options)
options.close()
cursor.first()
while cursor.valid()
    print(cursor.key(), cursor.value())
    cursor.next()
end
cursor.check()
cursor.close()
```

- `setSnapshot(view)` retains the snapshot. Call `setSnapshot()` to clear it.
  A snapshot from another database is rejected. An iterator retains the
  database, the column and the original read options until close. Changing
  a shared options object copies its fields and owned bounds or timestamps
  before the mutation. Closing the public handles does not invalidate the
  iterator. Do not mutate an options object concurrently with its use.
- Pass settings to `getWith(options, key, family)`, `getPinned`, `multiGet`,
  `multiGetPinned`, `keyMayExist`, `iterator` or `iterators`. Read controls
  include checksum verification, cache fills, tier, tailing, readahead,
  automatic readahead, prefix and total-order seeks, pinning, internal key
  skip limit, background purge, ignoring range deletions and asynchronous
  I/O. The deadline is in microseconds since the Unix epoch. The I/O
  timeout is a duration in microseconds. Backend support for these settings
  depends on the filesystem and table format.
- `READ_ALL` allows storage reads. `READ_BLOCK_CACHE` permits memory and
  block cache reads and can report an incomplete result. `READ_PERSISTED`
  is for Get and MultiGet. `READ_MEMTABLE` is for iterators over memtables.
  Use tailing iterators for forward scans. The 9.11.2 Linux SDK retains
  `setManaged` but returns a not-supported error iterator when enabled.
- `db.iterators(families, options)` acquires a consistent set in a single
  native operation. Repeated columns produce independent cursors. Check
  errors with `check()` after a scan. `refresh()` requests the latest view
  and requires repositioning on success. Native unsupported errors propagate.
- `setTimestamp(upper)` selects the latest visible version. With
  `setIterStartTimestamp(lower)` the range includes both timestamps and
  historical deletions. Use the comparator's timestamp width. In history
  mode `key()` preserves RocksDB's internal bytes, including the timestamp
  and eight-byte trailer. `userKey()` removes both. `timestamp()` returns
  the current version's timestamp. `versionInfo()` returns the sequence
  number and native record kind, for example 1 for a value or 20 for a
  timestamped deletion. See `test/rocksdb_history.xl`.
- `keyMayExist(key, family, options, fetch)` is a cache probe. A false
  `mayExist` means no cached value was obtained and RocksDB returned false.
  True with `valueFound=false` is inconclusive. Use `get` or `getWith` for
  a definitive read with error reporting. Pass `fetch=false` to omit the
  value. A cached empty value has `valueFound=true`.
- `multiGetPinned(keys, family, options, sortedInput)` returns an item per
  key including duplicates. The optional family applies to the whole list.
  Set `sortedInput=true` only if keys are already sorted by the column
  comparator. Each item contains an optional `PinnedValue` and an
  `errorMessage`. A null value with no error denotes a miss. Close every
  acquired pin independently. The Windows SDK accepts a prebuilt slice
  array. Empty keys use the portable path on both platforms.

`WriteOptions` controls synchronous writes, disabling the WAL, ignoring
missing column families, no slowdown, low priority and per-batch memtable
insertion hints. Disabling the WAL can lose unflushed writes on crash.
Use `putWith`, `mergeWith`, `removeWith`, `removeRangeWith`, `writeWith` and
`writeIndexedWith` with the options as the first argument. Range deletion
requires a column handle, including for the default column. Use
`singleDelete(key, family, options)` only for a key with one unmatched
put and no intervening merge. See `test/rocksdb_write_settings.xl`.

## Pinned and batched reads

`getPinned(key, family)` returns null for missing keys. For a hit, `size()`
reports the byte length and `copy()` returns owned bytes. Call `close()` on
the pin to release the native slice and its database reference. RocksDB may
copy data internally. A transaction also offers `getPinnedForUpdate`.

`multiGet(keys, families)` returns one `ReadResult` per input in order,
including duplicates. Omit families to use the default column or supply
one handle per key from the same database. Check `errorMessage` for a
per-key failure, then `found` before using `value`. An empty value has
`found=true`. Transactions also provide `multiGetForUpdate`. Use
`test/rocksdb_reads.xl` for examples with binary keys and lock conflicts.
