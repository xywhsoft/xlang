# 扩展库专题对照

[返回扩展库路线](README.md)

左列是 Windows 发行目录下 `examples/extlibs/` 中的原版运行入口。逐课练习从中列开始，右列给出可以继续查阅的内容。

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `database/mongodb.xl` | [发出 ping 并检查应答](mongodb/01_ping.xl)、[关闭连接后读取回包](mongodb/03_read_a_command_reply_after_closing_the_client.xl) | 原版连接指定的本机实例，在 `admin` 数据库发出 `ping`。 |
| `database/mysql.xl` | [执行 SELECT 并读取一列](mysql/01_select_value.xl)、[关闭连接后读取结果](mysql/04_keep_mysql_rows_after_closing_the_connection.xl) | 原版对本机 MySQL 执行固定查询，关闭连接后读取返回字节。 |
| `database/postgresql.xl` | [绑定可空参数](postgresql/02_bind_nullable_values.xl)、[关闭连接后读取快照](postgresql/06_keep_query_results_after_closing_postgresql.xl) | 原版向本机 PostgreSQL 单独绑定含单引号的字符串，关闭连接后验证列名和结果。 |
| `net/rabbitmq.xl` | [逐字节核对二进制正文](rabbitmq/03_keep_a_zero_byte_in_a_message.xl)、[用交付标签确认](rabbitmq/02_publish_and_ack.xl) | 原版将含零字节正文的发布、读取和确认放在同一个程序里。 |
| `graphics/color_basic.xl` | [构造 RGBA](color/05_build_rgba_from_four_bytes.xl)、[从 HSV 还原 RGB](color/07_read_hsv_and_round_trip_an_rgb_color.xl)、[比较文字对比度](color/12_check_the_contrast_threshold_before_rounding.xl) | 原版汇总颜色规范化、命名色、混合和前景选择。 |
| `system/cli.xl` | [处理短选项附带值](cli/04_read_a_value_attached_to_a_short_option.xl)、[保留分隔符后的参数](cli/07_keep_dashed_arguments_after_the_option_separator.xl)、[比较脚本和宿主的参数入口](cli/README.md#脚本与宿主参数) | 原版按同一声明解析多组参数，附带终端样式和宿主查询。 |
| `system/serial.xl` | [核对文本写入字节数](serial/04_count_the_utf8_bytes_written_to_the_port.xl)、[读取队列剩余内容](serial/05_read_part_of_the_queue_then_read_the_rest.xl)、[短写后重试未写部分](serial/07_retry_the_remainder_after_a_short_write.xl)、[清空并收发下一条消息](serial/09_flush_unread_bytes_before_a_new_message.xl) | 原版用内存回环核对端口属性、文本和二进制、队列满与刷新。 |
| `data_format/ansi.xl` | [对照调色板和 RGB](ansi/04_compare_palette_and_rgb_controls.xl)、[按列对齐宽字符标签](ansi/06_align_a_styled_wide_label.xl)、[提取纯文本](ansi/01_strip_style.xl) | 先在内存中[检查光标序列](ansi/15_relative_cursor.xl)并[分离标题和日志](ansi/19_window_title.xl)，再阅读原版的组合用法。 |
| `data_format/chardet_basic.xl` | [比较字符串和缓冲区](chardet/03_compare_string_and_buffer_detection.xl)、[从 BOM 识别字节序](chardet/04_read_utf16_byte_order_from_a_bom.xl)、[校验截断 UTF-8](chardet/08_detect_a_truncated_utf8_character.xl) | 原版还对照空输入、只有 BOM 的输入和混有非法字节的输入。 |
| `data_format/vcard.xl` | [读取显示名](vcard/01_read_name.xl)、[生成并读回多个邮箱](vcard/04_build_and_read_two_email_fields.xl) | 原版核对整份 vCard 3.0 的 CRLF 输出，并支持指定保存路径。 |
| `data_format/yaml.xl` | [读取序列](yaml/02_read_sequence.xl)、[保留引号值中的井号](yaml/06_keep_a_hash_inside_a_quoted_scalar.xl)、[输出并读回文档](yaml/04_emit_and_read.xl) | 原版同时演示序列、引号值、缺失路径和输出后的重新解析。 |
| `data_format/json_patch.xl` | [查找嵌套字段](json-patch/01_nested_pointer.xl)、[数组追加](json-patch/06_append_an_item_to_a_json_array.xl)、[合并删除](json-patch/12_remove_a_field_with_a_merge_patch.xl) | 原版组合多步补丁，打印修改结果，再核对输入文档。 |
| `data_format/csv.xl` | [读取跨行字段](csv/04_read_a_quoted_field_across_lines.xl)、[按表头写字典行](csv/05_write_dictionary_columns_in_header_order.xl) | 原版写出含中文、引号和换行的记录后按列名读回。 |
| `data_format/csv_basic.xl` | [按表头写入](csv/05_write_dictionary_columns_in_header_order.xl)、[保留含制表符的字段](csv/06_quote_a_tab_inside_a_tsv_field.xl)、[处理未闭合引号](csv/08_handle_an_unterminated_csv_field.xl) | 原版在一份程序中比较逐行处理、整表写出和语法错误。 |
| `data_format/csv_files.xl` | [放弃写入](csv/09_leave_an_existing_csv_file_intact_when_abandoning_a_writer.xl)、[提交并读回](csv/10_commit_a_csv_file_before_reading_it_back.xl) | 对照原版的[按列求和](csv/16_total_column.xl)和[按表头读回文件](csv/22_write_dictionary_file.xl)。 |
| `data_format/toml.xl` | [读取日期](toml/03_read_a_toml_local_date.xl)、[读取时差](toml/07_read_an_offset_date_time_in_minutes.xl)、[从文件读回日期时间](toml/12_save_a_toml_file_and_load_its_date_time.xl) | 先[在内存中往返四类日期时间](toml/22_datetime_round_trip.xl)，再运行能指定保存路径的原版。 |
| `ui/ratatui.xl` | [限制进度范围](ratatui/01_compute_a_bounded_progress_percentage.xl)、[显示总数未知](ratatui/02_label_progress_when_total_is_unknown.xl) | 原版还查询控件、样式和边框名称。 |
| `ui/imgui.xl` | [生成文字帧](imgui/01_build_a_frame_with_text.xl)、[把鼠标输入交给按钮](imgui/05_click_a_button_across_input_frames.xl) | 2.0 原版在同一窗口提交文字和按钮，再核对绘制顶点。 |
| `ui/sciter.xl` | [运行整数表达式](sciter/01_open_a_window_and_run_an_integer_expression.xl)、[读取页面里的数字](sciter/03_read_an_integer_from_the_page.xl) | 2.0 原版在 Sciter JS 引擎中加载 HTML，然后求值并核对整数结果。 |
| `ui/webview.xl` | [确认本地页面已就绪](webview/01_report_that_a_local_page_is_ready.xl)、[读出位置参数](webview/02_read_positional_json_arguments.xl) | 2.0 原版显示本地页，用页面消息通知宿主结束窗口事件循环。 |
| `graphics/glad.xl` | [创建上下文](glad/01_open_an_opengl_core_context.xl)、[清屏并读回像素](glad/02_clear_and_read_one_pixel.xl)、[交换缓冲](glad/06_present_three_bounded_frames.xl) | 2.0 原版建立隐藏窗口，在交换缓冲前核对实际绿色像素。 |
| `system/clipboard.xl` | [查询标准格式名](clipboard/01_label_known_clipboard_formats.xl) | 原版会改写系统剪贴板并尝试恢复快照，宜在专用测试会话运行。 |
| `ui/uia.xl` | [组合条件](uia/02_find_control_using_two_conditions.xl)、[读取复选框状态](uia/03_compare_checkbox_states_before_and_after_toggle.xl) | 原版还创建进程、订阅焦点与属性事件。 |
| `ui/uia_quick.xl` | [写入并读回测试输入框](uia/01_read_an_edit_value_after_setting_it.xl) | 原版从输入框句柄读取文本并打印包版本。 |
| `ui/ui_auto.xl` | [按窗口定位](ui-auto/01_read_text_by_window_scoped_locator.xl)、[对照两个同类控件](ui-auto/02_distinguish_identical_controls_in_two_windows.xl)、[检查 JSON 定位器](ui-auto/03_compare_matching_and_missing_json_locators.xl) | 原版还使用生成的控件类路径，并在同一个测试窗口中按下按钮。 |
| `net/xmail.xl` | [构造邮件并读回头和正文](xmail/02_compose_and_read_a_message.xl)、[读回附件](xmail/04_round_trip_a_binary_attachment.xl)、[本机邮件会话](xmail/README.md#本机邮件会话) | 原版构造一封文本邮件，然后检查主题和 MIME 部分数量。 |
| `database/clickhouse.xl` | [跨过 Varint 单字节边界](clickhouse/01_cross_varint_byte_boundary.xl)、[按方向解释包编号](clickhouse/02_distinguish_directional_packet_ids.xl) | 原版还查询数据类型和表引擎的名称。 |
| `database/influxdb.xl` | [构造带类型的字段](influxdb/01_build_line_with_typed_fields.xl)、[转义名称和标签值](influxdb/02_escape_measurement_and_tag.xl) | 原版还查询默认 HTTP 端口。 |
| `database/tdengine.xl` | [构造超级表及子表](tdengine/01_build_a_tagged_table.xl)、[构造相邻时间窗口](tdengine/02_build_half_open_time_range.xl) | 原版还构造插入和按时间间隔聚合的语句。 |
| `database/neo4j.xl` | [读出主机和端口](neo4j/01_read_host_and_port.xl)、[辨认记录与结果消息](neo4j/02_label_bolt_result_messages.xl) | 原版还查询值类型和事务状态名称。 |
| `database/minio.xl` | [检查存储桶名称](minio/01_check_bucket_names.xl)、[拼出对象地址](minio/02_compose_an_object_address.xl) | 原版还查询请求方法、存储类别和访问控制名称。 |
| `net/ldap.xl` | [检查条目标识](ldap/01_check_simple_distinguished_names.xl)、[比较搜索范围](ldap/02_compare_search_scopes.xl) | 原版还查询操作和结果代码的名称。 |
| `net/snmp.xl` | [往返对象标识符](snmp/01_round_trip_an_oid.xl)、[编码带前导零的正整数](snmp/02_keep_positive_ber_integer.xl) | 原版还查询 PDU 类型、BER 标记和已知对象名称。 |
| `system/git.xl` | [计算 SHA-1 blob ID](git/01_compute_sha1_blob_id.xl)、[区分演示指纹](git/02_compare_demonstration_hash.xl) | 原版还查询对象类型和合并策略名称。原版的 `hashObject` 输出来自包内的演示算法。 |
| `data_format/treesitter.xl` | [计算括号深度](treesitter/01_count_bracket_nesting.xl)、[观察引号和括号](treesitter/02_observe_quoted_bracket_counting.xl) | 原版还查询语言和节点类型名称。 |
| `net/terraform_state.xl` | [读取状态文件](terraform_state/README.md) | 原版将状态写成内联 JSON，再同时读取头字段、地址、属性和输出。 |
| `data_format/netrc.xl` | [选择配置项](netrc/01_choose_machine_or_default.xl)、[保存再加载](netrc/02_save_a_demo_file.xl)、[定位错误](netrc/03_locate_invalid_directive.xl) | 原版还读取宏文本和诊断列号，并可显式指定另存路径。 |
| `system/com.xl` | [调用字典方法](com/01_write_and_read_a_dictionary.xl)、[设置比较模式](com/02_choose_dictionary_comparison.xl) | 原版使用包内测试对象演示可选参数、命名参数和输出参数。 |
| `net/docker.xl` | [读取容器端口](docker/01_read_container_side_port.xl) | 原版还查询容器状态和网络模式名称。 |
| `net/kubernetes.xl` | [统一 CPU 单位](kubernetes/01_sum_cpu_in_millicores.xl)、[读取阶段与条件](kubernetes/02_read_phase_and_readiness.xl) | 原版还查询资源类型名称。 |
| `system/sharedmem.xl` | [按名读取映射](sharedmem/01_read_named_mapping.xl)、[保留读取快照](sharedmem/02_keep_read_snapshot.xl)、[父子进程交接数据](sharedmem/03_read_and_write_across_processes.xl) | 原版依次使用文本、整数、二进制缓冲区三种访问方式。 |
| `net/nanomsg.xl` | [请求与应答的类型和正文](nanomsg/01_read_request_and_reply_fields.xl)、[构造两种地址](nanomsg/02_compare_transport_addresses.xl) | 原版还构造发布消息并取出正文。 |
| `net/zeromq.xl` | [读取短帧字节数](zeromq/01_read_short_frame_size.xl)、[拆分两帧](zeromq/02_split_two_short_frames.xl) | 原版还查询套接字名称与通信模式。 |
| `net/enet.xl` | [查看头字段](enet/01_read_header_words.xl)、[区分发送命令](enet/02_compare_send_commands.xl) | 原版还构造连接、断开和 PING 命令。 |
| `net/nsq.xl` | [验证主题和订阅通道](nsq/01_validate_topic_and_channel.xl)、[检查标识符](nsq/02_check_message_identifier.xl) | 原版还查询命令名、帧类型和协议标记。 |
| `net/mdns.xl` | [读取服务名标签](mdns/01_round_trip_service_labels.xl)、[核对查询长度](mdns/02_estimate_ptr_question_size.xl) | 原版还列出组播地址、端口和服务名校验结果。 |
| `net/upnp.xl` | [查看搜索目标](upnp/01_read_ssdp_search_target.xl)、[读取设备位置](upnp/02_read_simulated_discovery_reply.xl) | 原版还查询 SSDP 地址、端口与网关设备类型。 |
| `database/redis.xl` | [编码 PING](redis/01_encode_ping.xl)、[区分空正文和空值](redis/03_distinguish_empty_and_null_bulk.xl) | 原版还解码数组、检查部分应答和读取带零字节的值。 |
| `database/redis_live.xl` | [通过回环收发二进制](redis/04_echo_binary_bytes_on_loopback.xl) | 原版用 `tools/run_redis_live_example.py` 启动专用 Redis，再练习读写与删除键。 |
| `system/gpio.xl` | [导出与释放](gpio/01_export_and_release_a_simulated_pin.xl)、[翻转并读回](gpio/02_toggle_an_output_and_read_back.xl)、[比较上下拉](gpio/03_compare_input_pull_settings.xl) | 原版在同一个控制器中依次使用输出和输入引脚。 |
| `system/libusb.xl` | [枚举真实设备](libusb/01_enumerate_visible_usb_devices.xl)、[读描述符字段](libusb/02_read_ids_class_and_bus_location.xl) | 2.0 原版使用宿主设备清单，检查厂商标识的范围。 |
| `net/pcap.xl` | [判断时间精度](pcap/01_identify_the_pcap_timestamp_format.xl)、[读以太网地址](pcap/02_read_mac_addresses_and_ethertype.xl)、[读 IPv4 首部](pcap/03_read_ipv4_addresses_and_protocol.xl)、[读 TCP 端口和标志](pcap/04_read_tcp_ports_and_flags.xl) | 原版还从数字查询链路层类型、协议名和端口名。 |
| `net/ftp.xl` | [区分开始和完成](ftp/01_distinguish_start_and_completion_replies.xl)、[读 PASV 应答](ftp/02_decode_a_passive_address_and_port.xl)、[判断登录步骤](ftp/03_check_whether_the_login_step_completed.xl) | 原版还查看 RETR、STOR 和若干回复的说明。 |
| `net/rtmp.xl` | [区分消息类型](rtmp/01_read_control_audio_and_video_message_types.xl)、[选择编解码器表](rtmp/02_choose_the_codec_table_by_media_kind.xl)、[读事件字段](rtmp/03_read_a_user_control_event_field.xl) | 原版还查看 AMF 命令名称。 |
| `net/socks.xl` | [读协商方法](socks/01_encode_offered_methods_and_read_the_choice.xl)、[比较地址格式](socks/02_compare_domain_and_ipv4_connect_frames.xl)、[核对回复状态](socks/03_check_reply_status_before_using_bound_address.xl)、[交换固定报文](socks/04_exchange_fixed_frames_on_loopback.xl) | 原版的握手伪代码对应本机对端课。 |
| `net/xssh.xl` | [读写 SSH 字符串](xssh/01_write_and_read_a_length_prefixed_string.xl)、[保留读取游标](xssh/02_keep_reader_position_on_incomplete_input.xl)、[解析标识行](xssh/03_distinguish_partial_and_complete_identification.xl)、[选择共同算法](xssh/04_select_the_first_common_algorithm.xl) | 原版还演示 SHA-256 指纹的显示形式。 |
| `ai_ml/tokenizers.xl` | [比较三种文本计数](tokenizers/01_compare_text_counts.xl) | 原版还查询归一化器和特殊 token 的名称。 |
| `ai_ml/sentencepiece.xl` | [用短文本查看空格边界](sentencepiece/01_mark_piece_boundaries.xl) | 原版还查询模型类型名称。 |
| `ai_ml/embeddings.xl` | [归一化向量](embeddings/01_normalize_vector.xl)、[读取包内模型表](embeddings/02_read_model_input_limits.xl) | 将原版的模型查询和向量计算分开练习。 |
| `ai_ml/faiss.xl` | [比较距离和方向](faiss/01_compare_distance_and_direction.xl)、[扫描小规模候选集](faiss/02_find_nearest_in_small_collection.xl) | 原版还查询索引类型和度量名称。 |
| `database/vectordb.xl` | [比较召回估算](vectordb/01_compare_search_budgets.xl) | 原版还查询引擎、索引和距离度量名称。 |
| `ai_ml/libsvm.xl` | [核函数得分](libsvm/01_compare_rbf_scores.xl)、[计算合页损失](libsvm/02_measure_hinge_loss.xl) | 原版还用 `linearKernel` 计算线性核。 |
| `ai_ml/ggml.xl` | [逐项计算 ReLU](ggml/01_apply_relu_to_scores.xl) | 原版还查询类型、算子和后端名称。 |
| `ai_ml/ncnn.xl` | [跟随卷积与池化的宽度](ncnn/01_follow_image_width.xl) | 原版还查询层名称，可换核宽和步长核对。 |
| `ai_ml/mnn.xl` | [估算卷积的运算量](mnn/01_estimate_convolution_operations.xl) | 原版还查询后端、精度和执行类型名称。 |
| `ai_ml/openvino.xl` | [比较张量字节数](openvino/01_compare_tensor_byte_counts.xl) | 原版还查询设备和数据布局名称。 |
| `ai_ml/onnxruntime.xl` | [查看接口](onnxruntime/01_read_model_signature.xl)、[运行小模型](onnxruntime/02_run_echo_model.xl)、[修正形状后重试](onnxruntime/03_recover_from_wrong_shape.xl) | 原版还列举会话、运行选项和输入输出绑定 API。 |
| `system/clip.xl` | [比较嵌入维数](clip/01_compare_embedding_sizes_in_the_catalog.xl)、[比较向量方向](clip/02_compare_integer_vector_directions.xl)、[查看预处理步骤](clip/03_read_preprocessing_step_names.xl) | 原版快速查看目录中第一种模型的属性。 |
| `ai_ml/llama.xl` | [用温度缩放分数](llama/01_scale_two_logits_with_temperature.xl)、[求 Top-p 前缀](llama/02_find_the_last_index_in_a_top_p_prefix.xl)、[由平均损失计算困惑度](llama/03_turn_average_loss_into_perplexity.xl) | 原版还查询模型类型、量化与采样器的名称。 |
| `ai_ml/whisper.xl` | [格式化跨分钟片段](whisper/01_format_a_segment_crossing_a_minute.xl)、[读取语言与任务选项](whisper/02_label_language_and_task_options.xl) | 原版还按编号查询模型名。 |
| `ai_ml/dinov3.xl` | [读通道均值](dinov3/01_read_channel_means_from_a_probe_model.xl)、[保存嵌入结果](dinov3/02_read_embedding_json_after_releasing_output.xl)、[纠正输入名](dinov3/03_recover_from_a_wrong_input_name.xl) | 原版用缺失资源演示错误输出与释放行为。 |
| `ai_ml/rapidocr.xl` | [识别文字](rapidocr/01_recognize_two_printed_fields.xl)、[读取文字与位置](rapidocr/02_inspect_recognized_items_and_positions.xl)、[区分空白与失败](rapidocr/03_distinguish_blank_image_from_read_failure.xl)、[复用引擎](rapidocr/04_reuse_loaded_engine_for_a_second_image.xl) | 原版还检查缺失配置、选项与引擎的释放行为。 |
| `ai_ml/xfeat.xl` | [处理模型路径错误](xfeat/01_handle_a_missing_model.xl)、[核对平移定位](xfeat/02_locate_nine_points_with_known_translation.xl)、[复用查询特征](xfeat/03_reuse_one_prepared_query.xl) | 原版还列出空引擎与空查询的调用结果。 |
| `ai_ml/xbot.xl` | [读尺寸与坐标](xbot/01_read_dimensions_and_pixel_coordinates.xl)、[换算相对位置](xbot/02_project_a_ratio_into_a_rectangle.xl)、[区分成功消息和错误](xbot/03_choose_the_message_for_an_operation_result.xl)、[保留结构化结果](xbot/04_attach_structured_measurements_to_a_result.xl) | 原版集中检查基础数据类型和包内版本字段。 |
| `ai_ml/op.xl` | [读新上下文](op/01_read_an_unbound_context_state.xl)、[拆分显示尺寸](op/02_read_a_display_extent_as_dimensions.xl)、[核对随机整数区间](op/03_sample_an_inclusive_integer_interval.xl)、[处理反向区间](op/04_handle_a_reversed_random_interval.xl) | 原版打印 Windows 返回的具体显示尺寸。 |
| `ai_ml/op_interactive.xl` | [窗口绑定、图像匹配与窗口消息](op/README.md) | 原版的显式启动参数允许桌面操作。逐课路线在自建窗口上拆解坐标、颜色、截图和输入；原版交付验收验证默认启动守卫。 |
| `ai_ml/op_memory.xl` | [按字节读取本进程样本](op/17_read_a_known_utf8_range_in_this_process.xl)、[在已知范围内查找前缀](op/18_search_for_a_prefix_in_the_owned_sample.xl) | 链接随包 C 辅助源码，两份辅助源码分别提供 `xlang` 与 `xlang-op`。教学课用含多字节 UTF-8 的固定缓冲区演示完整边界。 |
| `ai_ml/xbot_agent.xl` | [注册并查看声明](xbot-agent/01_register_a_tool_and_read_its_schema.xl)、[执行本地计算](xbot-agent/02_call_a_tool_with_fixed_json_arguments.xl)、[核对策略](xbot-agent/03_confirm_policy_rejects_before_the_handler_runs.xl)、[保留调用编号](xbot-agent/04_preserve_the_call_id_in_a_tool_message.xl)、[读取样本元数据](xbot-agent/05_read_metadata_for_a_local_fixture.xl)、[读执行日志](xbot-agent/06_read_the_trace_of_a_local_tool_call.xl) | 原版注册读取工具并用发布目录中的示例文件演示元数据查询。 |
| `net/volc_core.xl` | [编码规范查询](volc-core/01_sort_and_encode_the_canonical_query.xl)、[核对正文摘要](volc-core/02_inspect_a_signature_previews_body_digest.xl)、[处理日期错误](volc-core/03_handle_an_invalid_signing_date.xl) | 原版还检查 HMAC、十六进制密钥和行式参数。 |
| `net/volc_phone.xl` | [构造查询正文](volc-phone/01_build_a_request_body_for_a_named_instance.xl)、[读成功与失败响应](volc-phone/02_distinguish_success_and_service_error_responses.xl)、[比较任务状态](volc-phone/03_compare_running_and_finished_task_states.xl) | 原版还用固定输入读取录屏地址，并预览签名。 |
| `net/volc_phone_live.xl` | [读成功与失败响应](volc-phone/02_distinguish_success_and_service_error_responses.xl) | 原版使用显式配置的测试账号调用只读 ListPod，本地验收覆盖编译与缺省参数分支。 |
| `net/volc_sts.xl` | [核对会话时长](volc-sts/01_read_the_duration_from_an_assume_role_preview.xl)、[读到期字段](volc-sts/02_read_expiry_from_a_fixture_response.xl)、[处理令牌字段缺失](volc-sts/03_reject_a_missing_session_token.xl) | 原版继续演示行式预览参数和凭证投影。 |
| `system/crontab.xl` | [验证定时规则](crontab/01_validate_schedule.xl)、[查找下一次调度时间](crontab/02_find_next_minute.xl)、[核对可达日期](crontab/03_distinguish_valid_and_reachable.xl) | 原版还用 `describe` 显示规则。 |
| `system/daemon.xl` | [管理 PID 文件](daemon/01_manage_pid_file.xl)、[响应停止请求](daemon/02_request_cooperative_stop.xl) | 原版还用 PID 判断进程是否存活。 |
| `system/procps.xl` | [查找当前进程](procps/01_find_current_process.xl)、[处理不可用的内存读数](procps/02_handle_unavailable_process_memory.xl) | 原版还读取父进程、进程名和进程计数。 |
| `system/progress.xl` | [推进计数](progress/01_advance_work_items.xl)、[渲染一行进度](progress/02_render_progress_line.xl) | 原版在循环中逐次渲染进度条，并将完成状态重置。 |
| `system/singleinstance.xl` | [获取实例锁](singleinstance/01_hold_and_release_lock.xl)、[观察跨进程竞争](singleinstance/02_retry_after_other_process_releases.xl) | 原版演示在获取名为 `my_app` 的锁失败时退出。 |
| `system/sysinfo.xl` | [读取内存容量](sysinfo/01_measure_memory_capacity.xl) | 原版还列出 CPU、页大小和运行时长。 |
| `system/watch.xl` | [轮询文件的创建和删除](watch/01_poll_created_file.xl)、[观察目录事件](watch/02_detect_directory_change.xl) | 原版以扩展包源文件为目标，从 Windows 发行目录运行可找到该文件。 |
| `net/prometheus.xl` | [格式化指标样本](prometheus/01_format_metric_samples.xl) | 原版还查询指标类型和函数名称。 |
| `net/opentelemetry.xl` | [辨认跨度的角色与状态](opentelemetry/01_describe_server_span.xl)、[生成 ID 夹具](opentelemetry/02_make_trace_id_fixture.xl) | 原版还查询导出器名称。 |
| `database/leveldb.xl` | [写入并读取](leveldb/01_put_get.xl)、[区分二进制键](leveldb/03_keep_binary_keys_distinct.xl)、[控制已有数据库的打开方式](leveldb/04_protect_existing_store.xl) | 原版需要将 `XLANG_KV_PATH` 指向尚未创建的数据库目录，再用同步写入和重开验证持久化。 |
| `database/rocksdb.xl` | [重开数据库](rocksdb/01_reopen.xl)、[关闭后使用读取结果](rocksdb/03_keep_value_after_close.xl)、[读回 JSON 库存记录](rocksdb/04_read_a_json_record.xl) | 原版需要将 `XLANG_KV_PATH` 指向尚未创建的数据库目录，再对含零字节的键值验证持久化。 |
| `database/sqlite.xl` | [提交后重新打开](sqlite/04_commit_and_reopen.xl)、[写入失败后回滚](sqlite/06_rollback_after_duplicate_key.xl)、[分类汇总](sqlite/07_group_stock_totals.xl)、[保留无匹配行](sqlite/08_keep_rows_without_a_match.xl) | 继续练习[列类型](sqlite/20_null_or_empty.xl)和[数据库错误](sqlite/27_database_error.xl)。 |
| `database/sqlite_basic.xl` | [内存数据库](sqlite/01_open_memory.xl)、[回退到保存点](sqlite/05_rollback_to_savepoint.xl)、[绑定分页参数](sqlite/09_bind_limit_and_offset.xl) | 可继续练习[重复绑定](sqlite/22_reuse_statement.xl)、[整体回滚](sqlite/30_rollback_one_change.xl)和[二进制列](sqlite/24_blob_with_zero.xl)。 |
| `database/lmdb.xl` | [短文本记录往返](lmdb/01_round_trip_key_value_record.xl)、[估算页数](lmdb/02_estimate_pages_for_payload.xl) | 原版还比较键并估算多条记录的空间。 |
| `data_format/flatbuffers.xl` | [计算标量对齐](flatbuffers/01_align_scalar_offset.xl)、[计算虚表的字段槽](flatbuffers/02_find_vtable_slot.xl) | 原版还查询类型和构造器状态的名称。 |
| `database/etcd.xl` | [显示与还原键](etcd/01_round_trip_key_hex.xl)、[生成端点文本](etcd/02_format_endpoint_address.xl) | 原版还查询方法、排序和事件的名称。 |
| `database/memcached.xl` | [构造多键命令](memcached/01_build_multi_key_get.xl)、[读回二进制值](memcached/02_read_binary_reply_value.xl)、[等到完整响应](memcached/03_wait_for_complete_reply.xl)、[通过回环区分空值和缺键](memcached/04_distinguish_empty_value_on_loopback.xl) | 原版还读取模拟的未命中和统计响应。 |
| `ai_ml/hnswlib.xl` | [比较两个候选的平方距离](hnswlib/01_compare_squared_distances.xl) | 原版还调用参数和大小估算辅助函数。 |
| `net/canbus.xl` | [标准标识符和载荷往返](canbus/01_round_trip_standard_fields.xl)、[比较扩展表示](canbus/02_compare_identifier_widths.xl) | 原版还展示 8 字节载荷。 |
| `net/modbus.xl` | [构造只读请求](modbus/01_build_read_only_request.xl)、[读回寄存器](modbus/02_decode_register_response.xl)、[检查异常码](modbus/03_read_exception_code.xl) | 原版还列出其他功能码的报文。 |
| `net/coap.xl` | [构造单路径段 GET](coap/01_encode_get_path.xl)、[读取确认应答头](coap/02_read_response_header.xl) | 原版还展示 PUT 与参数名称。多段路径的现行编码限制见课程入口。 |
| `net/mqtt.xl` | [读取二进制发布帧](mqtt/01_read_binary_publish_fields.xl)、[由前缀读帧长](mqtt/02_measure_frame_from_prefix.xl) | 原版还演示连接、订阅、心跳与载荷副本。 |
| `net/mqtt_tcp.xl` | [在回环连接确认发布](mqtt/03_acknowledge_publish_on_loopback.xl) | 原版还演示 CONNECT、CONNACK 和 DISCONNECT。 |
| `net/fix.xl` | [显示字段分隔符](fix/03_display_the_field_separator.xl)、[核对字段顺序](fix/06_read_duplicate_tags_in_order.xl)、[构造离线应用消息](fix/12_round_trip_an_offline_order_sample.xl) | 原版把多项订单字段组为消息，打印可见分隔符、校验结果和首个应用标签。 |
| `net/ntp.xl` | [读取请求头](ntp/01_read_client_header_bits.xl)、[换算发送时间戳](ntp/02_convert_transmit_timestamp.xl) | 原版还将模拟时间与固定的本地参考值比较。 |
| `net/dns.xl` | [把名称编码为标签](dns/01_encode_name_labels.xl)、[检查名称结构](dns/02_check_dotted_name.xl) | 原版还查查询类型、返回码和本机地址。 |
| `media/libsndfile.xl` | [按扩展名查询容器](libsndfile/01_identify_format_from_extension.xl)、[拆分容器与样本格式](libsndfile/02_split_container_and_sample_format.xl) | 原版还分别比较多种容器和扩展名。 |
| `media/opus.xl` | [读取帧时长](opus/01_read_frame_duration.xl)、[估算帧字节预算](opus/02_estimate_frame_byte_budget.xl) | 原版还查应用模式、频带和声道名称。 |
| `media/portaudio.xl` | [计算缓冲区大小](portaudio/01_count_frame_bytes.xl)、[查询采样率表](portaudio/02_check_sample_rate_table.xl) | 原版还查询宿主 API 和样本格式名称。 |
| `media/sox.xl` | [检查增益范围](sox/01_check_gain_parameter_range.xl)、[读取声道名称](sox/02_label_stereo_measurements.xl) | 原版还查询效果器和编码名称。 |
| `media/taglib.xl` | [读取 ID3 字段名称](taglib/01_label_common_id3_fields.xl)、[检查 ISRC 文本形状](taglib/02_check_isrc_text_shape.xl) | 原版还根据编号查询流派，并按扩展名查询格式。 |
| `graphics/qr.xl` | [读取矩阵边长](qr/01_measure_module_matrix.xl)、[比较纠错级别](qr/02_compare_correction_levels.xl)、[写出 SVG](qr/03_write_scaled_svg.xl) | 原版还用混合数字与字母的输入观察版本。 |
| `graphics/barcode.xl` | [核对 EAN-13 校验位](barcode/01_check_ean13_checksum.xl)、[读取保护条](barcode/02_read_ean13_guard_pattern.xl)、[写出 UPC-A SVG](barcode/03_write_upc_svg.xl) | 原版还验证 ISBN-13 并输出字符画。 |
| `graphics/stb_truetype.xl` | [换算字形前进量](stb_truetype/01_measure_glyph_advance.xl)、[查看字形栅格](stb_truetype/02_print_glyph_mask.xl)、[查找缺失字形](stb_truetype/03_check_font_coverage.xl) | 包内 `examples/mask.xl` 还展示字体输入和像素快照的独立生命周期。 |
| `graphics/freetype.xl` | [打开字体面](freetype/01_load_a_font_face.xl)、[读取灰度位图](freetype/03_read_a_grayscale_bitmap.xl) | 2.0 原版从环境变量读取字体路径，栅格化并核对像素长度。 |
| `graphics/harfbuzz.xl` | [累加已测量的字形前进量](harfbuzz/01_sum_measured_advances.xl) | 原版还查询方向、文字体系与特性名称。 |
| `graphics/pdf.xl` | [创建并重新打开单页 PDF](pdf/01_write_and_reopen_one_text_page.xl)、[读取标题和版本](pdf/02_read_the_title_and_pdf_version.xl) | 2.0 原版创建真实文件，再读回标题和页数。 |
| `graphics/pdfium.xl` | [按 DPI 估算像素宽度](pdfium/01_estimate_page_pixel_width.xl) | 原版还查询页面对象类别。 |
| `graphics/pptx.xl` | [把形状位置换算成毫米和厘米](pptx/01_convert_shape_position.xl) | 原版还查询版式、页面切换和图表名称。 |
| `data_format/icu.xl` | [读取码点的 UTF-8 编码宽度](icu/01_read_utf8_scalar_width.xl) | 原版还查阅文字体系和规范化形式的名称。 |
| `data_format/ini.xl` | [读取端口](ini/01_read_port.xl)、[更新引用结果](ini/11_recompute_a_value_after_setting_a_key.xl)、[保存并重新加载](ini/14_save_and_reload_a_configuration_file.xl) | 原版更新端口后重新读取 URL，并在临时目录中保存和加载配置。 |
| `data_format/jieba.xl` | [切分一句话](jieba/01_cut_a_short_sentence.xl)、[读取字节偏移](jieba/02_read_utf8_byte_offsets.xl) | 2.0 原版从环境变量读取词典目录，检查标记文本和偏移。 |
| `data_format/xregex_basic.xl` | [逐处读取捕获组](xregex/01_read_repeated_captures.xl)、[匹配模式集合](xregex/03_classify_with_pattern_set.xl) | 原版还展示替换模板与分隔。 |
| `data_format/xregex.xl` | [按匹配结果替换](xregex/02_replace_with_match_callback.xl)、[匹配模式集合](xregex/03_classify_with_pattern_set.xl) | 原版还用完整匹配从路由提取编号。 |
| `data_format/shellwords.xl` | [保留引号内空格与空参数](shellwords/01_preserve_quoted_arguments.xl)、[参数文本往返](shellwords/02_round_trip_argument_text.xl)、[Windows CRT 参数](shellwords/08_quote_a_windows_crt_path.xl) | 原版同一轮输出展示拆分、引用 POSIX 赋值词、逐项拼接以及 Windows CRT 编码。 |
| `data_format/hcl.xl` | [缺失整数使用默认值](hcl/01_read_integer_or_default.xl)、[查带注释的原文](hcl/08_query_an_attribute_with_inline_comments.xl)、[解码 Unicode 转义](hcl/06_decode_unicode_escapes_in_a_single_quoted_value.xl)、[读块的多个标签](hcl/11_read_each_label_of_a_resource_block.xl) | 原版在同一份配置里联用字符串、数字、布尔值、表达式和块标签查询。 |
| `data_format/units.xl` | [对照两种字节单位](units/01_compare_binary_and_decimal_sizes.xl)、[换算混合时间单位](units/02_parse_deadline_duration.xl) | 原版还演示格式化时的舍入和数量缩写。 |
| `ai_ml/linalg.xl` | [归一化方向](linalg/01_normalize_direction.xl)、[验证逆矩阵](linalg/02_invert_two_by_two_matrix.xl)、[处理奇异矩阵](linalg/03_handle_singular_matrix.xl) | 先用[夹角](linalg/11_angle_radians.xl)和[移动到中点](linalg/17_halfway_distance.xl)练习弧度与线性插值。 |
| `system/floatEnv.xl` | [恢复舍入模式](floatEnv/01_restore_rounding_mode.xl)、[保存和恢复异常标志](floatEnv/02_hold_and_restore_flags.xl) | 原版还直接输出舍入模式和标志的数值。 |
| `database/dataframe.xl` | [观察离群值对均值和中位数的影响](dataframe/01_compare_mean_and_median.xl) | 原版还查询聚合和连接类型的名称。 |
| `algo/pkg_math.xl` | [按完整包名调用函数](pkg.math/01_call_dotted_package.xl) | 原版还检查包自报版本和导出常量。 |
| `algo/crc32.xl`、`algo/crc32_basic.xl` | [文件与内存校验](crc32/01_compare_file_and_memory.xl)、[读取中间校验值](crc32/02_read_incremental_checksum.xl) | 原版还演示复位与空路径错误。 |
| `algo/murmur3_basic.xl` | [比较整数和字节表示](murmur3/01_compare_digest_representations.xl)、[分出两个散列状态](murmur3/02_share_hash_prefix.xl) | 原版还比较二进制内容、种子与复位。 |
| `algo/murmur3.xl` | [取消文件散列](murmur3/03_cancel_file_hash.xl) | 原版还观察进度数据、回调异常与输入上限。 |
| `algo/xxhash.xl`、`algo/xxhash_basic.xl` | [改变种子](xxhash/01_change_noncryptographic_seed.xl)、[比较 XXH3 位宽](xxhash/02_compare_xxh3_widths.xl) | 原版还演示文件流、分段摘要和重置状态。 |
| `crypto/blake2.xl`、`crypto/blake2_basic.xl` | [选择 BLAKE2b 摘要长度](blake2/01_choose_digest_size.xl)、[核对认证标签](blake2/02_check_keyed_tag.xl) | 原版还演示 BLAKE2s、文件摘要与复制散列状态。 |
| `crypto/blake3.xl`、`crypto/blake3_basic.xl` | [读取可变长度输出](blake3/01_read_variable_output.xl)、[指定派生用途](blake3/02_derive_with_context.xl) | 原版还演示带密钥模式、文件散列和复位。 |
| `crypto/sha3_basic.xl` | [固定摘要位宽](sha3/01_choose_sha3_width.xl)、[选择 SHAKE128 输出长度](sha3/02_choose_shake_output_length.xl) | 原版还比较其他 SHA3 位宽、SHAKE256 和二进制输入。 |
| `crypto/sha3.xl` | [限制文件散列的输入大小](sha3/03_bound_file_hash_input.xl) | 原版还比较进度通知、取消与回调抛错。 |
| `crypto/md5.xl`、`crypto/md5_basic.xl` | [核对旧清单记录](md5/01_compare_legacy_file_digest.xl) | 原版还检查空输入、分段读入和文件进度。 |
| `crypto/pkcs.xl` | [读 DER 整数](pkcs/01_encode_a_der_integer.xl)、[读 OID](pkcs/02_read_an_algorithm_oid.xl)、[遍历子项](pkcs/03_walk_two_der_children.xl)、[核对 SET OF 次序](pkcs/04_keep_der_set_children_in_order.xl) | 原版继续组合 AlgorithmIdentifier，演示 OCTET STRING 和 BIT STRING。 |
| `crypto/totp.xl` | [核对公开向量](totp/01_check_a_public_totp_test_vector.xl)、[跨过时间步](totp/02_compare_codes_across_a_step_boundary.xl)、[比较验证窗口](totp/03_compare_strict_and_one_step_verification.xl) | 原版还使用当前时钟生成验证码并立即验证。 |
| `crypto/passkey.xl` | [查 COSE 名称](passkey/01_read_cose_algorithm_and_key_type.xl)、[读认证器标志](passkey/02_compare_presence_and_verification_flags.xl)、[读用户验证偏好](passkey/03_read_user_verification_preference.xl) | 原版还查看证明格式与传输方式。原版的固定种子用于复现测试输出。 |
| `crypto/vault.xl` | [比较两版读取路径](vault/01_compare_kv_version_read_paths.xl)、[选择元数据路径](vault/02_choose_a_kv2_data_or_metadata_path.xl)、[构造写入正文](vault/03_wrap_encoded_fields_for_a_kv2_write.xl) | 原版还查询健康检查路径与认证方式名。 |
| `crypto/siphash128.xl` | [分块计算含零字节的散列](siphash128/01_hash_binary_in_chunks.xl) | 原版还输出大写十六进制表示。 |
| `crypto/argon2.xl`、`crypto/argon2_basic.xl` | [验证密码记录](argon2/01_verify_password_record.xl)、[检查参数是否需要更新](argon2/02_check_record_parameters.xl) | 原版还比较算法变体，以及指定附加数据时如何验证。 |
| `data_format/dotenv.xl` | [读引号值](dotenv/01_read_value.xl)、[覆盖已有进程值](dotenv/02_apply_precedence.xl) | `literal_values.xl` 演示注释和字面值，`reload.xl` 演示重新加载。 |
| `data_format/json5.xl` | [读配置](json5/01_read_config.xl)、[取嵌套数字](json5/02_get_nested_value.xl) | `unicode_config.xl` 演示 Unicode 行分隔符和文本转义。 |
| `data_format/semver.xl` | [比较版本](semver/01_compare_versions.xl)、[检查范围](semver/02_check_range.xl) | `artifact_versions.xl` 演示构建元数据，`ranges.xl` 演示候选列表与预发布版本。 |
| `data_format/diff.xl` | [显示行差异](diff/01_show_changes.xl)、[统计行差异](diff/02_count_changes.xl) | `review.xl` 演示不同换行符与重复行。 |
| `data_format/tabulate.xl` | [排版表格](tabulate/01_render_table.xl)、[留空单元格](tabulate/02_fill_missing_cell.xl) | `bounded_report.xl` 演示限制输出大小与重新排版。 |
| `data_format/bson.xl` | [读取嵌套字段](bson/04_read_a_field_inside_a_nested_document.xl)、[比较数值类型](bson/06_compare_int32_and_int64_encodings.xl)、[读出 ObjectId 时间](bson/14_read_the_seconds_from_an_object_id.xl)、[保存并读回](bson/16_save_and_load_a_bson_document.xl) | 原版把嵌套值、ObjectId、文件和连续文档组合在同一次运行中。包内 `numeric_fields.xl` 还对照固定报文。 |
| `data_format/cbor.xl` | [编码整数](cbor/01_encode_integer.xl)、[处理截断输入](cbor/02_reject_short_input.xl)、[读回含数组的字典](cbor/07_round_trip_a_message_with_a_list.xl)、[往返原始字节](cbor/08_round_trip_bytes_without_text_conversion.xl) | 原版往返带数组和布尔标记的配置及原始字节串。包内 `validate_wire.xl` 还演示错误编码与失败后的合法输入。 |
| `data_format/msgpack.xl` | [编码数组](msgpack/01_encode_array.xl)、[解码字节值](msgpack/02_decode_binary.xl)、[往返含数组的通知配置](msgpack/05_read_a_nested_message_after_round_trip.xl) | 原版分别核对配置和原始字节。包内 `timestamp_frames.xl` 演示时间戳和二进制帧。 |
| `compression/gzip.xl` | [压缩文本](gzip/01_round_trip_text.xl)、[压缩文件](gzip/02_file_round_trip.xl) | `file_transaction.xl` 演示取消、输出保护和重试。 |
| `compression/brotli.xl` | [字节往返](brotli/01_round_trip_bytes.xl)、[限制解压大小](brotli/02_limit_output.xl) | `files.xl` 演示文件压缩和解压。 |
| `algo/lru.xl` | [读取缓存](lru/01_read_cached_value.xl)、[保留最近访问项](lru/02_keep_recent_entry.xl) | `snapshots.xl` 演示保留已读结果、处理空值与对照 LFU。 |
| `algo/skiplist.xl` | [有序键](skiplist/01_ordered_keys.xl)、[按键范围查询](skiplist/02_read_range.xl) | `binary_snapshots.xl` 演示含零字节的键值和结果快照。 |
| `algo/rtree.xl` | [查找区域](rtree/01_search_area.xl)、[观察相接边界](rtree/02_touching_edges.xl) | `scene.xl` 演示物体移动、大 ID 与结果快照。 |
| `algo/consistent_hash.xl` | [为键查找节点](consistent-hash/01_route_key.xl)、[新增节点](consistent-hash/02_add_node.xl) | `routing_changes.xl` 演示扩容后再删除节点和空环。 |
| `algo/hyperloglog.xl` | [估计去重数](hyperloglog/01_estimate_unique.xl)、[合并计数](hyperloglog/02_merge_estimates.xl) | `shard_union.xl` 演示重叠分片和重复合并。 |
| `algo/statistics.xl` | [均值与中位数](statistics/01_mean_and_median.xl)、[分位值](statistics/02_read_percentiles.xl) | 可接着练习[四分位距](statistics/07_interquartile_range.xl)、[方差](statistics/10_variance.xl)和[协方差](statistics/15_covariance.xl)，再读 `distribution.xl`。 |
| `data_format/xml_dom.xl` | [读节点](xml-dom/01_read_node.xl)、[从空文档生成 XML](xml-dom/06_escape_text_when_building_a_document.xl)、[保存后读回](xml-dom/12_save_and_reload_an_xml_document.xl) | 原版构造带标识的书籍元素并打印格式化 XML。包内的 `move_nodes.xl` 另演示节点移动。 |
| `data_format/xml_sax.xl` | [读开始事件](xml-sax/01_read_start_events.xl)、[拼合正文](xml-sax/07_collect_text_with_an_event_callback.xl)、[提前关闭](xml-sax/08_stop_reading_before_the_last_event.xl) | 原版打印目录的元素名和书名，随后验证提前关闭结束读取。 |
| `data_format/rss.xl` | [生成 RSS](rss/02_build_feed.xl)、[生成 Atom](rss/07_build_an_atom_feed.xl)、[生成一份筛选后的订阅源](rss/10_build_a_feed_from_selected_xml_records.xl) | 原版先生成多条 RSS 条目，再以同一批记录构建 Atom。 |
| `data_format/rss_pair.xl` | [生成 RSS](rss/02_build_feed.xl)、[识别并读取格式](rss/03_detect_rss_and_atom.xl) | 原版生成一条订阅记录并检查识别结果、条目数和标题。 |
| `data_format/ical.xl` | [生成 UTC 事件](ical/02_build_event.xl)、[保留重复规则](ical/08_preserve_a_recurrence_rule.xl)、[保存日历文件](ical/16_save_and_reload_a_calendar_file.xl) | 原版往返中文日程和重复规则，支持传入输出文件路径。包内的 `folded_calendar.xl` 另展示说明文字的换行。 |
| `data_format/plist.xl` | [XML 属性列表](plist/01_read_xml_config.xl)、[二进制 UID](plist/02_read_binary_uid.xl) | `portable_state.xl` 演示类型与条目数限制。 |
| `data_format/md4c.xl` | [渲染 Markdown](md4c/01_render_markdown.xl)、[把原生标签作为文字](md4c/02_render_raw_tag_as_text.xl) | `article.xl` 演示从文件生成含表格的 HTML。 |
| `graphics/color.xl` | [展开颜色](color/01_normalize_hex.xl)、[比较对比度](color/02_choose_text_color.xl) | `theme.xl` 组合背景色、文字色与悬停色。 |
| `graphics/stb_image.xl` | [解码像素](stb-image/01_decode_pixels.xl)、[请求 alpha](stb-image/02_request_alpha.xl) | 原版也演示从磁盘解码与读取浮点像素。 |
| `graphics/stb_image_write.xl` | [编码 PNG](stb-image-write/01_encode_png.xl)、[写入 BMP](stb-image-write/02_write_bmp_file.xl) | `bmp_layout.xl` 演示行布局，`hdr_values.xl` 演示浮点像素编码。 |
| `graphics/stb_image_resize2.xl` | [缩放灰度图](stb-image-resize2/01_resize_grayscale.xl)、[跳过行填充](stb-image-resize2/02_skip_row_padding.xl)、[比较两种灰度中点](stb-image-resize2/06_compare_srgb_and_linear_gray_midpoints.xl)、[观察 RGBA 的透明度](stb-image-resize2/08_preserve_visible_rgb_when_alpha_changes.xl) | 中央范例先解码 PNG，随包的两份 `padded_rows` 范例对照行布局和色彩空间。 |
| `graphics/imagehash.xl` | [计算指纹](imagehash/01_hash_generated_image.xl)、[比较渐变](imagehash/02_compare_gradients.xl) | `similarity.xl` 比较两份已有图片的 pHash。 |
| `graphics/opencv.xl` | [转换灰度](opencv/01_grayscale_channels.xl)、[缩放图像](opencv/02_resize_image.xl) | `image_info.xl` 与 C 范例对照读图和缩放。 |
| `data_format/pinyin.xl` | [转写常用字](pinyin/01_keep_unmapped_text.xl)、[首字母查找](pinyin/02_match_initials.xl) | `search_keys.xl` 对照整词转写、首字母及字表外字符。 |
| `data_format/langdetect.xl` | [推断语言](langdetect/01_identify_message.xl)、[复核未知语言](langdetect/02_review_unknown_language.xl) | `review_queue.xl` 演示如何在应用中使用启发式分数。 |
| `data_format/gettext.xl` | [查询及回退](gettext/01_translate_or_fall_back.xl)、[按上下文查询](gettext/02_translate_by_context.xl) | `gettext.xl` 演示复数与待审核译文，`layout.xl` 对照从文件读取 PO 与 MO。 |
| `algo/money.xl` | [显示金额](money/01_format_minor_units.xl)、[应用整数折扣](money/02_scale_minor_units.xl) | `settlement.xl` 演示整数金额加减、换算与溢出报错。 |
| `data_format/srt.xl` | [读取多行字幕](srt/03_read_multiple_caption_lines.xl)、[延后整条字幕轨](srt/15_delay_a_track_and_export_webvtt.xl) | 原版生成三条双语字幕，平移后导出 WebVTT 并读回。 |
| `data_format/srt_pair.xl` | [读出标识与设置](srt/09_read_webvtt_id_and_settings.xl)、[规范化短时间戳](srt/10_normalize_a_short_webvtt_timestamp.xl)、[两种格式往返](srt/12_round_trip_text_between_srt_and_webvtt.xl) | 原版输出 SRT 和 WebVTT 文档，并验证短时间与长时间格式。 |
| `data_format/trie.xl` | [查整词与前缀](trie/01_check_word_and_prefix.xl)、[更新前缀计数](trie/02_update_prefix_count.xl) | 原版还会比较前缀词数与整棵树的词数。 |
| `algo/aho_corasick.xl` | [找关键词区间](aho-corasick/01_find_keyword_offsets.xl)、[比较搜索和回调顺序](aho-corasick/03_compare_search_order_with_scan_order.xl)、[按最长模式替换](aho-corasick/10_replace_the_longest_match_at_each_leftmost_position.xl)、[暂停后恢复扫描](aho-corasick/11_resume_after_pausing_a_chunk_callback.xl) | 原版将构建、重叠匹配、替换、标记和跨块扫描连在同一份脚本中。 |
| `algo/aho_corasick_basic.xl` | [比较搜索和回调顺序](aho-corasick/03_compare_search_order_with_scan_order.xl)、[按 Unicode 标量数遮盖](aho-corasick/09_mask_unicode_matches_by_character_count.xl)、[暂停后恢复扫描](aho-corasick/11_resume_after_pausing_a_chunk_callback.xl) | 原版用 JIT 对照排序结果和流式命中。当前 Windows 发行版的原版独立程序在输出完成后报 `RuntimeError`。 |
| `data_format/fuzzy.xl` | [比较编辑距离](fuzzy/01_compare_edit_distance.xl)、[从候选中选最接近的项](fuzzy/02_rank_candidate_labels.xl) | 原版还有相似比率、子序列评分和布尔匹配。 |
| `data_format/slugify.xl` | [生成可读标签](slugify/01_make_readable_label.xl)、[处理同名标签](slugify/02_keep_distinct_record_keys.xl) | 原版展示全角字符、重音字母及 ASCII 判断。 |
| `data_format/chardet.xl` | [猜测编码](chardet/01_detect_text_encoding.xl)、[检查 BOM 与正文](chardet/02_check_bom_and_content.xl) | 原版用字符串对照编码和置信等级，字节缓冲的范例见中列。 |
| `compression/bz2.xl` | [UTF-8 往返](bz2/01_round_trip_utf8.xl)、[串联成员](bz2/02_join_compressed_members.xl) | 原版还演示低内存解码、输出上限和校验失败。 |
| `compression/lz4.xl` | [保留二进制字节](lz4/01_restore_binary_bytes.xl)、[分段压缩](lz4/02_drain_compressed_chunks.xl) | 原版还演示截断成员和文件操作。 |
| `compression/lzma.xl` | [生成 XZ 流](lzma/01_encode_buffered_xz.xl)、[限制解压输出](lzma/02_bound_restored_bytes.xl) | `file_transaction.xl` 演示取消后的目标保留与重试。 |
| `compression/miniz.xl` | [读取 zlib 头](miniz/01_read_zlib_header.xl)、[拒绝截断流](miniz/02_reject_short_stream.xl) | `streaming.xl` 演示压缩和解压过程的分块与累计字节数。 |
| `compression/snappy.xl` | [读流标识](snappy/01_read_stream_identifier.xl)、[跨块解码标识](snappy/02_decode_split_input.xl) | `framed_records.xl` 演示逐字节输入、空块和多个流标识。 |
| `compression/tar.xl` | [读归档条目](tar/01_read_named_entries.xl)、[读取压缩归档](tar/02_read_compressed_archive.xl) | `append.xl` 演示追加条目，`metadata.xl` 演示归档元数据。 |
| `compression/brotli_basic.xl` | [字节往返](brotli/01_round_trip_bytes.xl)、[统计流式输入](brotli/03_count_stream_input_bytes.xl) | 原版组合 UTF-8、二进制、增量处理和空输入诊断。 |
| `compression/bz2_basic.xl` | [UTF-8 往返](bz2/01_round_trip_utf8.xl)、[串联成员](bz2/02_join_compressed_members.xl) | 原版还核对增量处理的输入与输出计数。 |
| `compression/bz2_files.xl` | [记录文件进度](bz2/03_record_file_progress.xl)、[取消后重试](bz2/04_cancel_a_file_update_and_retry.xl) | 原版同时检查 UTF-8 文件名、二进制内容和取消后的目标保留。 |
| `compression/gzip_basic.xl` | [压缩文本](gzip/01_round_trip_text.xl)、[收齐分段输出](gzip/04_finish_an_incremental_stream.xl) | 原版还往返零字节，并检查空的压缩输入。 |
| `compression/lz4_basic.xl` | [二进制字节](lz4/01_restore_binary_bytes.xl)、[分段压缩](lz4/02_drain_compressed_chunks.xl)、[区分两种空输入](lz4/04_distinguish_an_empty_frame_from_empty_input.xl) | 原版还用相同压缩参数对照文本与二进制。 |
| `compression/lz4_files.xl` | [恢复二进制文件](lz4/03_recover_binary_from_a_file.xl) | 原版进一步加入进度回调和取消时的目标保留。 |
| `compression/miniz_basic.xl` | [读取 zlib 头并解码](miniz/01_read_zlib_header.xl)、[收齐 zlib 尾部](miniz/03_collect_the_zlib_trailer_after_finish.xl) | 原版展示一次压缩与解码，短课进一步读头部与增量输出。 |
| `compression/snappy_basic.xl` | [读取流标识](snappy/01_read_stream_identifier.xl)、[读取两条串联流](snappy/03_join_two_framed_streams.xl) | 原版展示一次文本往返。 |
| `compression/tar_compressed.xl` | [读取 gzip 压缩归档](tar/02_read_compressed_archive.xl)、[按文件头识别格式](tar/03_open_an_archive_by_its_compression_header.xl) | 原版在内存中给同一份 TAR 套上两种外层压缩。 |
| `compression/zip.xl` | [创建 ZIP](zip/01_in_memory_archive.xl)、[按路径查找](zip/02_find_entry.xl)、[读条目注释](zip/03_read_an_entry_comment.xl) | 原版同时写目录、文本和零字节，并为未压缩条目设置注释。 |
| `compression/zstd.xl` | [往返 Buffer](zstd/01_round_trip.xl)、[读取串联帧](zstd/02_decode_two_frames_in_order.xl)、[拒绝截断末帧](zstd/03_reject_a_truncated_final_frame.xl)、[限制解压大小](zstd/04_limit_restored_output.xl) | 原版还展示压缩级别、内容校验和文件进度。 |
| `algo/roaring.xl` | [保存整数编号](roaring/01_store_sparse_ids.xl)、[求编号交集](roaring/02_intersect_id_sets.xl) | 原版还演示并集、差集与极值。 |
| `algo/bloom.xl` | [核对误判](bloom/02_confirm_a_filter_hit.xl)、[恢复序列化状态](bloom/06_restore_a_filter_from_its_serialized_state.xl)、[合并兼容过滤器](bloom/07_merge_compatible_filters_without_adding_counts.xl)、[逐次删除计数项](bloom/10_remove_two_recorded_insertions_one_at_a_time.xl) | 原版同时处理批量查询、填充率估计、普通版恢复与计数版操作。 |
| `algo/bloom_basic.xl` | [清空独立副本](bloom/05_clear_a_clone_without_changing_the_original.xl)、[恢复筛查状态](bloom/06_restore_a_filter_from_its_serialized_state.xl)、[逐次删除计数项](bloom/10_remove_two_recorded_insertions_one_at_a_time.xl) | 原版用四行结果核对序列化、独立副本和重复插入后的成员筛查。 |
| `algo/cuckoo.xl` | [插入与查询](cuckoo/01_record_filter_entries.xl)、[删除已知键](cuckoo/02_remove_known_key.xl) | 原版还演示清空与复用。 |
| `algo/geohash.xl` | [比较网格精度](geohash/01_compare_grid_precision.xl)、[跨经度边界找邻格](geohash/02_step_across_antimeridian.xl) | `dateline.xl` 继续演示经度环绕、边框与极点。 |
| `algo/graph.xl` | [最少边数路径](graph/01_find_fewest_hops.xl)、[按权重求代价](graph/02_compare_weighted_routes.xl)、[拓扑顺序](graph/05_schedule_steps_with_topological_order.xl)、[连通分量](graph/07_compare_weak_and_strong_components.xl) | 原版将调用链、延迟计算、分组和环告警放在同一程序中。 |
| `algo/graph_basic.xl` | [邻居和遍历](graph/04_compare_neighbors_with_reachable_nodes.xl)、[处理循环依赖](graph/06_handle_a_cycle_in_the_dependency_graph.xl)、[Graph 课程](graph/README.md) | 原版另列出所有节点、最少边数路径和最小权重。 |
| `data_format/html5.xl` | [转义 HTML 文本](html5/01_escape_text_node.xl)、[生成空元素](html5/02_write_void_element.xl) | 原版还演示 HTML 文档类型声明和 ARIA 角色字典。 |
| `data_format/css.xl` | [读出一项样式声明](css/01_read_declared_property.xl)、[保留引号内的注释样式文字](css/02_keep_quoted_comment_markers.xl) | `audit.xl` 对照规则计数、自定义属性、转义和媒体规则。 |
| `data_format/sitemap.xl` | [读写可选元数据](sitemap/04_round_trip_optional_page_metadata.xl)、[建立地图索引](sitemap/02_index_two_sitemaps.xl)、[比较路径规则](sitemap/03_compare_robots_rules.xl) | 原版为博客生成页面地图和索引，并对多条路径进行规则判定。 |
| `data_format/sitemap_pair.xl` | [往返含查询参数的 URL](sitemap/01_round_trip_page_url.xl)、[建立地图索引](sitemap/02_index_two_sitemaps.xl)、[比较路径规则](sitemap/03_compare_robots_rules.xl) | 原版将生成的地图和索引读回，并检查一条本地 robots 路径。 |
| `data_format/xml_etree.xl` | [查找后代](xml-etree/01_find_descendants.xl)、[生成并读回 XML 树](xml-etree/02_build_tree_and_read_text.xl) | 练习[添加属性](xml-etree/08_new_item.xl)和[带缩进及声明的多项菜单](xml-etree/12_write_menu.xl)，再对照原版。 |
| `data_format/epub.xl` | [生成单章电子书](epub/01_build_one_chapter.xl)、[检验两章导航](epub/02_check_navigation_and_chapters.xl) | 原版可用命令行指定电子书的输出位置。 |
