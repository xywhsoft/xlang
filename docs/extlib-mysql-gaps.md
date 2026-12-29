# MySQL 2.42.0 客户端接口核对

Windows 使用 MariaDB Connector/C 3.4.11。Linux 使用候选环境中的 3.4.9 头文件与同版 ELF 库。
两端均做了签名编译和符号核对。本文没有将交叉编译计入 Linux 运行验收。

## 客户端插件

2.41.0 的[套接字驱动检查](../lib/bindings/mysql/examples/socket_driver.xl)读取内置插件的元数据。
`findClientPlugin` 对应 `mysql_client_find_plugin`，未注册时允许驱动从指定目录加载。
`loadClientPlugin` 的无参数形式调用 `mysql_load_plugin`，单个文本参数形式通过
`mysql_load_plugin_v` 传入。临时客户端关闭前复制结果和错误信息。

[独立验收工具](../tools/check_mysql_plugins.py)在临时目录构建两个跟踪插件，分别验证零参数和一个文本参数。
测试包含错误类型、初始化失败、修正参数后重试、重复加载和查找已注册插件。
不支持任意 C 可变参数。

2.42.0 通过 `mysql_client_register_plugin` 注册模块静态表中的描述结构。
[发货终端自检](../lib/bindings/mysql/examples/terminal_plugins.xl)可以在进程内注册两个跟踪插件。
[原生测试](../lib/bindings/mysql/native/plugin_test.c)调用真实 SDK，在初始化回调中尝试重入。
它还检查查询对象与模块记录分配失败、重复注册、加载失败后的再次注册和模块驻留情况。
同名同类型重复注册返回已有插件，未被采用的模块立即释放。
完整的参数和生命周期约束见[插件说明](../lib/bindings/mysql/README.md#注册模块中的静态插件)。
这里只检查注册与元数据，其他类型的插件仍需单独验证业务回调。

## 分块输入与回调恢复

[分批收货](../lib/bindings/mysql/examples/crate_feed.xl)展示与 Connector/C 的本地导入回调同步供数。
`loadLocalStream` 使用 `mysql_set_local_infile_handler` 注册一次性输入，结束后恢复之前的四个函数指针和用户数据。
[入库检查](../lib/bindings/mysql/examples/intake_gate.xl)在普通 SQL 不得读取文件时显式提供数据。
同步和异步连接的 `restoreLocalInputDefaults` 都调用 `mysql_set_local_infile_default`。
上游 3.4.11 的这个函数只设置四个函数指针，绑定同时把用户数据指向当前客户端。
原生测试将四个指针逐个与 SDK 的默认值对照，另测 32 轮切换和分配失败恢复。

客户端桥接签名共 39 个，包含文件处理方式的设置与查询、读取回调和字节块复制。
使用 `check_native_extlib.py mysql --mysql-local-only` 选择固定输入、分块输入和文件处理的九个程序。
用同一临时测试实例单独运行 `statement_test.c` 的 `--local-only`，检查读入成功或中断后
能否继续访问数据库、回调能否恢复及分配计数能否归零。仅在启用本地导入的测试环境中运行。

## 文件读取和轮转

`BinlogReader.openFile` 在不连接数据库的情况下逐条读取明文 v4 日志，和内存读取器共用
`xl_mysql_binlog_header` 与 `xl_mysql_binlog_verify`。检查事件大小、校验策略和轮转位置后
才移动逻辑偏移。轮转文件名为独立的字节串。见[归档检查器](../lib/bindings/mysql/examples/archive_commits.xl)。

锁定的 Windows Connector/C 3.4.11 源码中，`libmariadb/mariadb_rpl.c` 的文件分支把局部
`MYSQL` 对象传给 `ma_open`，`libmariadb/ma_io.c` 在 Windows 上会检查字符集字段。
同一版本的 `mariadb_rpl_fetch` 文件分支读取 `EVENT_HEADER_OFS` 个字节后只复制其中前 19
个字节，再从文件读取正文。文件流没有网络状态字节。绑定使用独立的二进制读取路径。
这些源码差异未证明此前异常退出的具体原因，原生文件模式仍不计入通过项。

## 离线日志校验

[订单审计](../lib/bindings/mysql/examples/audit_orders.xl)使用 `BinlogReader` 顺序读取，检查带 CRC32 的提交和停止事件。
原有 `readBinlogEvent` 仍支持从任意已有边界读取公共头，不推测文件的校验策略。
新接口校验格式描述和后续带校验的事件。两种接口都不调用原生文件打开函数。

用 MariaDB 10.11.18 的 `mariadb-binlog --verify-binlog-checksum --force-if-open` 对照五个合成样本。
校验开启、带使用中标志及后续校验关闭的三个样本均读出事务 137。格式描述或事务数据被改写的两个样本均失败。
Windows 原生测试还逐一检查从 0 到 180 字节的所有前缀，以及每个字节单独改动后的结果。
这组测试未覆盖真实主从复制、旧版无算法描述的文件或加密事件正文。

## 复制检查点与事件边界

[订单续读](../lib/bindings/mysql/examples/resume_orders.xl)从两次提交中选取最后一次，
按第 58 字节的检查点读到停止事件。详见[使用限制](../lib/bindings/mysql/README.md#读取订单日志的提交位置)。

| 证据 | Windows 3.4.11 | Linux 3.4.9 |
| --- | ---: | ---: |
| 主头文件声明去重 | 236 | 235 |
| 直接签名、桥接签名 | 20、39 | 20、39 |
| 普通常量，含 9 个事件及复制常量和 6 个插件类型 | 91 | 90 |
| 独立复制头文件导出中有引用且签名通过 | 10 / 10 | 10 / 10 |

`mariadb_rpl_init_ex`、`mariadb_rpl_close` 管理本地句柄，
`mariadb_rpl_optionsv`、`mariadb_rpl_get_optionsv` 处理文件名、位置、副本 ID、标志和半同步设置。
`mariadb_rpl_errno`、`mariadb_rpl_error` 读取诊断，已核对无错误状态，尚未注入客户端内部分配失败。
两个版本的标志字段都是 16 位。Windows 原生测试检查文件名独立副本、64 轮创建与释放、51 个长度前缀，
并验证无效参数不会覆盖已有设置。Linux 头文件缺少 `MYSQL_TYPE_VECTOR`。

单独的 Windows C 程序对 77 字节样本使用本地文件模式，进入 `mariadb_rpl_open` 后未正常返回。
没有认定异常的根因。离线读取器处理明文 v4 公共头、格式描述中的校验策略及 XID。
复制头文件清单与主头文件分开统计。10 个函数均有签名和调用证据，原生文件读取模式仍未通过。

## 连接模式下的服务端事件

[订单提交统计](../lib/bindings/mysql/examples/watch_commits.xl)通过已连接的客户端调用
`mariadb_rpl_open` 和 `mariadb_rpl_fetch`。每次读取都申请新事件，在仅取事件头的模式下，复制事件头与 XID 后调用
`mariadb_free_rpl_event`。只要复制或连接任一错误码非零，就不能把读取失败当成正常结束。

Windows 临时 MariaDB 10.11.18 使用行模式和 CRC32，写入两条订单并更新其中一条。
4 个新增程序均通过静态检查、JIT 与独立 AOT，覆盖正常结束、打开不存在的日志、提前关闭、事务、预处理语句和未读结果。
O1 和 O2 的模拟驱动另测初始化失败、选项设置前错误、协商失败、打开失败、两类读取错误、64 位 XID 和事件释放次数。
2.38.0 未验证原生文件模式、行数据提取、半同步确认或长时间追随写入。

## 行变更和所有权

[发货台账](../lib/bindings/mysql/examples/shipment_changes.xl)使用
`mariadb_rpl_extract_rows` 读取指定表的完整行镜像。驱动返回的链表属于行事件，
绑定复制所有字段后即释放该事件。表映射在同一语句的多个行事件之间复用，到语句结束或日志轮转时释放。

临时 MariaDB 使用[独立测试数据](../lib/bindings/mysql/test/binlog_rows.sql)。4 个程序分别检查精确表名、插入更新与删除、无法解码的表以及库存净变化。
O1 和 O2 原生测试还检查位宽、嵌入零字节、空值、缺列、不成对的更新、分配失败和释放次数。
Linux 已对 4 个 ELF 目标文件完成交叉编译，运行结果另计。支持的类型及限制见[按表读取行变更](../lib/bindings/mysql/README.md#按表读取行变更)。

## 动态列

[包裹标签](../lib/bindings/mysql/examples/parcel_labels.xl)打包货位和数量、关闭原对象、恢复字节串并更新数量。该过程可以离线运行。Windows 3.4.11 的 `mariadb_dyncol.h` 和运行库另行核对，20 项动态列导入均在客户端 DLL 的导出表中。计数独立于下文的主头文件清单。

| `mariadb_dyncol_` 后的函数名 | xlang 入口 | 已测行为 |
| --- | --- | --- |
| `create_many_named`、`create_many_num`、`update_many_named`、`update_many_num` | `replace`、`update` | 两类键、批量写入、删除、拒绝重复、失败保留旧值 |
| `get_named`、`get_num`、`exists_named`、`exists_num` | `get`、`has` | 存在、缺失、编号上下界和关闭前取得的副本 |
| `list_named`、`list_num`、`unpack`、`column_count`、`has_names`、`column_cmp_named` | `names`、`numbers`、`unpack`、`count`、`named`、`compareDynamicNames` | 长度优先排序、整数精度、时间分量、嵌套、编号转文本 |
| `val_str`、`val_long`、`val_double`、`json` | `convertTo`、`jsonBytes` | 截断状态、嵌入零字节、浮点值的引号、拒绝二进制列直接转 JSON |
| `check`、`free` | `checkStatus`、`close` | 零整数与后继列共享偏移的检查结果、重复关闭、分配失败和释放顺序 |

[原生测试](../lib/bindings/mysql/native/dynamic_test.c)可单独编译，使用同一组头文件、生成配置和 Connector/C 动态库。Windows 链接 `ws2_32`。两种优化级别下分别通过 15 个桥接层分配失败位置和 32 轮正常生命周期。该测试不注入 SDK 内部分配失败。定义 `XL_MYSQL_NO_DYNCOL` 可验证无动态列接口的构建。

Linux 3.4.9 的对照库没有动态列导出。Windows 禁用动态列后的模拟运行不计为 Linux 验收。客户端没有 `mariadb_dyncol_prepare_decimal` 导出。类型、排序规则、深度和容量限制见[使用说明](../lib/bindings/mysql/README.md#包裹标签和动态列)。

### 2.34.0 预处理语句和动态列

[联机测试](../lib/bindings/mysql/test/dynamic_sql.xl)在 Windows x64 的 Connector/C 3.4.11
和本机临时 MariaDB 10.11.18 上以 JIT 和独立程序分别通过。要求执行 MariaDB 分支。
服务器用 `COLUMN_CHECK`、`COLUMN_GET` 读取带内嵌零字节的客户端载荷，用
`COLUMN_ADD` 修改命名列，再用 `COLUMN_CREATE` 生成编号列。关闭连接后分别核对 41 和 -16。
另检查异步参数绑定、流式行、SQL NULL、零列和已关闭的源对象。
[离线测试](../lib/bindings/mysql/test/dynamic_cells.xl)核对空值、格式错误和对象独立性。
本轮不增加 SDK 导出数。Linux 3.4.9 仍需单独验证不支持动态列时的行为。

## 服务器诊断

| SDK 接口 | xlang 入口 | 已检查的行为 |
| --- | --- | --- |
| `mysql_dump_debug_info` | `Connection.dumpDebugInfo()` | 服务器接受、拒绝以及下一条命令 |
| `mysql_dump_debug_info_start`、`mysql_dump_debug_info_cont` | `AsyncConnection.dumpDebugInfo()` | 轮询完成后的错误码、忙碌连接、恢复 |
| `mysql_refresh` | `Connection.refresh(options)` | 单字节范围校验、未读结果保护、刷新状态 |
| `mysql_refresh_start`、`mysql_refresh_cont` | `AsyncConnection.refresh(options)` | 结果尚未取走时拒绝新命令、关闭后拒绝调用 |
| `mysql_reload` 宏 | 两种连接的 `reload()` | 转发 `REFRESH_GRANT` 并沿用忙碌连接保护，没有实际刷新授权表 |

[服务可用性范例](../lib/bindings/mysql/examples/service_report.xl)检查连接与统计信息。
默认执行不写诊断日志。[同步测试](../lib/bindings/mysql/test/maintenance.xl)和
[异步测试](../lib/bindings/mysql/test/async_maintenance.xl)默认只测本地拒绝路径。
显式选择 `--mysql-maintenance-only allow` 或 `deny` 后才会给一次性服务器
发送诊断命令和 `REFRESH_STATUS`。两种模式均在 Windows 的隔离实例上通过。
不根据命令返回值推断诊断日志内容。未操作复制状态或二进制日志。

## 主头文件与运行库

[接口检查工具](../tools/check_mysql_api.py)从 `mysql.h` 及其包含的 SDK 头文件取得
236 个不同的函数声明，检查 20 个直接调用签名、39 个桥接签名和 91 个常量，含 6 个客户端插件类型。Windows 另核对 10 个动态列常量。
原生代码中另有 176 个 SDK 函数引用，其中 4 个也有直接声明。以下按函数名去重。

| Windows 声明分组 | 数量 | 检查范围 |
| --- | ---: | --- |
| 有引用且 DLL 导出 | 192 | 直接调用或原生代码引用，含 2.31.0 的 6 个服务器诊断名称 |
| DLL 导出但尚无引用 | 9 | 见下表 |
| 头文件声明但 DLL 未导出 | 35 | 包含内部链表、网络缓冲和初始化辅助接口。需要逐项复核公开范围。 |

| 尚无引用的导出 | 数量 | 待验证事项 |
| --- | ---: | --- |
| `mysql_kill`、`mysql_shutdown` 及各自的 `_start` 和 `_cont` | 6 | 服务器版本、权限、断开和异步完成语义 |
| `mysql_debug`、`mysql_net_read_packet`、`mysql_server_end` | 3 | 构建选项、协议状态和进程级清理 |

运行库还有主头文件清单之外的导出，包含其他头文件声明与数据符号。
Windows 有 35 个，Linux 对照库有 15 个，两者的差集为
`mariadb_dyncol.h` 的 20 个 `mariadb_dyncol_*` 名称。两端均有复制事件相关的
10 个名称。其余 5 个名称涉及 I/O 回调、TLS 清理、字符集和预处理语句数据。
不能直接把这些名称加到函数总数中。动态列与复制接口分别列出，未并入主头文件分母。

## 复核方法

为 `check_mysql_api.py` 指定与实际客户端匹配的 `--sdk-root`、生成头目录
`-I`、`--compiler`、`--target`、`--library` 和 `--output`。
`runtime_symbols` 分别保留三个声明分组及额外导出。比较两个客户端时，
用工具内的 `exported_names` 解析 GNU objdump 对 DLL 的 `-p` 输出
和对 SO 的 `-T` 输出。按名称取差集，排除导入与非默认版本符号。
结合实际运行库的 SHA-256 复核，结果只适用于这两份二进制。

符号可见、代码引用和运行时行为是三种证据。清单没有验证每一种参数组合、
错误语义、回调重入或并发场景，不能据此给出完整功能覆盖百分比。
