# MySQL 2.32.0 客户端接口核对

本轮将 Windows x64 的 MariaDB Connector/C 3.4.11 头文件与同版 DLL 对照。
Linux 一栏只比较 2.30.0 Linux 候选包内 Connector/C 3.4.9 的 ELF 导出名称。
这次比对没有运行 Linux 2.32.0，也没有把 Windows 的头文件检查结果算到 Linux。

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

Linux 3.4.9 的对照库没有动态列导出。Windows 禁用动态列后的模拟运行不计为 Linux 验收。尚未验证数据库服务器的动态列 SQL 函数互操作。客户端没有 `mariadb_dyncol_prepare_decimal` 导出。类型、排序规则、深度和容量限制见[使用说明](../lib/bindings/mysql/README.md#包裹标签和动态列)。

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
236 个不同的函数声明，检查 20 个直接调用签名、12 个桥接签名和 76 个常量。Windows 另核对 10 个动态列常量。
原生代码中另有 171 个 SDK 函数引用，其中 4 个也有直接声明。以下按函数名去重。

| Windows 声明分组 | 数量 | 检查范围 |
| --- | ---: | --- |
| 有引用且 DLL 导出 | 187 | 直接调用或原生代码引用，含 2.31.0 的 6 个服务器诊断名称 |
| DLL 导出但尚无引用 | 14 | 见下表 |
| 头文件声明但 DLL 未导出 | 35 | 包含内部链表、网络缓冲和初始化辅助接口。需要逐项复核公开范围。 |

| 尚无引用的导出 | 数量 | 待验证事项 |
| --- | ---: | --- |
| `mysql_client_find_plugin`、`mysql_client_register_plugin`、`mysql_load_plugin`、`mysql_load_plugin_v` | 4 | 插件参数、生命周期、支持的平台与构建选项 |
| `mysql_kill`、`mysql_shutdown` 及各自的 `_start` 和 `_cont` | 6 | 服务器版本、权限、断开和异步完成语义 |
| `mysql_debug`、`mysql_net_read_packet`、`mysql_server_end`、`mysql_set_local_infile_default` | 4 | 构建选项、协议状态、进程级清理和回调恢复 |

运行库还有主头文件清单之外的导出，包含其他头文件声明与数据符号。
Windows 有 35 个，Linux 对照库有 15 个，两者的差集为
`mariadb_dyncol.h` 的 20 个 `mariadb_dyncol_*` 名称。两端均有复制事件相关的
10 个名称。其余 5 个名称涉及 I/O 回调、TLS 清理、字符集和预处理语句数据。
不能直接把这些名称加到函数总数中。动态列单列在上表，复制事件仍待接入及验证。

## 复核方法

为 `check_mysql_api.py` 指定与实际客户端匹配的 `--sdk-root`、生成头目录
`-I`、`--compiler`、`--target`、`--library` 和 `--output`。
`runtime_symbols` 分别保留三个声明分组及额外导出。比较两个客户端时，
用工具内的 `exported_names` 解析 GNU objdump 对 DLL 的 `-p` 输出
和对 SO 的 `-T` 输出。按名称取差集，排除导入与非默认版本符号。
结合实际运行库的 SHA-256 复核，结果只适用于这两份二进制。

符号可见、代码引用和运行时行为是三种证据。清单没有验证每一种参数组合、
错误语义、回调重入或并发场景，不能据此给出完整功能覆盖百分比。
