# Linux 原版扩展范例对照

[返回扩展库路线](README.md)

原版路径从 Linux 发行目录的 `examples/extlibs/` 开始。先做中列的短课，再按右列条件打开原范例。

| 原版脚本 | 逐课入口 | 原版中的深入内容 |
| --- | --- | --- |
| `data_format/diff.xl` | [显示行差异](diff/01_show_changes.xl)、[统计行差异](diff/02_count_changes.xl) | 原版比较两份函数文本的行差异，再输出增加、删除和未变的行数。包内 `review.xl` 还演示换行符和重复行。 |
| `data_format/jieba.xl` | [切分一句话](jieba/01_cut_a_short_sentence.xl)、[读取字节偏移](jieba/02_read_utf8_byte_offsets.xl) | 2.0 原版从环境变量读取词典目录，检查标记文本和偏移。 |
| `system/libusb.xl` | [枚举真实设备](libusb/01_enumerate_visible_usb_devices.xl)、[读描述符字段](libusb/02_read_ids_class_and_bus_location.xl) | 2.0 原版使用宿主设备清单，检查厂商标识的范围。 |
| `data_format/hcl.xl` | [查询行内注释](hcl/08_query_an_attribute_with_inline_comments.xl)、[读取块标签](hcl/11_read_each_label_of_a_resource_block.xl)、[统计嵌套属性](hcl/12_count_attributes_inside_nested_blocks.xl) | 原版从一份配置读取标量、表达式原文、块标签和属性总数。 |
| `data_format/bson.xl` | [读取嵌套字段](bson/04_read_a_field_inside_a_nested_document.xl)、[比较数值类型](bson/06_compare_int32_and_int64_encodings.xl)、[读出 ObjectId 时间](bson/14_read_the_seconds_from_an_object_id.xl)、[保存并读回](bson/16_save_and_load_a_bson_document.xl) | 原版把嵌套值、ObjectId、文件和连续文档组合在同一次运行中。包内 `numeric_fields.xl` 还对照固定报文。 |
| `data_format/msgpack.xl` | [往返含数组的通知配置](msgpack/05_read_a_nested_message_after_round_trip.xl)、[读回含零字节的二进制值](msgpack/02_decode_binary.xl) | 原版将配置字段与原始字节分别编码，再读回核对。 |
| `data_format/cbor.xl` | [读回含数组的消息字典](cbor/07_round_trip_a_message_with_a_list.xl)、[往返零字节和非文本数据](cbor/08_round_trip_bytes_without_text_conversion.xl) | 原版往返带数组和布尔标记的配置，再编码并读回原始字节串。 |
| `data_format/json_patch.xl` | [查找嵌套字段](json-patch/01_nested_pointer.xl)、[数组追加](json-patch/06_append_an_item_to_a_json_array.xl)、[合并删除](json-patch/12_remove_a_field_with_a_merge_patch.xl) | 原版组合多步补丁，打印修改结果，再核对输入文档。 |
| `cli.xl` | [读取选项与默认值](cli/01_named_option.xl)、[保留分隔符后的参数](cli/07_keep_dashed_arguments_after_the_option_separator.xl)、[读取宿主程序名](cli/12_read_the_program_name_from_host_arguments.xl) | 原版还演示短选项、终端格式、位置参数与 `--` 分隔符。 |
| `vcard.xl` | [读名片上的显示名](vcard/01_read_name.xl)、[展开折行](vcard/02_unfold_name.xl)、[生成并读回多个邮箱](vcard/04_build_and_read_two_email_fields.xl) | 原版生成带两个邮箱的联系人，并可用参数指定输出文件。 |
| `serial.xl` | [回环收发文本](serial/01_loopback_text.xl)、[保留零字节](serial/02_loopback_bytes.xl)、[先读一部分，再读队列剩余内容](serial/05_read_part_of_the_queue_then_read_the_rest.xl)、[清空并收发下一条消息](serial/09_flush_unread_bytes_before_a_new_message.xl) | 原版另演示部分读取、刷新和缓冲区满。回环使用内存，实际设备需指定端口。 |
| `redis_live.xl` | [编码 Redis 请求](redis/01_encode_ping.xl)、[解析整数响应](redis/02_decode_integer.xl)、[区分空正文和空值](redis/03_distinguish_empty_and_null_bulk.xl)、[通过回环收发二进制](redis/04_echo_binary_bytes_on_loopback.xl) | 短课从协议字节推进到本机回环，原版的数据读写使用仓库的专用 Redis 实例运行入口。 |
| `database/redis.xl` | [编码 Redis 请求](redis/01_encode_ping.xl)、[区分空正文和空值](redis/03_distinguish_empty_and_null_bulk.xl) | 离线原版还检查 UTF-8 字节长度、二进制应答和数组长度上限。 |
| `database/redis_live.xl` | [通过回环收发二进制](redis/04_echo_binary_bytes_on_loopback.xl) | 这份副本与顶层 `redis_live.xl` 的内容逐字节一致，使用同一专用实例入口。 |
| `algo/graph.xl` | [最少边数路径](graph/01_find_fewest_hops.xl)、[按权重求代价](graph/02_compare_weighted_routes.xl)、[拓扑顺序](graph/05_schedule_steps_with_topological_order.xl)、[连通分量](graph/07_compare_weak_and_strong_components.xl) | 原版将调用链、延迟计算、分组和环告警放在同一程序中。 |
| `algo/graph_basic.xl` | [邻居和遍历](graph/04_compare_neighbors_with_reachable_nodes.xl)、[处理循环依赖](graph/06_handle_a_cycle_in_the_dependency_graph.xl)、[Graph 课程](graph/README.md) | 原版另列出所有节点、最少边数路径和最小权重。 |
| `data_format/shellwords.xl` | [保留引号内空格与空参数](shellwords/01_preserve_quoted_arguments.xl)、[参数文本往返](shellwords/02_round_trip_argument_text.xl)、[Windows CRT 参数](shellwords/08_quote_a_windows_crt_path.xl) | 原版同一轮输出展示拆分、引用 POSIX 赋值词、逐项拼接以及 Windows CRT 编码。 |
| `net/fix.xl` | [显示字段分隔符](fix/03_display_the_field_separator.xl)、[核对字段顺序](fix/06_read_duplicate_tags_in_order.xl)、[构造离线应用消息](fix/12_round_trip_an_offline_order_sample.xl) | 原版把多项订单字段组为消息，打印可见分隔符、校验结果和首个应用标签。 |
| `data_format/ini.xl` | [读取端口](ini/01_read_port.xl)、[更新引用结果](ini/11_recompute_a_value_after_setting_a_key.xl)、[保存并重新加载](ini/14_save_and_reload_a_configuration_file.xl) | 原版更新端口后重新读取 URL，并在临时目录中保存和加载配置。 |
| `data_format/srt.xl` | [读取多行字幕](srt/03_read_multiple_caption_lines.xl)、[延后整条字幕轨](srt/15_delay_a_track_and_export_webvtt.xl) | 原版生成三条双语字幕，平移后导出 WebVTT 并读回。 |
| `data_format/srt_pair.xl` | [读出标识与设置](srt/09_read_webvtt_id_and_settings.xl)、[规范化短时间戳](srt/10_normalize_a_short_webvtt_timestamp.xl)、[两种格式往返](srt/12_round_trip_text_between_srt_and_webvtt.xl) | 原版输出 SRT 和 WebVTT 文档，并验证短时间与长时间格式。 |
| `data_format/sitemap.xl` | [读写可选元数据](sitemap/04_round_trip_optional_page_metadata.xl)、[建立地图索引](sitemap/02_index_two_sitemaps.xl)、[比较路径规则](sitemap/03_compare_robots_rules.xl) | 原版为博客生成页面地图和索引，并对多条路径进行规则判定。 |
| `data_format/sitemap_pair.xl` | [往返含查询参数的 URL](sitemap/01_round_trip_page_url.xl)、[建立地图索引](sitemap/02_index_two_sitemaps.xl)、[比较路径规则](sitemap/03_compare_robots_rules.xl) | 原版将生成的地图和索引读回，并检查一条本地 robots 路径。 |
| `data_format/ical.xl` | [生成 UTC 事件](ical/02_build_event.xl)、[保留重复规则](ical/08_preserve_a_recurrence_rule.xl)、[保存日历文件](ical/16_save_and_reload_a_calendar_file.xl) | 原版往返中文日程和重复规则，支持传入输出文件路径。 |
| `data_format/rss.xl` | [生成 RSS](rss/02_build_feed.xl)、[生成 Atom](rss/07_build_an_atom_feed.xl)、[生成一份筛选后的订阅源](rss/10_build_a_feed_from_selected_xml_records.xl) | 原版先生成多条 RSS 条目，再以同一批记录构建 Atom。 |
| `data_format/rss_pair.xl` | [生成 RSS](rss/02_build_feed.xl)、[识别并读取格式](rss/03_detect_rss_and_atom.xl) | 原版生成一条订阅记录并检查识别结果、条目数和标题。 |
| `data_format/epub.xl` | [生成单章 EPUB](epub/01_build_one_chapter.xl)、[检查两章导航与正文](epub/02_check_navigation_and_chapters.xl) | 原版生成含中文标题的电子书，支持指定输出文件。 |
| `net/terraform_state.xl` | [读取状态文件](terraform_state/README.md) | 原版在同一个程序里解析内联 JSON，再读取头字段、资源实例与输出。 |
| `algo/statistics.xl` | [比较均值和中位数](statistics/01_mean_and_median.xl)、[读取分位值](statistics/02_read_percentiles.xl) | 原版加入样本标准差、直方图、相关系数和线性拟合。 |
| `system/serial.xl` | [核对文本写入字节数](serial/04_count_the_utf8_bytes_written_to_the_port.xl)、[读取队列剩余字节](serial/05_read_part_of_the_queue_then_read_the_rest.xl)、[短写后重试未写部分](serial/07_retry_the_remainder_after_a_short_write.xl) | 原版还验证 UTF-8 的字节数、部分读取以及队列满时的写入结果。 |

Redis 原版脚本可从仓库根目录用 `python tools/run_redis_live_example.py --help` 查阅运行条件。
