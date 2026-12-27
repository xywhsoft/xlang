# 标准库

[返回学习入口](../README.md)

## 文本

第一遍按[清理输入](01-text/01_trim.xl) → [拆成字段](01-text/03_split.xl) → [重新拼接](01-text/07_join_fields.xl)练习。

[文本完整路线](01-text/README.md)还包括 UTF-8 字符与字节、ASCII 分类、格式化、迭代器和网页转义。需要从商品编号取值时，从[正则表达式](01-text/README.md#正则表达式)开始。提取路径片段可以单独练习[路径匹配](01-text/README.md#路径匹配)。

## JSON

先[读取饮料名](02-json/01_read_field.xl)，再[检查订单字段](02-json/12_validate_order.xl)和[合计明细](02-json/14_sum_items.xl)。多笔订单可以[每行保存一条](02-json/22_write_record_file.xl)。

[JSON 和 JSON Lines 完整路线](02-json/README.md)包含配置选项、分步写入、事件回调和综合练习。

## XLON

用同一笔订单比较[字符与字符串](18-xlon/04_char_or_string.xl)、[字节串](18-xlon/05_bytes_round_trip.xl)和[定点金额](18-xlon/06_price_round_trip.xl)的保存形式。

[XLON 和 XLON Lines 完整路线](18-xlon/README.md)还包括稀疏列表、集合、文件和自定义标记。

## 路径和文件

先[提取文件名](03-files/01_path_parts.xl)，再[写入并读回文本](03-files/02_temporary_text.xl)，最后[逐行读取](03-files/04_read_lines.xl)。

[路径和文件完整路线](03-files/README.md)还包括目录与文件信息、复制、移动、原子替换、异步读取和虚拟文件。

## 终端输出

先练习[分段输出](20-console/03_write_parts.xl)和[读取一行](20-console/05_read_line.xl)，再比较[空行与输入结束](20-console/07_blank_or_eof.xl)。

[终端输入与输出完整路线](20-console/README.md)还包括错误流、管道输入、逐字符读取、颜色与会话。

## 日期和时间

从[日期与时间的分步练习](04-time/README.md)学习日历字段、文本输入、加减与区间。初次阅读可以先走下面的短路线。

- [用格式串显示日期](04-time/01_format_date.xl)
- [将时间文本解析为 time](04-time/02_parse_time.xl)
- [先判断日期能否解析](04-time/14_try_date.xl)
- [在日历日期上加天数](04-time/03_add_days.xl)
- [区分月末当天与下月起点](04-time/22_month_boundaries.xl)
- [区分 Unix 毫秒和秒内毫秒](04-time/04_unix_milliseconds.xl)
- [用固定偏移构造并显示同一时刻](04-time/05_fixed_offset.xl)
- [用单调时钟等待毫秒截止点](04-time/06_monotonic_deadline.xl)

## 字节和编码

先用[十六进制](05-bytes/15_hex_pair.xl)查看字节，再[写出 UTF-8](05-bytes/14_utf8_bytes.xl)，练习[定位错误](05-bytes/09_find_utf8_error.xl)和[逐步拼接数据](05-bytes/03_append_buffer.xl)。

[字节和编码完整路线](05-bytes/README.md)还包括 Base64、表单编码、Unicode、字节序、文件头、转码与[压缩和解压](05-bytes/README.md#压缩和解压)。

## 集合操作

先完成[数组、字典和集合](../language/README.md#容器)的基础练习。排序部分还会用到[把函数当作参数](../language/03-functions/09_function_value.xl)。

### 删除、排序与查找

- [删除字典键并检查结果](17-collections/01_remove_dictionary_key.xl)
- [从混合类型的字典里删除一个字段](17-collections/07_remove_from_dynamic_dict.xl)
- [先用两个数读懂比较器](17-collections/08_compare_two_values.xl)
- [用比较器给整数数组排序](17-collections/02_sort_array_with_comparator.xl)
- [先提取长度，再按长度排序](17-collections/09_sort_by_length.xl)
- [在有序数组中二分查找](17-collections/03_search_sorted_array.xl)
- [在重复的排序结果中找第一个位置](17-collections/10_first_duplicate.xl)

### 动态订单字段

已经知道名字时，用 `get` 读取或用 `take` 取走。观察取走前后的 `has` 结果。需要处理所有字段时，先看一个条目的结构。

- [写入一件商品并按字段名读回](17-collections/21_one_field.xl)
- [修改同一个数量字段而不增加字段数](17-collections/22_overwrite_field.xl)
- [检查可选备注并尝试两次删除](17-collections/23_missing_field.xl)
- [比较查看和取走同一张优惠券](17-collections/24_take_field.xl)
- [分别读取字段名、值和成对的条目](17-collections/25_field_views.xl)

试着给一份订单补齐默认值，再把顾客的修改合并进去。第 27、28 课的区别是遇到相同字段时保留哪一边。最后把订单交给按字段名读取动态值的代码。

- [复制一份订单并单独修改草稿](17-collections/26_edit_draft.xl)
- [合并默认字段时保留已选的数量](17-collections/27_fill_defaults.xl)
- [合并修订时只覆盖同名字段](17-collections/28_apply_update.xl)
- [将字段集合交给接收动态值的代码](17-collections/30_dynamic_record.xl)
- [为一批字段预留空间并在处理后清空](17-collections/29_field_capacity.xl)

第 30 课传给构造器的是 `toValue()` 的返回值。普通字典字面量可以从[混合记录的删除练习](17-collections/07_remove_from_dynamic_dict.xl)开始。

### 撤销栈

先按后入先出的顺序撤销两步操作，再考虑容量有限、没有记录和需要保留副本的情况。

- [按后入先出的顺序撤销操作](17-collections/04_pop_undo_stack.xl)
- [观察栈装满后再压入的结果](17-collections/11_fill_fixed_stack.xl)
- [区分查看栈顶和取走栈顶](17-collections/12_peek_before_pop.xl)
- [在撤销前检查有没有可用操作](17-collections/13_try_undo.xl)
- [复制撤销历史后单独清空副本](17-collections/14_clone_history.xl)

### 有序映射

从一个商品的数量开始，再按键的顺序检查首尾、查找门槛和合并调货单。

- [对照读取和取走有序映射中的一项](17-collections/15_set_and_take.xl)
- [依次读取有序映射的键](17-collections/05_read_ordered_map_keys.xl)
- [按键读取有序映射的首尾](17-collections/16_first_and_last.xl)
- [找到第一个达到或超过门槛的键](17-collections/17_bounds.xl)
- [合并时选择是否覆盖旧值](17-collections/18_choose_merge_policy.xl)

### 任务队列

先检查取出状态，再让两项任务按先后顺序出队。最后观察停止接收和全部读完的区别。

- [区分队列取出成功与空队列](17-collections/06_check_queue_pop_status.xl)
- [比较排队和撤销的取出顺序](17-collections/19_first_in_first_out.xl)
- [关闭写入后取完剩余任务并重置队列](17-collections/20_drain_and_reopen.xl)

## 数值计算

从[装箱分组](06-math/02_divide_into_groups.xl)和[向上取整](06-math/18_finish_packing.xl)开始，再练习[比较误差](06-math/07_absolute_tolerance.xl)，最后写一个[核对测量距离的程序](06-math/15_check_measured_distance.xl)。

[数值计算完整路线](06-math/README.md)还包括[解析数字](06-math/README.md#从文本得到数字)、[定点金额](06-math/README.md#定点金额)、角度、指数、随机数和浮点边界。

## 环境与进程

先[读取参数](07-process/11_read_args.xl)和[环境变量](07-process/01_environment.xl)，再[运行第一条命令](07-process/16_echo_text.xl)，最后[检查退出码](07-process/03_check_exit_code.xl)。

[环境与进程完整路线](07-process/README.md)还包括工作目录、标准输入与输出、取消、管道和信号。

## 运行环境、内存统计和对象池

[运行环境、内存诊断和对象池](24-runtime-foundations/README.md)从平台、进程 ABI 和在线逻辑处理器数开始，再练习采样内存统计和管理对象组持有的引用。

## 并发

先在一个线程里[尝试发送两条订单](15-concurrent/16_channel_capacity.xl)，再[读完已关闭通道中的值](15-concurrent/19_drain_closed_channel.xl)和[汇总数量](15-concurrent/23_drain_total.xl)。按[并发章节的学习顺序](15-concurrent/README.md)继续练习等待、取消、回调和工作线程。

### 线程和共享状态

- [等待工作线程并读取返回值](15-concurrent/03_wait_for_thread.xl)
- [用事件通知线程继续](15-concurrent/04_signal_thread.xl)
- [用互斥锁更新一组共享字段](15-concurrent/05_lock_shared_totals.xl)
- [让两个线程原子地累加同一个计数](15-concurrent/06_add_atomic_counter.xl)
- [获取并归还信号量的许可](15-concurrent/07_borrow_semaphore_slot.xl)
- [让每个线程保存自己的值](15-concurrent/08_read_thread_local.xl)

### 任务与结果

- [转换 Future 的成功结果](15-concurrent/09_map_future_result.xl)
- [启动并等待一组任务](15-concurrent/10_join_task_group.xl)
- [从有界工作池读取多个结果](15-concurrent/11_collect_pool_results.xl)
- [用 Promise 交付一次结果](15-concurrent/12_resolve_promise_once.xl)

### 通道与取消

- [通过有容量的通道发送并取回一个值](15-concurrent/01_channel_value.xl)
- [区分通道接收超时与已关闭](15-concurrent/02_channel_timeout.xl)
- [取消正在等待的通道接收](15-concurrent/13_cancel_channel_wait.xl)
- [把取消请求传给子取消源](15-concurrent/14_propagate_cancellation.xl)

### 综合练习

[用工作线程汇总任务](15-concurrent/15_sum_with_worker.xl)。主线程逐个发送数值，再关闭输入通道，工作线程取完队列中的值后经第二个通道送回总数。改动输入列表即可核对汇总，等待和发送均有时限。

## 散列、校验和摘要

按[学习顺序](08-crypto/README.md)从订单键、字节前缀和分块输入走到[核对小文件的内容摘要](08-crypto/20_digest_file.xl)。

- [观察文本键的散列值](08-crypto/02_hash_lookup_key.xl)
- [散列包含零字节的缓冲区前缀](08-crypto/03_hash_buffer_prefix.xl)
- [分段更新 CRC-32 校验值](08-crypto/05_update_crc_in_chunks.xl)
- [把 SHA-256 摘要显示成十六进制](08-crypto/01_sha256.xl)
- [分段计算带密钥的 SipHash](08-crypto/04_stream_keyed_hash.xl)

## 标识符

先[生成一段文本](19-identifiers/02_compact_text.xl)，再[观察 Xid 值](19-identifiers/03_xid_value.xl)，对照[文本和字节两种表示](19-identifiers/01_round_trip_xid.xl)。

接收外部输入时，先决定如何处理零值与格式错误。

- [识别格式有效的零值](19-identifiers/04_parse_known_text.xl)
- [先验证一段待解析的标识符文本](19-identifiers/05_check_input.xl)
- [读取格式错误的偏移量](19-identifiers/06_locate_bad_text.xl)
- [处理长度不足的二进制标识符](19-identifiers/09_invalid_id_bytes.xl)
- [用比较结果辨别相同标识符和先后顺序](19-identifiers/07_compare_ids.xl)
- [为一批记录生成标识符](19-identifiers/08_batch_ids.xl)

## 网络地址

先在内存中[读取地址和端口](09-network/07_numeric_ip.xl)，再学习[地址列表](09-network/README.md#地址列表)、[网络引擎](09-network/05_wait_for_net_engine_shutdown.xl)和[本机 TCP 与 UDP 收发](09-network/README.md#本机收发)。[查看完整路线](09-network/README.md)

## TLS

先验证证书名称，再在内存中观察握手记录，最后使用本机 TCP 运行完整的 TLS 连接。[TLS 运行说明和证书约定](21-tls/README.md)

## HTTP

从[请求方法](10-http/06_http_method.xl)和[请求目标](10-http/09_request_target.xl)开始，[读一条请求](10-http/01_parse_request.xl)，再了解[字段](10-http/13_add_fields.xl)和[定长正文](10-http/02_read_fixed_body.xl)。

[HTTP 完整路线](10-http/README.md)包含字段操作、内容编码和本机消息交换。

## WebSocket

- [构造并读回 WebSocket 帧头](11-websocket/01_frame_header.xl)
- [验证 HTTP 到 WebSocket 的升级应答](11-websocket/02_validate_upgrade.xl)
- [用同一个掩码恢复载荷](11-websocket/03_mask_payload.xl)
- [构造并读取关闭码和原因](11-websocket/04_close_value.xl)
- [在回环连接上升级并交换消息](11-websocket/05_loopback_echo.xl)

回环课组合了[本机 HTTP 交换](10-http/04_loopback_exchange.xl)和[并发通道](15-concurrent/01_channel_value.xl)。客户端回调在消息结束时将完整结果放入通道，主流程取出结果后完成关闭。首次运行需要编译这些模块，本地验收中耗时数十秒。

## 模板

先[填入字段](13-templates/01_render_value.xl)，再[选择状态](13-templates/06_choose_status.xl)，最后[按条件打印多条记录](13-templates/07_filter_rows.xl)。

[文本模板完整路线](13-templates/README.md)还包括 HTML 转义、错误定位、文件加载和自定义函数。

## 项目模板

[项目模板与生成计划](26-project-templates/README.md)从表单校验走到可选文件、源码转义和运行生成结果。

## 日志

从[一条库存警告](14-logging/03_read_record.xl)开始，为它[添加字段](14-logging/05_add_fields.xl)，再试试[按级别输出](14-logging/01_filter_by_level.xl)。

[日志完整路线](14-logging/README.md)还包括记录来源、写入结果、自定义接收函数、[日志文件](14-logging/README.md#日志文件)和[后台队列](14-logging/README.md#后台队列)。

## 嵌入脚本

[在运行中执行 xlang 和 C](23-embedding/README.md)。从运行一段源码、转交参数和读取错误，走到设置 C 宏、挂载内存源码和构建独立程序。

[源码包、预编译包和独立部署](25-compiled-packages/README.md)。先导入源码包，再把编译后的包注册到脚本上下文，最后部署宿主和外部脚本。

## 综合练习

- [从 JSON 数据文件汇总库存](12-inventory/README.md)
- [汇总 JSON Lines 工单并输出占比](16-jsonl-report/README.md)
- [从命令行、CSV 和日志走到文件备份、模板和持久化](22-applications/README.md)

从 Windows 旧范例过来的读者，可按[标准库专题对照](legacy-topics.md)和[原版综合应用对照](legacy-apps.md)找到逐课入口和原有深入材料。
