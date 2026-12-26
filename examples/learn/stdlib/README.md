# 标准库

[返回学习入口](../README.md)

## 文本

初次学习可以沿着 [清理](01-text/01_trim.xl) → [拆分](01-text/03_split.xl) → [拼接](01-text/07_join_fields.xl) 走一遍，再根据遇到的问题回到各组练习。下面链接按学习顺序排列。

### 清理和比较

先分清输入是空的、全是空白，还是只有两端需要清理。比较商品代码时，决定大小写是否重要。

- [去掉输入两端的空白](01-text/01_trim.xl)
- [区分空串和只含空白的输入](01-text/12_empty_or_blank.xl)
- [只清理标签的一端](01-text/13_trim_one_end.xl)
- [统一商品代码中英文字母的大小写](01-text/14_ascii_case.xl)
- [判断相等和排列先后](01-text/15_compare_codes.xl)

### 查找与替换

只需知道有没有时，用布尔结果。需要位置或数量时，再选用查找或计数函数。

- [检查文件名的开头、结尾和中间文字](01-text/16_check_filename.xl)
- [定位第一次和最后一次出现的字符](01-text/17_find_positions.xl)
- [计算互不重叠的子串个数](01-text/18_count_matches.xl)
- [查找并剔除一组分隔符](01-text/19_filter_characters.xl)
- [替换或删除整段文字](01-text/20_replace_words.xl)

### 字符和字节

先观察一个汉字占多少字节，再试着取出、插入或删除它。这里的字符指 Unicode 标量，组合文字或表情可能包含多个标量。

- [区分字符数与 UTF-8 字节数](01-text/02_utf8_length.xl)
- [从两端取出编号和单位](01-text/21_extract_parts.xl)
- [按起点和数量截取中间一段](01-text/22_slice_label.xl)
- [按位置插入和删除文字](01-text/23_edit_at_position.xl)
- [按字符反转字符串](01-text/24_reverse_text.xl)
- [读取同一位置上的字符和字节](01-text/25_character_or_byte.xl)
- [将字符串展开成字符和字节](01-text/26_chars_and_bytes.xl)

### ASCII 字符分类

从一位字符开始，再用循环验证整个商品编号。全角数字和汉字都在 ASCII 范围之外。

- [区分 ASCII 字母、数字和其他字符](01-text/37_letter_or_digit.xl)
- [检查 ASCII 十六进制字符](01-text/10_check_ascii_hex_digit.xl)
- [判断和转换单个字母的大小写](01-text/38_change_letter_case.xl)
- [区分水平空白与换行](01-text/39_horizontal_space.xl)
- [比较控制字符、空格与标点](01-text/40_visible_characters.xl)
- [用循环找出商品编号中的非法字符](01-text/41_validate_product_code.xl)

### 拆分、拼接和显示

用逗号分列时，缺少的备注也要保留位置。按空白读单词时，多个连续空格可以一起跳过。

- [按分隔符拆分文本](01-text/03_split.xl)
- [在拆分记录时保留缺失字段](01-text/27_split_empty_fields.xl)
- [拆分混用两种行尾的文本](01-text/06_split_lines.xl)
- [在字段之间插入分隔符](01-text/07_join_fields.xl)
- [用空白分隔单词](01-text/28_fields.xl)
- [分次输出一行文本](01-text/11_print_values_and_text.xl)
- [给列补齐宽度并画分隔线](01-text/29_pad_columns.xl)
- [给工单编号补前导零](01-text/08_format_ticket_number.xl)
- [把比例显示为百分比](01-text/09_format_percentage.xl)
- [用同一个函数格式化三种数字](01-text/30_format_by_type.xl)

### 逐项读取

先对照上面几课的数组结果，再试着只取第一项。最后一课会用到[可空值和默认值](../language/04-data/02_nullable_default.xl)。

- [逐个取出带空列的字段](01-text/33_iterate_columns.xl)
- [逐行读取并观察空行](01-text/34_iterate_lines.xl)
- [逐个读取单词](01-text/35_iterate_words.xl)
- [取出第一个单词后关闭迭代器](01-text/36_stop_reading.xl)

### 模式和相似度

按文件名的形状查找时可用通配符。要容许拼写差异，可以比较编辑距离。需要提取指定部分时，再练正则表达式。

- [用通配符匹配文件名](01-text/31_wildcard_filename.xl)
- [用编辑距离和相似度检查拼写](01-text/32_spelling_distance.xl)
- [用正则找出第一段数字](01-text/04_find_number.xl)
- [用命名捕获提取订单号](01-text/05_named_capture.xl)

## JSON

先用单个 JSON 文档读写字段、数组和校验语法，再用 JSON Lines 按行保存记录。

- [解析 JSON 并读取字段](02-json/01_read_field.xl)
- [把数组转成 JSON 文本](02-json/02_write_array.xl)
- [验证 JSON 文本是否合法](02-json/03_validate_json.xl)
- [解析由多条记录组成的 JSON Lines](02-json/04_parse_json_lines.xl)
- [写出 JSON Lines 并观察字段内的换行转义](02-json/05_write_json_lines.xl)
- [检查 JSON Lines 是否有语法错误](02-json/06_validate_json_lines.xl)
- [把 JSON 字节分块交给输出流](02-json/07_write_to_sink.xl)

## XLON

用短输入观察 XLON 怎么表示稀疏下标，再决定如何解释带标记的值。

- [读取 XLON 中的稀疏下标](18-xlon/01_read_sparse_list.xl)
- [用回调解释 XLON 标记值](18-xlon/02_decode_tagged_value.xl)

## 路径和文件

### 文件名与目录

先把路径当作一段文字。下面的课程不要求磁盘上真的有这些目录或文件。

- [从路径文本提取文件名](03-files/01_path_parts.xl)
- [拆出不带扩展名的主名和扩展名](03-files/14_name_parts.xl)
- [改扩展名或替换整个文件名](03-files/15_change_suffix.xl)
- [按当前系统的分隔符拼接路径](03-files/16_join_and_split.xl)
- [区分路径分隔符和路径列表分隔符](03-files/17_two_separators.xl)

### 路径的写法和位置

输入来自其他系统时，先指定路径风格，再讨论怎样整理、拼接和计算相对位置。

- [在同一个程序里解析两种风格的路径](03-files/18_parse_two_styles.xl)
- [去掉重复分隔符和多余的目录段](03-files/19_clean_path.xl)
- [从目录和文件名数组构造路径](03-files/20_build_from_parts.xl)
- [从一个指定目录计算到另一个文件的相对路径](03-files/21_relative_route.xl)
- [逐段读出路径](03-files/22_iterate_parts.xl)
- [区分可以整理的相对路径和归档条目名](03-files/23_local_or_entry.xl)

### 本机目录和临时资源

先区分工作目录与可执行文件所在目录，再练习生成文件名和创建临时目录。最后一课会临时改变当前进程的工作目录，可在掌握错误处理后选读。

- [把相对路径转为绝对路径再转回来](03-files/24_working_directory.xl)
- [区分根目录和从根目录出发的路径](03-files/25_root_or_rooted.xl)
- [找到当前进程的可执行文件和程序目录](03-files/26_locate_executable.xl)
- [查询用户目录和临时目录](03-files/27_home_and_temp.xl)
- [给临时文件名保留前缀和扩展名](03-files/28_random_candidate.xl)
- [解析一个真实存在的临时目录](03-files/29_resolve_existing_directory.xl)
- [临时切换工作目录并在退出时恢复](03-files/30_restore_working_directory.xl)

### 文件读写

从完整文本开始，逐步处理流、异步句柄、目录遍历和虚拟文件。

- [写入并读取临时文本文件](03-files/02_temporary_text.xl)
- [原子替换文件中的文本](03-files/08_replace_text_atomically.xl)
- [从 Reader 读取指定数量的字节](03-files/03_read_exact.xl)
- [逐行读取并去掉行尾](03-files/04_read_lines.xl)
- [按上限复制并查看实际字节数](03-files/05_copy_up_to.xl)
- [等待异步文件读取](03-files/06_read_file_async.xl)
- [从指定字节偏移异步读文件](03-files/09_read_file_at_offset.xl)
- [把打开的文件交给异步句柄](03-files/10_transfer_file_to_async_handle.xl)
- [相对于指定目录打开文件](03-files/13_open_file_relative_to_root.xl)
- [遍历文件时跳过一个子目录](03-files/12_skip_directory_during_walk.xl)
- [从虚拟路径读取挂载的内存资源](03-files/07_mount_memory.xl)
- [定位并读取挂载的文件](03-files/11_seek_in_mounted_file.xl)

## 终端输出

- [分别写入标准输出与标准错误](20-console/01_choose_output_stream.xl)
- [在支持的终端中用命名常量设置样式](20-console/02_apply_named_style.xl)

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

从原始字节开始，再验证 UTF-8 和观察 UTF-16 的字节序。

- [读取包含零字节的数据长度](05-bytes/01_embedded_zero.xl)
- [将原始字节编码为 Base64](05-bytes/02_base64.xl)
- [把两段字节追加到同一个 Buffer](05-bytes/03_append_buffer.xl)
- [取出字节值后继续修改 Buffer](05-bytes/04_snapshot_bytes.xl)

### 读懂 UTF-8 的位置和错误

先用 [字符与字节](01-text/25_character_or_byte.xl) 复习两种位置单位。验证只回答输入是否完整时，可以用 `encoding.isUtf8`。需要知道错在哪个字节时，改用 `unicode.validate`。

- [判断数字能否表示 Unicode 标量](05-bytes/07_scalar_value.xl)
- [在字符索引和字节偏移之间换算](05-bytes/08_convert_offsets.xl)
- [验证完整和截断的 UTF-8](05-bytes/05_validate_utf8_bytes.xl)
- [定位不完整序列的起始字节](05-bytes/09_find_utf8_error.xl)
- [选择拒绝或替换无效字节](05-bytes/10_decode_utf8.xl)
- [修复被字节上限截断的文字](05-bytes/11_repair_prefix.xl)
- [分块验证跨越边界的汉字](05-bytes/12_validate_chunks.xl)
- [结束截断输入并重新验证下一条记录](05-bytes/13_reset_validator.xl)

### 其他编码

- [观察 UTF-16 小端编码并还原文本](05-bytes/06_round_trip_utf16le.xl)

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

### 整数与取整

- [一次求出整组数和剩余量](06-math/02_divide_into_groups.xl)
- [按 8 位无符号整数的范围解析文本](06-math/03_parse_bounded_integer.xl)
- [比较向下取整与朝零截断](06-math/04_floor_and_truncate.xl)
- [观察正负中点的舍入规则](06-math/05_round_halves.xl)
- [把设置值限制在有效范围内](06-math/06_clamp_range.xl)

### 容差与几何

- [在零附近比较绝对误差](06-math/07_absolute_tolerance.xl)
- [按测量值的大小比较相对误差](06-math/08_relative_tolerance.xl)
- [计算非负数的平方根](06-math/01_square_root.xl)
- [把角度换成弧度后计算投影](06-math/09_angle_in_radians.xl)
- [根据两个垂直位移求直线距离](06-math/10_distance_from_offsets.xl)
- [过滤无穷大和 NaN](06-math/11_filter_non_finite.xl)
- [把浮点数拆成系数和二的指数](06-math/12_split_float_into_parts.xl)

### 可复现的随机数

- [用同一种子复现随机数序列](06-math/13_replay_random_sequence.xl)
- [对照半开和闭区间的右端点](06-math/14_compare_random_ranges.xl)

### 综合练习

[核对测量距离](06-math/15_check_measured_distance.xl)接受东向位移、北向位移和参考距离三个参数。用 `-- 3 4 5.02` 运行，将看到 `distance=5.00` 和 `within tolerance=true`。程序用未舍入的距离比较 0.05 的绝对容差，超限以状态 1 退出，参数无效或距离溢出以状态 2 退出。

## 环境与进程

- [在当前进程读写环境变量](07-process/01_environment.xl)
- [区分环境变量为空和不存在](07-process/04_distinguish_empty_environment.xl)
- [运行子进程并读取标准输出](07-process/02_capture_output.xl)
- [读取子进程的退出码和成功状态](07-process/03_check_exit_code.xl)
- [把输入字节传给子进程](07-process/05_pass_bytes_to_child.xl)
- [连接进程管道的两个阶段](07-process/06_connect_pipeline_stages.xl)
- [找出进程管道中失败的阶段](07-process/07_find_failed_pipeline_stage.xl)
- [捕捉无效启动目标导致的参数错误](07-process/08_reject_invalid_open_target.xl)
- [查询信号支持与名称](07-process/09_read_signal_name.xl)
- [显式分派一次性信号回调](07-process/10_dispatch_one_signal_callback.xl)

## 运行环境、内存统计和对象池

[运行环境、内存诊断和对象池](24-runtime-foundations/README.md)从平台、进程 ABI 和在线逻辑处理器数开始，再练习采样内存统计和管理对象组持有的引用。

## 并发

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

- [观察文本键的散列值](08-crypto/02_hash_lookup_key.xl)
- [散列包含零字节的缓冲区前缀](08-crypto/03_hash_buffer_prefix.xl)
- [分段更新 CRC-32 校验值](08-crypto/05_update_crc_in_chunks.xl)
- [把 SHA-256 摘要显示成十六进制](08-crypto/01_sha256.xl)
- [分段计算带密钥的 SipHash](08-crypto/04_stream_keyed_hash.xl)

## 标识符

- [用文本和字节表示同一个 Xid](19-identifiers/01_round_trip_xid.xl)

## 网络地址

- [检查数字地址和端口](09-network/01_numeric_endpoint.xl)
- [异步解析数字地址并读取端口](09-network/04_resolve_numeric_endpoint_async.xl)
- [按接口标志找到本机回环](09-network/06_find_loopback_interface.xl)
- [等待网络引擎的后台线程退出](09-network/05_wait_for_net_engine_shutdown.xl)
- [只通过本机 TCP 发送和读取字节](09-network/02_loopback_tcp.xl)
- [通过回环地址收发一个 UDP 数据报](09-network/03_loopback_udp.xl)

## TLS

先验证证书名称，再在内存中观察握手记录，最后使用本机 TCP 运行完整的 TLS 连接。[TLS 运行说明和证书约定](21-tls/README.md)

## HTTP

- [从 HTTP 请求头读取方法和目标](10-http/01_parse_request.xl)
- [按 Content-Length 读取 HTTP 消息正文](10-http/02_read_fixed_body.xl)
- [按块读取 HTTP 响应正文](10-http/03_read_chunked_body.xl)
- [在本机 TCP 连接上完成一次 HTTP 请求和响应](10-http/04_loopback_exchange.xl)

## WebSocket

- [构造并读回 WebSocket 帧头](11-websocket/01_frame_header.xl)
- [验证 HTTP 到 WebSocket 的升级应答](11-websocket/02_validate_upgrade.xl)
- [用同一个掩码恢复载荷](11-websocket/03_mask_payload.xl)
- [构造并读取关闭码和原因](11-websocket/04_close_value.xl)
- [在回环连接上升级并交换消息](11-websocket/05_loopback_echo.xl)

回环课组合了[本机 HTTP 交换](10-http/04_loopback_exchange.xl)和[并发通道](15-concurrent/01_channel_value.xl)。客户端回调在消息结束时将完整结果放入通道，主流程取出结果后完成关闭。首次运行需要编译这些模块，本地验收中耗时数十秒。

## 模板

- [把一个数据字段填入模板](13-templates/01_render_value.xl)
- [在模板里重复输出多条记录](13-templates/02_repeat_rows.xl)
- [在 HTML 段落中转义标题](13-templates/03_escape_html_text.xl)

## 项目模板

[项目模板与生成计划](26-project-templates/README.md)从表单校验走到可选文件、源码转义和运行生成结果。

## 日志

- [按最低级别筛选控制台日志](14-logging/01_filter_by_level.xl)
- [把一条带字段的日志转成 JSON](14-logging/02_json_record.xl)

## 嵌入脚本

[在运行中执行 xlang 和 C](23-embedding/README.md)。从运行一段源码、转交参数和读取错误，走到设置 C 宏、挂载内存源码和构建独立程序。

[源码包、预编译包和独立部署](25-compiled-packages/README.md)。先导入源码包，再把编译后的包注册到脚本上下文，最后部署宿主和外部脚本。

## 综合练习

- [从 JSON 数据文件汇总库存](12-inventory/README.md)
- [汇总 JSON Lines 工单并输出占比](16-jsonl-report/README.md)
- [从命令行、CSV 和日志走到文件备份、模板和持久化](22-applications/README.md)

从 Windows 旧范例过来的读者，可按[标准库专题对照](legacy-topics.md)和[原版综合应用对照](legacy-apps.md)找到逐课入口和原有深入材料。
