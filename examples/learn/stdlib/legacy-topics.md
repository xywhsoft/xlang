# 标准库专题对照

[返回标准库路线](README.md)

左列路径从 Windows 发行目录的 `examples/stdlib/` 开始。按中列逐课学习，再按右列选择专题深入。Windows 和 Linux 都可以运行中列的课程。

| 原专题 | 逐课入口 | 专题中的深入内容 |
| --- | --- | --- |
| `core/stdlib_string.xl`、`core/stdlib_string_boundaries.xl` | [清理空白](01-text/01_trim.xl)、[比较字符数与字节数](01-text/02_utf8_length.xl)、[按分隔符拆分](01-text/03_split.xl)、[拆分行](01-text/06_split_lines.xl)、[拼接字段](01-text/07_join_fields.xl)、[格式化编号](01-text/08_format_ticket_number.xl)、[格式化百分比](01-text/09_format_percentage.xl) | 还可以练习[单侧裁剪](01-text/13_trim_one_end.xl)、[字符和字节](01-text/25_character_or_byte.xl)、[保留空字段](01-text/27_split_empty_fields.xl)和[逐列读取](01-text/33_iterate_columns.xl)。原版还示范先转换类型再拼接。 |
| `core/stdlib_ascii.xl`、`core/stdlib_print.xl` | [检查十六进制字符](01-text/10_check_ascii_hex_digit.xl)、[分次写入文本](01-text/11_print_values_and_text.xl) | 可先用[商品编号](01-text/41_validate_product_code.xl)练习字符分类。原版还列出容器的默认显示形式。 |
| `text/stdlib_regex.xl`、`text/stdlib_text_pattern.xl` | [找第一段数字](01-text/04_find_number.xl)、[命名捕获](01-text/05_named_capture.xl) | 可先练习[位置换算](05-bytes/08_convert_offsets.xl)、[定位无效字节](05-bytes/09_find_utf8_error.xl)和[分块校验](05-bytes/12_validate_chunks.xl)，再练习[多条规则](01-text/64_first_matching_rule.xl)和[错误定位](01-text/66_locate_invalid_rule.xl)。路径占位符从[匹配单段](01-text/67_match_one_segment.xl)开始。旧正则文件中的部分调用形式来自早期接口。 |
| `text/stdlib_json.xl` | [读取字段](02-json/01_read_field.xl)、[写数组](02-json/02_write_array.xl)、[校验](02-json/03_validate_json.xl)、[汇总 JSON 数据文件](12-inventory/README.md) | 继续练习[显示选项](02-json/17_pretty_print.xl)、[保存文件](02-json/19_json_file.xl)和[按事件读取](02-json/23_visit_strings.xl)。 |
| `text/stdlib_structured_lines.xl` | [读多条记录](02-json/04_parse_json_lines.xl)、[写多条记录](02-json/05_write_json_lines.xl)、[校验](02-json/06_validate_json_lines.xl)、[汇总工单文件](16-jsonl-report/README.md) | 对照[XLON Lines](18-xlon/13_read_typed_rows.xl)与[按行保存类型数据](18-xlon/15_file_of_records.xl)。 |
| `text/stdlib_structured_sinks.xl` | [分块写 JSON](02-json/07_write_to_sink.xl)、[解释 XLON 标记值](18-xlon/02_decode_tagged_value.xl) | 试试[按段转义](02-json/29_quote_to_buffer.xl)、[分块输出 JSON Lines](02-json/30_encode_record_chunks.xl)和[收集 XLON Lines](18-xlon/24_collect_rows.xl)。 |
| `text/stdlib_xlon.xl` | [读取稀疏下标](18-xlon/01_read_sparse_list.xl) | 还可练习[逐项写入](18-xlon/16_write_shelves.xl)、[访问事件](18-xlon/22_visit_index.xl)和[保存文件](18-xlon/12_save_typed_data.xl)。 |
| `io/stdlib_path_file.xl`、`io/stdlib_fs_paths_text.xl`、`io/stdlib_fs_tree_temp.xl` | [提取文件名](03-files/01_path_parts.xl)、[解析两种路径风格](03-files/18_parse_two_styles.xl)、[计算相对路径](03-files/21_relative_route.xl)、[解析实际目录](03-files/29_resolve_existing_directory.xl)、[临时文件读写](03-files/02_temporary_text.xl) | 还可以练习[复制后修改原稿](03-files/37_copy_then_edit.xl)、[替换已备好的文件](03-files/40_publish_file.xl)和[自动识别编码](03-files/42_text_bom.xl)。 |
| `io/stdlib_io.xl`、`io/stdlib_io_native.xl` | [定长读取](03-files/03_read_exact.xl)、[逐行读取](03-files/04_read_lines.xl)、[按上限复制](03-files/05_copy_up_to.xl) | 在[读取流](03-files/79_read_through_stream.xl)和[写入流](03-files/80_write_through_stream.xl)中观察关闭顺序。再对照[精确复制](03-files/94_copy_exact.xl)与[标准流](03-files/99_separate_diagnostics.xl)。 |
| `io/stdlib_fs_async.xl` | [等待文件读取](03-files/06_read_file_async.xl) | 对照[异步发布](03-files/104_publish_async.xl)和[指定偏移更新](03-files/106_async_write_at.xl)。 |
| `io/stdlib_file_async.xl` | [从指定位置异步读取](03-files/09_read_file_at_offset.xl)、[等待文件读取](03-files/06_read_file_async.xl) | 继续[调整文件长度](03-files/107_async_size.xl)并观察[关闭时的未完成读取](03-files/108_pending_read.xl)。 |
| `io/stdlib_fs_async_extended.xl` | [把打开的文件交给异步句柄](03-files/10_transfer_file_to_async_handle.xl) | 复习[输入快照](03-files/102_byte_snapshot.xl)、[目录统计](03-files/111_async_tree_size.xl)和[异步清理](03-files/113_async_cleanup.xl)。 |
| `io/stdlib_fs_advanced.xl` | [原子替换文本](03-files/08_replace_text_atomically.xl)、[相对于目录打开文件](03-files/13_open_file_relative_to_root.xl) | 继续阅读[文件信息](03-files/README.md#文件信息)、[目录快照](03-files/54_saved_entries.xl)与[平台差异](03-files/README.md#链接和平台差异)。 |
| `io/stdlib_fs_walk.xl` | [遍历时跳过子目录](03-files/12_skip_directory_during_walk.xl) | 从[目录快照](03-files/54_saved_entries.xl)到[访问顺序](03-files/60_visit_events.xl)、[提前结束](03-files/61_stop_at_first_file.xl)和[错误回调](03-files/62_walk_error.xl)。 |
| `io/stdlib_vfs.xl` | [挂载内存资源](03-files/07_mount_memory.xl) | 按顺序试试[挂载磁盘目录](03-files/129_mount_directory.xl)、[优先级](03-files/130_resource_priority.xl)、[资源包](03-files/132_open_pack.xl)和[接管文件](03-files/134_take_pack.xl)。 |
| `io/stdlib_fs_file.xl` | [定位并读取挂载文件](03-files/11_seek_in_mounted_file.xl) | 原版还演示文件元数据和目录项快照。 |
| `io/stdlib_console.xl` | [分别写入标准输出和标准错误](20-console/01_choose_output_stream.xl)、[给状态行设置样式](20-console/02_apply_named_style.xl) | 原版还探测终端尺寸，并在可交互终端中演示短会话。 |
| `io/stdlib_console_codes.xl` | [用命名常量设置样式](20-console/02_apply_named_style.xl)、[用命名常量控制遍历](03-files/12_skip_directory_during_walk.xl) | 原版核对终端按键、事件、文件标志与遍历返回码。 |
| `time/stdlib_time.xl`、`time/stdlib_time_calendar.xl` | [格式化](04-time/01_format_date.xl)、[解析](04-time/02_parse_time.xl)、[按日历加天数](04-time/03_add_days.xl)、[月份边界](04-time/22_month_boundaries.xl)、[ISO 周](04-time/25_week_number.xl) | 比较区间端点、固定偏移和运行地时区。 |
| `time/stdlib_time_core.xl` | [Unix 毫秒](04-time/04_unix_milliseconds.xl)、[固定偏移](04-time/05_fixed_offset.xl)、[单调截止点](04-time/06_monotonic_deadline.xl)、[纪元前一毫秒](04-time/28_before_epoch.xl)、[容差比较](04-time/21_compare_small_delays.xl) | 从时间差扩展到[协议时间的精度](04-time/README.md#在协议里交换日期)。 |
| `io/stdlib_buffer.xl`、`text/stdlib_codec.xl` | [读取内嵌零的字节数](05-bytes/01_embedded_zero.xl)、[Base64 编码](05-bytes/02_base64.xl)、[追加数据](05-bytes/03_append_buffer.xl)、[取出字节值](05-bytes/04_snapshot_bytes.xl) | 继续练习[十六进制](05-bytes/15_hex_pair.xl)、[Base64 填充](05-bytes/17_base64_padding.xl)和[表单编码](05-bytes/20_form_plus.xl)。 |
| `text/stdlib_encoding.xl` | [验证 UTF-8](05-bytes/05_validate_utf8_bytes.xl)、[观察 UTF-16 小端序](05-bytes/06_round_trip_utf16le.xl) | 可继续比较[大端序](05-bytes/22_utf16_big_endian.xl)、[UTF-32](05-bytes/23_utf32_orders.xl)、[编码检测](05-bytes/29_detect_encoding.xl)和[直接转码](05-bytes/31_transcode.xl)。 |
| `core/stdlib_dict.xl` | [删除字典键](17-collections/01_remove_dictionary_key.xl) | 对照[从混合记录删除字段](17-collections/07_remove_from_dynamic_dict.xl)和有类型的字典。 |
| `core/stdlib_crt_algorithms.xl` | [用比较器排序](17-collections/02_sort_array_with_comparator.xl)、[二分查找](17-collections/03_search_sorted_array.xl) | 可以先练习[按长度提取排序键](17-collections/09_sort_by_length.xl)。 |
| `core/stdlib_special_collections.xl` | [撤销栈](17-collections/04_pop_undo_stack.xl)、[有序映射](17-collections/05_read_ordered_map_keys.xl)、[队列状态](17-collections/06_check_queue_pop_status.xl) | 原版还比较单生产者、多生产者和可阻塞队列。 |
| `core/stdlib_math.xl` | [平方根](06-math/01_square_root.xl)、[取整](06-math/04_floor_and_truncate.xl)、[中点舍入](06-math/05_round_halves.xl)、[限制范围](06-math/06_clamp_range.xl)、[绝对容差](06-math/07_absolute_tolerance.xl)、[相对容差](06-math/08_relative_tolerance.xl)、[弧度](06-math/09_angle_in_radians.xl)、[直线距离](06-math/10_distance_from_offsets.xl)、[过滤非有限读数](06-math/11_filter_non_finite.xl)、[距离核对程序](06-math/15_check_measured_distance.xl) | 比较[组合数翻倍](06-math/28_bit_patterns.xl)、[自然对数](06-math/30_continuous_growth.xl)、[反三角函数](06-math/34_recover_angle.xl)和[圆周常量](06-math/32_turns_and_degrees.xl)。 |
| `core/stdlib_crt_math.xl` | [整数商和余数](06-math/02_divide_into_groups.xl)、[系数和指数](06-math/12_split_float_into_parts.xl) | 进阶练习包括[浮点分类](06-math/44_tiny_values.xl)、[相邻浮点数](06-math/43_adjacent_values.xl)、[双曲函数](06-math/46_hyperbolic_inverse.xl)和[乘加](06-math/36_linear_conversion.xl)。 |
| `core/stdlib_crt_numeric.xl` | [按类型范围解析](06-math/03_parse_bounded_integer.xl)、[检查距离参数](06-math/15_check_measured_distance.xl) | 比较[进制](06-math/51_choose_base.xl)、[整数位宽](06-math/README.md#按取值范围选整数)、[无效输入](06-math/50_check_quantity.xl)和[非有限读数](06-math/59_special_readings.xl)。 |
| `core/stdlib_random.xl`、`core/stdlib_random_extended.xl` | [复现随机序列](06-math/13_replay_random_sequence.xl)、[比较随机区间](06-math/14_compare_random_ranges.xl) | 先练习[填充缓冲区](06-math/76_random_bytes.xl)、[重放洗牌](06-math/73_repeat_shuffle.xl)和[独立序列](06-math/74_random_streams.xl)。原版还介绍加密随机源。 |
| `core/stdlib_future.xl` | [转换成功结果](15-concurrent/09_map_future_result.xl)、[等待任务组](15-concurrent/10_join_task_group.xl) | 用 Future 的 `catch` 恢复错误，用 `finally` 执行清理。 |
| `process/stdlib_environment.xl`、`process/stdlib_process_run.xl` | [环境变量](07-process/01_environment.xl)、[子进程输出](07-process/02_capture_output.xl)、[退出码](07-process/03_check_exit_code.xl) | 区分缺失与空值、保留精确输出字节。 |
| `core/stdlib_crt_env.xl` | [区分空环境变量和缺失值](07-process/04_distinguish_empty_environment.xl) | 再试[默认值与 Unicode](07-process/13_env_default.xl)。 |
| `process/stdlib_os.xl` | [运行 shell 命令](07-process/02_capture_output.xl)、[读取退出状态](07-process/03_check_exit_code.xl) | 继续练习[当前目录](07-process/14_current_directory.xl)、[运行命令](07-process/22_os_shortcuts.xl)和[单独传递文件名](07-process/26_filename_argument.xl)。 |
| `process/stdlib_process.xl` | [给子进程传入字节](07-process/05_pass_bytes_to_child.xl)、[查找管道失败阶段](07-process/07_find_failed_pipeline_stage.xl) | 可先学[限时等待](07-process/29_start_and_wait.xl)，再练习[独立读写流](07-process/README.md#读写子进程的流)和[文件重定向](07-process/README.md#文件重定向)。 |
| `process/stdlib_process_pipeline.xl` | [连接两个管道阶段](07-process/06_connect_pipeline_stages.xl)、[读取每个阶段的退出码](07-process/07_find_failed_pipeline_stage.xl) | 继续检查[清空后保留的结果](07-process/39_saved_pipeline.xl)和[各阶段错误输出](07-process/41_pipeline_errors.xl)。 |
| `process/stdlib_process_support.xl` | [验证无效启动目标](07-process/08_reject_invalid_open_target.xl) | 再练习[查询伪终端能力](07-process/44_check_terminal.xl)。 |
| `process/stdlib_signal_core.xl` | [查询信号支持与名称](07-process/09_read_signal_name.xl) | 原版还演示忽略信号后恢复处理方式。 |
| `process/stdlib_signal.xl` | [分派一次性信号回调](07-process/10_dispatch_one_signal_callback.xl) | 原版还把信号转交到通道与任务组。 |
| `crypto/stdlib_crypto.xl` | [SHA-256 摘要](08-crypto/01_sha256.xl) | 分块摘要、消息认证与加解密。 |
| `core/stdlib_hash.xl` | [散列文本键](08-crypto/02_hash_lookup_key.xl) | 原版还比较 32／64 位结果与不同种子。 |
| `core/stdlib_hash_buffer.xl` | [散列缓冲区前缀](08-crypto/03_hash_buffer_prefix.xl) | 原版还对照种子和超出缓冲区的长度参数。 |
| `core/stdlib_siphash.xl` | [分段计算 SipHash](08-crypto/04_stream_keyed_hash.xl) | 原版还核对空输入的固定结果及 Buffer 接口。 |
| `core/stdlib_api_contracts.xl` | [分段更新 CRC-32](08-crypto/05_update_crc_in_chunks.xl)、[读取 HTTP 请求头](10-http/01_parse_request.xl)、[共享计数的原子操作](15-concurrent/06_add_atomic_counter.xl) | 原版集中核对声明和常量。短课从其中的实际用途入手。 |
| `core/stdlib_xid.xl`、`core/stdlib_id_net.xl` | [文本和字节形式的 Xid](19-identifiers/01_round_trip_xid.xl)、[检查数字地址和端口](09-network/01_numeric_endpoint.xl) | 还可以练习[批量生成并还原编号](19-identifiers/08_batch_ids.xl)。原版还涉及本机网络信息和传输选项。 |
| `net/stdlib_net_tcp_udp.xl` | [本机 TCP](09-network/02_loopback_tcp.xl)、[本机 UDP](09-network/03_loopback_udp.xl) | 读到指定长度、确认发送端地址与异步网络用法。 |
| `net/stdlib_net_fast_path.xl` | [异步解析数字地址](09-network/04_resolve_numeric_endpoint_async.xl)、[等待网络引擎退出](09-network/05_wait_for_net_engine_shutdown.xl) | 原版还观察数字地址解析的统计值。 |
| `net/stdlib_net_interfaces.xl` | [按接口标志找到回环](09-network/06_find_loopback_interface.xl) | 原版核对接口标志，支持 IPv4 或 IPv6 的名称与索引往返。 |
| `net/stdlib_tls_session.xl` | [取出 ClientHello](21-tls/02_take_client_hello.xl) | 原版还检查初始角色、对端证书数与释放状态。 |
| `net/stdlib_tls_session_pair.xl` | [内存中交换 TLS 记录](21-tls/03_exchange_tls_records_in_memory.xl) | 原版使用带中间 CA 的证书链，并保留明文中的内嵌零字节。 |
| `net/stdlib_tls_stream.xl` | [验证证书名称](21-tls/01_verify_certificate_name.xl)、[回环 TLS 传输](21-tls/04_exchange_over_verified_loopback.xl) | 原版额外演示异步收发两个方向的消息。 |
| `io/stdlib_template.xl` | [填入字段](13-templates/01_render_value.xl)、[重复记录](13-templates/02_repeat_rows.xl)、[转义 HTML 正文](13-templates/03_escape_html_text.xl) | 继续练习[条件与重复](13-templates/README.md#条件与重复)、[定位问题](13-templates/README.md#定位问题)和[读取文件](13-templates/README.md#从文件读取)。 |
| `io/stdlib_log.xl`、`io/stdlib_logging.xl`、`io/stdlib_log_formats.xl` | [筛选控制台日志](14-logging/01_filter_by_level.xl)、[结构化日志记录](14-logging/02_json_record.xl) | 继续练习[自定义接收函数](14-logging/README.md#自定义接收函数)和[默认日志器](14-logging/README.md#默认日志器)。再试[按大小滚动](14-logging/30_rotate_by_size.xl)和[后台队列](14-logging/README.md#后台队列)。 |
| `http/parse.xl`、`http/tcp.xl` | [解析请求](10-http/01_parse_request.xl)、[读取定长正文](10-http/02_read_fixed_body.xl)、[读取分块正文](10-http/03_read_chunked_body.xl)、[回环交换](10-http/04_loopback_exchange.xl) | 二进制正文、尾部字段、管线化与协议交接。 |
| `websocket/protocol.xl`、`websocket/loopback.xl` | [帧头](11-websocket/01_frame_header.xl)、[升级应答](11-websocket/02_validate_upgrade.xl)、[掩码](11-websocket/03_mask_payload.xl)、[关闭码](11-websocket/04_close_value.xl)、[回环消息](11-websocket/05_loopback_echo.xl) | 在二进制消息和关闭原因中保留内嵌零字节。 |
