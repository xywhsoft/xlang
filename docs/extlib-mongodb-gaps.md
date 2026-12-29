# MongoDB C 驱动接口复核

按 MongoDB C Driver 2.5.10 的当前头文件目录复核。统计单位是不同的函数名，含内联辅助函数。
同一个名称只进入一个分组。下表是 Windows x64 候选包的接口证据，不替代服务、回调或错误语义测试。

| 证据 | 2.55.0 | 2.56.0 | 2.57.0 | 2.58.0 | 2.59.0 | 2.60.0 | 2.61.1 | 2.62.0 | 2.63.0 | 2.66.0 | 2.67.0 | 2.68.0 | 2.70.0 | 2.71.0 | 2.73.0 | 2.74.0 | 2.75.0 | 2.76.0 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| xlang 直接声明或原生适配器导入 | 854 | 855 | 857 | 866 | 869 | 872 | 873 | 880 | 881 | 882 | 883 | 884 | 889 | 891 | 891 | 891 | 891 | 909 |
| 另行编译得到的内联调用路径 | 36 | 36 | 36 | 59 | 59 | 59 | 61 | 61 | 61 | 61 | 61 | 61 | 61 | 61 | 66 | 72 | 85 | 85 |
| 仍有待核事项 | 231 | 230 | 228 | 196 | 193 | 190 | 187 | 180 | 179 | 178 | 177 | 176 | 171 | 169 | 164 | 158 | 145 | 127 |
| 合计 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 | 1121 |

2.55.0 与 2.56.0 的差异只有 `mongoc_client_pool_pop`。2.55.0 的报告将它留在 `unclassified`，
2.56.0 的适配器增加了该导入。两个版本都保留 `mongoc_client_pool_try_pop`。
截至 2.57.0，36 项内联证据来自 32 个向量、3 个数值和 1 个 BCON 辅助函数。工具逐组核对路径起点、
终点和剩余名称，避免把同一条声明重复计入。

## 2.76.0 OIDC 回调

[客户端](../lib/bindings/mongodb/test/oidc.xl)、[池](../lib/bindings/mongodb/test/oidc_pool.xl)和
[错误恢复](../lib/bindings/mongodb/test/oidc_errors.xl)检查延迟请求、重复使用、首次取用的顺序及操作异常。
[发货台](../lib/bindings/mongodb/examples/dispatch_identity.xl)仅做离线配置检查。
接口核对要求 12 个 xlang 桥接入口和 18 个 SDK 导入同时存在。连接池和客户端分别安装回调。
驱动只保存所属原生对象的稳定地址，借用的闭包仅在发起操作的线程上有效。
提供方收到的版本、可选用户名和截止时间均为快照，驱动收到独立凭据副本。

`ownership_test.c` 的 `--oidc` 在两个优化级别各检查 14 组原生请求。
[托管回调验收](../tools/check_mongodb_oidc.py)在临时包中编入合成请求，验证拒绝、取消、
过期、用户异常、回调重入保护以及关闭后可读的参数快照。正式包不含测试入口。
测试使用锁定 SDK 的内部参数构造函数，不使用用户登录信息。身份服务、真实令牌刷新、驱动缓存失效和 Linux 运行仍待验。

## 2.75.0 BSON 字段索引

[装箱复核](../lib/bindings/mongodb/examples/reconcile_scans.xl)读取离线扫描记录，按发生顺序累加同名字段，
计入冲销。[字段位置](../lib/bindings/mongodb/test/field_index.xl)、
[标量值和时间范围](../lib/bindings/mongodb/test/indexed_scalars.xl)及
[错误恢复](../lib/bindings/mongodb/test/field_index_errors.xl)可独立运行。

`FieldIndex` 在私有 BSON 副本上记录顶层键的位置和字节数。不接受外部提供的偏移量。
`index_seek` 先检查位置，再用 `bson_iter_init_from_data_at_offset` 恢复字段。
只有定位成功才读类型，各取值入口在 C 层重新检查实际类型。原有顺序读取接口仍使用带检查的函数。
调用图检查要求 13 个内联函数来自对应的索引入口，类型读取还必须经过定位函数。
当前 `checkedVariant` 组已没有待核名称。此处统计的是声明和调用证据，Linux 运行仍待验。

Windows 原生测试用 `ownership_test.c` 的 `--field-index` 在两档优化下各核对 256 份文档、
2,560 个字段。覆盖长度从 0 到 255 的 UTF-8 值、带符号时间边界、重复键、类型不匹配、
三种损坏输入、字段上限和 256 次索引分配失败后的重试。

## 2.74.0 ObjectId 清单

[标签续打](../lib/bindings/mongodb/examples/resume_labels.xl)按完整的 ObjectId 顺序定位第一条待打印记录。
[读取与生命周期](../lib/bindings/mongodb/test/id_list.xl)、[排序与查找](../lib/bindings/mongodb/test/id_order.xl)
和[错误处理](../lib/bindings/mongodb/test/id_list_errors.xl)覆盖两种输入、重复编号、无序清单、范围错误和关闭后的副本。

`ObjectIdList` 在解析每组 24 字节前用 `bson_oid_is_valid` 校验。二进制输入按 12 字节一组复制。
创建时记录顺序，后续读取检查下标。绑定只把有效的、已存入清单的编号交给 SDK 内联函数。
六项新增证据分别对应十六进制解析、比较、相等性、复制、时间和散列。工具核对调用图中的入口和目标。
2.56.0、2.57.0 的对照测试保留原统计，当时 `checkedVariant` 余下 13 个迭代器名称。

Windows 原生测试在两种优化级别下把 257 项清单与逐项读取对照，遍历 256 个搜索前缀和
48 个非法字符位置，另行注入清单与单项副本的分配失败。运行 `ownership_test.c` 的
`--id-list` 即可复测。上游内部分配失败以及 Linux 行为另行验证。

## 2.73.0 二进制字段的数值读取

[冷链记录](../lib/bindings/mongodb/examples/sensor_packet.xl)用 `BinaryView` 从 BSON 字段中读取不同宽度的数值。
[整数与生命周期](../lib/bindings/mongodb/test/binary_numbers.xl)、[浮点数](../lib/bindings/mongodb/test/binary_floats.xl)
和[偏移边界](../lib/bindings/mongodb/test/binary_bounds.xl)分别验证两种字节序、非对齐位置和错误后的重读。

本次新增 5 条内联路径。载荷的字节序与当前主机不同时，适配器从不要求对齐的地址复制数值，
再调用锁定头文件中匹配宽度的 `__bson_uint16_swap_slow`、`__bson_uint32_swap_slow`、
`__bson_uint64_swap_slow`、`__bson_float_swap_slow` 和 `__bson_double_swap_slow`。
检查工具逐条核对起点和直接调用关系。这 5 项不计入动态库导入数。

Windows 原生验证在 O1 和 O2 下各遍历了两种字节序的全部 16 位无符号值。
另按位比较了 32 位和 64 位整数、负零、非正规数、无穷值和带有效载荷的静默 NaN。
这些结果限于本次 x64 小端主机，Linux 与大端主机运行另计。

## 2.72.0 游标服务器编号与重读

两个 SDK 兼容名称 `mongoc_cursor_get_hint`、`mongoc_cursor_set_hint` 没有独立导出。
xlang 的 `hint` 与 `setHint` 分别调用 `serverId` 与 `setServerId`，共享同一个目标服务器。
[拣货计划](../lib/bindings/mongodb/examples/pick_routes.xl)对两个独立副本使用 `cloneAt`。
[边界测试](../lib/bindings/mongodb/test/cursor_target_errors.xl)还区分查询条件和选项里的 `serverId`。

驱动在读取选项时把正整数转换成无符号 32 位值。旧候选包将 4294967297 读成 1。
适配器现在先排除超出上限的 64 位整数。原生检查在两档优化下各执行 32 轮，
对比适配器与驱动的读写，另测复制失败、引用计数和关闭顺序。
本次没有增加 SDK 函数名。两个旧名称仍作为兼容项单列，Linux 运行待验。

## 2.71.0 客户端与连接池的 TLS 配置

[发运配置](../lib/bindings/mongodb/examples/secure_dispatch.xl)在新的 URI 快照上开启 TLS。
适配器在第一次借出连接或发起请求前，分别调用 `mongoc_client_set_ssl_opts` 和
`mongoc_client_pool_set_ssl_opts`。拒绝与 URI 冲突的选项，并在初始化失败时释放复制的 URI。
Windows 不通过 Schannel 导入文件。Linux OpenSSL 的文件设置、真实服务、证书链和吊销行为仍需专项验收。
两项函数名移入原生导入项，仅表示链接证据。

## 2.70.0 TLS 客户端流

[发运网关](../lib/bindings/mongodb/examples/dispatch_gate.xl)先进行 TLS 握手。
新纳入五个导入，分别用于取得默认配置、按主机名创建流、定位 TLS 层以及分步和阻塞握手。
2.5.10 的 `mongoc_stream_get_tls_stream` 要求链中已经存在 TLS 层，只对成功创建的 TLS 流调用。
握手超时上限避免阻塞路径在转换微秒时超出 32 位有符号范围。

Windows 端的 Schannel 使用默认信任配置。回环用例验证握手拒绝、轮询和阻塞超时、
分配失败、流交接与关闭。未在 Windows 安装测试根证书，不将失败路径计作受信任的连接成功。
Linux SDK 使用 OpenSSL，单独验收。

## 2.69.0 按需缩小 BSON 缓冲区

[装车交班](../lib/bindings/mongodb/examples/close_manifest.xl)保存独立快照，清空后减少预留空间。
`BsonBuffer.trim` 与 `reserve` 共用可回退的内存替换逻辑。两个字段的地址保持稳定，驱动继续通过
`bson_new_from_buffer` 借用当前指针和长度。分配失败时不改变原内容。

原生对照程序在独立进程中用 `bson_array_alloc0`、`bson_realloc`、`bson_realloc_ctx` 和
`bson_zero_free` 验证合法大小时的分配、重分配、文档读取和释放流程。锁定版 SDK 的内存分配失败
会终止进程。故障注入只针对绑定层的可恢复分配。四个辅助函数仅用于测试，未计入候选包导入，
没有检查释放后的内存。2.69.0 沿用 2.68.0 的名称分组和待核数量。

## 2.68.0 预检 BSON 归档

[签收对账](../lib/bindings/mongodb/examples/count_receipts.xl)用 `BsonReader.openArchive`
核对固定导出文件的记录数，再逐条统计可入库和破损件数。打开前检查普通文件、每条记录的
长度上限、剩余空间和结束字节。`next()` 继续检查字段并保存上一个有效位置。

Windows 的 ASCII 路径使用 `bson_reader_new_from_file`。中文等非 ASCII 路径使用宽字符打开
的受限读取器。两条路径都保留拒绝写入的句柄。Linux 使用 `bson_reader_new_from_fd` 接管
已预检文件的描述符副本，调用方须保证文件不变。Windows 上表只增加一个驱动导入，
Linux 的导入和运行结果单独核对。文件读取器和回调读取器使用不同的所有权规则，
不能向驱动持有的文件句柄安装托管读回调。原生测试覆盖分配失败、提前关闭及读后关闭。

## 2.67.0 自定义客户端连接流

`SocketStream.withInitiator(client, factory, work)` 在单线程独立客户端上调用
`mongoc_client_set_stream_initiator`。驱动在需要新连接时把目标交给工厂。
工厂收到复制的 `UriHost` 和连接超时毫秒数，不能取得带凭据的 URI。
只有返回可用流时才移交所有权。工厂返回空值时，适配器向驱动报告
`MONGOC_ERROR_STREAM_CONNECT`。上层命令也可能收到包装后的服务器选择错误。

[预留装车通道](../lib/bindings/mongodb/examples/shipment_channel.xl)离线演示通道不足时的排队处理。
原生专项检查回调中断、错误域与错误码、TLS 拒绝和引用计数。
本机副本集用例检查流交接、已建立连接的复用、池和会话拒绝与异常后的默认连接。
各平台按实际运行回执验收。此入口只覆盖同步、非 TLS 的套接字流。
显式安装回调和恢复默认回调都遵循当前驱动的设置接口，不保留外部安装的其他工厂。

## 2.66.0 子进程重置

`Connection.resetAfterFork()` 调用 `mongoc_client_reset`。驱动按代次区分会话和游标。
绑定也会检查旧会话派生的数据库、集合、批处理及尝试恢复的变更流，防止它们继续使用旧会话。
已借出的池客户端、会话以及活跃事务回调中的重置直接返回失败。旧资源仍可按任意顺序关闭。

[打印订单标签](../lib/bindings/mongodb/examples/worker_snapshot.xl)离线演示保存批次的重新读取。
Windows 原生测试用同一个已失效游标对照驱动和绑定的错误域及错误码。
Linux 专项另在启动连接池之前实际调用 `fork()`，只在子进程重置，随后由父进程读取原批次。
该项须以 Linux 的运行回执为准。两种原生测试均使用自包含的批次，不能证明服务器上的
`killCursors` 和 `endSessions` 消息已在所有场景中得到验证。

## 2.65.0 管道描述符的所有权

[发货单汇总](../lib/bindings/mongodb/examples/scan_dispatches.xl)使用 `JsonReader.takeFd(0)`。
它和 `BsonReader.takeFd` 都在构造成功后才接管原描述符，关闭读取器时释放原描述符和工作副本。
`fromFd` 仍只释放工作副本。两种模式都沿用现有的长度限制、读取位置和错误语义。
Windows 不将调用方的 C 运行库描述符直接传入驱动 DLL。文件对照测试用同一份 BSON
分别核对 SDK 文件读取器和绑定返回的记录、位置与结束信号。Linux 专项还对照驱动的两个
描述符构造函数在未读即关闭时的行为。专项测试里的直接调用不计入发布包导入数，
Windows 的接口分类仍为 881 项直接证据、61 项内联证据和 179 项待核。

## 2.64.0 数据库目录与兼容调用

[容量检查](../lib/bindings/mongodb/examples/catalog_budget.xl)用
`Connection.visitDatabases` 逐项检查可见数据库的磁盘占用。每项是独立副本。
回调可以提前停止，游标失败由 `Reply` 报告，回调异常保留原异常。
即使回调先关闭了连接，游标仍持有自己的引用，退出访问时释放。

[SDK 对照程序](../lib/bindings/mongodb/native/catalog_compatibility.c)比较原生接口。
在相同的临时实例中通过字符串、解析后的配置、新旧连接池构造客户端，释放配置后继续枚举。
对照名称集合及每个游标返回的条目。空选项使用空指针，带过滤或会话的请求保留选项文档。
旧的 `mongoc_client_find_databases` 不触碰构造时传入的错误参数。无效过滤条件下，
名称调用直接失败，游标调用要等到首次读取才检查错误。
另对两种数组起始函数写入相同的 512 项并比较最终 BSON 字节。
这些检查覆盖成功构造及部分错误路径。弃用名称没有加入正式绑定，
导入与内联统计沿用 2.63.0，仍需验证更多失败路径和 Linux 行为。

## 2.63.0 同层字段的成组追加

[冷链复检](../lib/bindings/mongodb/examples/inspection_fields.xl)将温度和重试次数作为一组写入。
`Document.appendFields` 内部用 `bson_init` 初始化临时文档，回调确认后执行一次 `bson_concat`。
正常、取消和异常路径均执行 `bson_destroy`。这里增加了 `bson_init` 本身的导入证据，原有的 `bson_new` 用于堆上对象。

[原生测试](../lib/bindings/mongodb/native/ownership_test.c)交替写入短字段和 8 KiB 数据，验证取消、不合法返回值、
字段顺序和重复字段名。回调返回前可用 `copy()` 保留独立副本。回调内对其他对象的修改不会回滚。

## 2.62.0 固定容量字符串

[货架标签](../lib/bindings/mongodb/examples/shelf_code.xl)先写入小缓冲区，再按返回长度保留一个终止零重试。
`bson_strnlen`、`bson_strndup`、`bson_strncpy` 和 `bson_strcasecmp` 分别用于长度、复制和比较。
`bson_snprintf` 写入调用方缓冲区，`bson_vsnprintf` 检查分配前的长度，`bson_strdupv_printf` 创建完整结果。
新增的七个导入来自上轮两端均有导出的 53 个其他待核名称。按相同分组还剩 46 个。

[原生对照](../lib/bindings/mongodb/native/ownership_test.c)在 0 至 24 字节的每种容量下逐字节比较缓冲区，
包含写入范围前后的哨兵。格式化层只接受单个已验证类型的字段，可以输出字节片段，
不开放任意参数列表。可用格式、数值范围和内存上限见[使用说明](../lib/bindings/mongodb/README.md)。
示例与原生对照没有验证任意区域设置下的字符排序。

## 2.61.1 两端 SDK 导出核对

[导出记录](../dev/release-materials/provenance/extlib-api-parity-mongodb-sdk-exports-20261228.json)
按名称和声明所在头文件比较了两个 2.5.10 目录。两端的 1,121 个名称相同。
Windows DLL 和 Linux SO 中，libbson 均导出其中 276 个，libmongoc 均导出 755 个，逐库集合相同。
下表按 Windows 调用证据分组。Linux 只检查二进制的动态符号。

| Windows 调用证据 | 两端均导出 | 两端均无独立导出 |
| --- | ---: | ---: |
| 直接声明或原生导入 | 873 | 0 |
| 另行编译确认的内联路径 | 0 | 61 |
| 关闭的客户端加密选项所涉及的接口 | 105 | 0 |
| 其他待核事项 | 53 | 29 |
| 合计 | 1031 | 90 |

187 个待核名称中，158 个可从两端的动态库按名查到。两个 SDK 都关闭了客户端加密，
因此应单独验证这 105 个入口关闭时的行为。另 29 个没有独立导出的待核名称包括 19 个免检查访问器、
7 个断言或字节序辅助函数、2 个游标旧名和 `bcon_extract_va`。这两个游标旧名在 xlang 仍可使用，
由 `get_server_id` 和 `set_server_id` 对应的调用实现。以上分组没有扣减语义待核数量。

`BsonReader.tryFromFile` 的 2.61.0 版本遗漏了起始偏移，导致 `tell()` 给出相对位置。
2.61.1 恢复了绝对文件位置。[文件回归用例](../lib/bindings/mongodb/test/reader_open.xl)
从偏移 2 开始读，在另一种构造方法中用原检查点继续读取，最后核对截断后的位置。

[导出检查工具](../tools/check_mongodb_exports.py)使用支持 PE 和 ELF 的 GNU objdump。
传入 `--windows-sdk` 指向 Windows SDK 的 include 目录，`--package-root` 指向包含 mongodb 目录的候选包根目录，
`--windows-api` 指向对应的 API 报告。用 `--linux-sdk` 指定包含 include 和 lib 的 Linux SDK 根目录。
另外传入双方的 `--windows-catalog`、`--linux-catalog` 和结果路径 `--receipt`。
本轮还在 Windows 上按名称加载导出，用 `nm -D --defined-only` 独立核对 Linux 函数集合。

## 2.61.0 文件打开诊断

`BsonReader.tryFromFile` 和 `JsonReader.tryFromFile` 在打开文件失败时返回错误域、错误码和独立的消息副本。
[订单回退](../lib/bindings/mongodb/examples/import_fallback.xl)区分了无法打开当日文件和解析失败。
[重试测试](../lib/bindings/mongodb/test/reader_open.xl)检查英文及中文路径和重新打开后的旧诊断。
[边界测试](../lib/bindings/mongodb/test/reader_open_errors.xl)分别检查末尾定位、越界、参数和解析错误。

本版新增导入 `bson_strerror_r`。另行编译的适配器调用图确认了 `bson_error_reset` 和
`bson_error_clear` 两条内联路径。BSON 文件仍由带长度上限的回调读取。直接调用
`bson_reader_new_from_file` 的 Windows 归档路径见 2.68.0。

## 2.60.0 稳定 API 配置

`mongoc-optional.h` 中的 5 个公开函数都用于开关的初始化、复制、显式赋值和读取。
新增导入为 `mongoc_optional_init`、`mongoc_optional_copy` 和 `mongoc_optional_set_value`。
2.5.10 返回的配置字段是只读借用值。要移除字段，适配器在新配置上只写入有值的选项。

[配置测试](../lib/bindings/mongodb/test/api_defaults.xl)覆盖两个输入、两个开关的 81 种组合，
区分未设置、关闭和开启，检查关闭原对象后副本仍然可用。
[命令测试](../lib/bindings/mongodb/test/api_commands.xl)进一步核对实际发送的命令中哪些字段缺省，哪些为显式的关闭值。
[导入任务](../lib/bindings/mongodb/examples/api_profile.xl)演示为两个场景派生不同配置。

## 2.59.0 驱动休眠观察

新增 `mongoc_client_set_usleep_impl`、`mongoc_usleep_default_impl` 和 `bson_gettimeofday` 三个导入。
[重试预算](../lib/bindings/mongodb/examples/retry_budget.xl)在本机使驱动等待下一次扫描。
[计时测试](../lib/bindings/mongodb/test/driver_waits.xl)核对请求时间、单调时钟间隔、墙上时钟时间戳和清零前的快照。
[所有权测试](../lib/bindings/mongodb/test/driver_wait_errors.xl)覆盖连接池拒绝、关闭及子对象延长客户端生命周期。

2.5.10 的头文件注释提到返回旧函数，实际声明与实现返回 `void`。观察器只在绑定拥有的独立客户端上安装，
调用原生默认休眠函数，并在取消观察或最终释放时恢复默认值。连接池的拓扑由多个客户端共享，不能逐个安装。
这个入口不开放任意脚本休眠函数。Linux 新版和 OIDC 共享钩子的运行行为还需复核。

## 2.58.0 分段投影

[出库标签](../lib/bindings/mongodb/examples/dispatch_label.xl)用两套独立的上下文读取嵌套订单，
在新文档中重新组织字段。新增 9 个原生导入，覆盖初始化、打开子文档、追加和退出等操作。
另有 23 个内联类型检查路径。算上已有的迭代器存储检查，24 个 `bcon_ensure_*` 都能在关闭内联的
独立构建中追溯到实际的 xlang 入口。这些函数用于约束 C 宏的参数类型。

锁定的 2.5.10 头文件将 `BCON_EXTRACT_CTX` 展开为 `bcon_extract`，会把上下文当作第一个参数值。
适配器直接调用 `bcon_extract_ctx_va`，仅在已知存在可退出的层级时调用无返回值的 `bcon_extract_ctx`。
带分隔符前缀的键走字面查找。没有向 xlang 暴露任意参数列表。

[原生用例](../lib/bindings/mongodb/test/projection_native.c)链接候选适配器和对应的 libbson。
Windows 两个优化级别逐字节比较 27 个字段，覆盖所有 BSON 值类型、二进制子类型、内嵌零字节、
空键和括号开头的键。另测 32 次父子层级切换、99 层嵌套和中途丢弃。
数组在投影中按整体复制。分段构造和匹配数组元素仍需通过数组构建器及文档提取等独立入口完成。

## 2.57.0 读取回调

新增导入 `bson_reader_set_read_func` 和 `bson_reader_set_destroy_func`。
适配器在读操作结束前撤下对托管输入状态的借用，再次读取时重新绑定。
原生析构函数只释放读取器持有的本地资源。xlang 在原生状态释放后
调用最后登记的清理函数。[交班汇总](../lib/bindings/mongodb/examples/shift_handoff.xl)
演示了两次读取之间切换来源，累计位置为 32 字节。

同一组 Windows 原生用例以两种优化级别运行，各切换输入 64 次，交替测试
完整文档边界和正常末尾。在读回调内尝试切换来源、读到一半截断后切换来源
都会被拒绝。输入切换不会触发用户清理函数，显式关闭时可观察清理异常。

## 2.76.0 待核事项

| 项目 | 名称数 | 下一步要验证的行为 |
| --- | ---: | --- |
| SDK 配置关闭的客户端加密功能 | 105 | 记录 SDK 构建开关。单独检查各平台能否调用以及禁用时返回的状态，不能据此推断符号缺失。 |
| 相关操作 | 8 | 客户端、池、目录和数组共 6 项已有 Windows 原生对照，尚待核对更多失败行为和 Linux 结果。另有 BSON 和 JSON 的两个描述符入口。 |
| 游标兼容别名 | 2 | 两端均无独立导出。已核对 Windows 的读写、重复指定和独立副本，Linux 运行待验。 |
| BCON 上下文 | 1 | 头文件声明了 `bcon_extract_va`，Windows 和 Linux 均无独立导出。继续对照可用的上下文提取调用。 |
| 内存和断言 | 8 | 核对进程级设置和异常边界。 |
| 其他辅助函数 | 3 | 尚待核对驱动辅助函数的可用范围。 |

报告的 `reviewGroups` 列出逐项名称，`relatedCalls` 给出有证据的相关目标。
历史报告中的 `bson_iter_utf8_len_unsafe` 可对照 `bson_iter_utf8` 的长度输出。
找到相关操作后仍保留原条目，直到确认其语义及限制。新出现且不符合规则的名称进入
`unclassified`，不会自动标记通过。

## 2.56.0 与 2.57.0 带检查的迭代器和 ObjectId 读取

[原生对照程序](../lib/bindings/mongodb/test/checked_accessors.c)只对经过验证且
类型匹配的值调用免检查版本。Windows x64 分别使用两个候选包原有的 libbson 2.5.10，
分别以 `-O1` 和 `-O2` 编译。每次读取 630 份文档中的 5,670 个字段，
比较 36 对 ObjectId。Linux x64 仍待运行。

| 对照项 | 数量 | 核对范围 |
| --- | ---: | --- |
| 迭代器 | 13 | 键、字段类型、布尔值、有符号整数边界、双精度位型、Decimal128 双字、日期的秒和微秒、代码、UTF-8 长度及借用指针、ObjectId 指针 |
| ObjectId | 6 | 24 位十六进制串的大小写、复制、相等性、顺序、散列、创建时间 |

两个 UTF-8 入口共用 `bson_iter_utf8`，共对应 18 个已有的带检查入口。
文档包含空串、多字节字符及嵌入零字节的值。负毫秒转换按锁定 SDK 的
截断商和带符号余数比较。错误类型只传给带检查的函数。
这 19 项在当时的报告中归在 `checkedVariant` 组，记录为合法输入上的对照结果，
不增加导入数。上游的免检查入口不会直接暴露给 xlang。

## 复核方法

用同一份 SDK、头文件目录清单、候选包和运行时头文件重做接口检查。以下命令中，
`$sdk` 是包含 `bson-2.5.10` 和 `mongoc-2.5.10` 的 include 目录，
`$packages` 是包含 `mongodb` 的父目录，`$catalog` 是
[头文件扫描工具](../tools/catalog_extlib_header.py)生成的 JSON 文件。

```powershell
python tools/check_mongodb_api.py --sdk-root $sdk --package-root $packages --runtime-include $runtimeInclude --catalog $catalog --receipt api.json
python tools/review_mongodb_api.py --sdk-root $sdk --package-root $packages --catalog $catalog --api api.json --receipt review.json
python tools/check_mongodb_oidc.py --package-root $packages --sdk-root $sdk --cli $cli --receipt oidc.json
python tools/check_mongodb_accessors.py --package-root $packages --headers $sdk --api api.json --review review.json --receipt accessors.json
python -m unittest discover -s tools -p "test_check_mongodb_accessors.py"
python -m unittest discover -s tools -p "test_*mongodb_api.py"
```

复核工具校验清单、两份入口头文件和原生库的 SHA-256，记录实际读取的
`mongoc-config.h`、包清单及接口报告的哈希。构建选项来自指定 SDK 的配置头，
报告不据此证明运行库的实际功能。Linux 需使用对应平台的 SDK 和包分别生成报告。
