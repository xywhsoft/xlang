# 扩展库

[返回学习入口](../README.md)

先选择你要完成的任务，再按每个包里的顺序运行。标注 Windows 的章节使用当前 Windows 发行目录提供的包。

正在查阅旧发行范例时，可通过 [Windows 专题对照](legacy-topics.md)或 [Linux 原版扩展范例对照](legacy-linux.md)找到对应短课。

## 配置与文档

### YAML 2.0.0

从配置路径开始，逐步处理序列、解析错误和文档输出。

- [用路径读取 YAML 标量](yaml/01_read_scalar.xl)
- [读取 YAML 序列的长度和元素](yaml/02_read_sequence.xl)
- [检查 YAML 解析失败](yaml/03_invalid_document.xl)
- [输出 YAML 文档并读回](yaml/04_emit_and_read.xl)
- [综合练习：从 YAML 配置生成库存报告](yaml/05_stock_report.xl)

### TOML 1.0.0（Windows）

- [读取 TOML 中的数字键值](toml/01_read_integer.xl)
- [读取 TOML 表中的子字段](toml/02_read_table.xl)

### INI 1.0.0（Windows）

- [从 INI 节读取端口](ini/01_read_port.xl)
- [在 INI 键缺失时使用默认值](ini/02_default_value.xl)

### dotenv 1.0.0（Windows）

- [读取带空格的 dotenv 值](dotenv/01_read_value.xl)
- [控制 dotenv 是否覆盖进程环境](dotenv/02_apply_precedence.xl)

### JSON5 1.0.0（Windows）

- [读取带注释和尾逗号的配置](json5/01_read_config.xl)
- [按点号路径读取嵌套数字](json5/02_get_nested_value.xl)

### JSON Patch 1.0.0（Windows）

- [用 JSON 指针读取嵌套字段](json-patch/01_nested_pointer.xl)
- [把自定义设置合并到默认配置](json-patch/02_merge_defaults.xl)

### CSV 1.0.0（Windows）

- [逐行读取 CSV 并按列取值](csv/01_read_row.xl)
- [读取包含逗号的 CSV 字段](csv/02_quoted_field.xl)

### vCard 1.0.0

先读显示名，再处理折行和转义。

- [从电子名片读取显示名](vcard/01_read_name.xl)
- [读取写在两行上的名片值](vcard/02_unfold_name.xl)
- [恢复名片备注里的换行](vcard/03_unescape_note.xl)

## 版本选择

### SemVer 1.0.0（Windows）

- [比较两个版本并选出较新的版本](semver/01_compare_versions.xl)
- [检查稳定版和预发布版是否符合版本范围](semver/02_check_range.xl)

## 开发工具与本地状态（Windows）

### Git 1.0.0

- [按 Git 的对象格式计算 SHA-1 blob ID](git/01_compute_sha1_blob_id.xl)
- [对照扩展的演示指纹与 Git 对象 ID](git/02_compare_demonstration_hash.xl)

`hashObject` 提供演示指纹。课例计算 SHA-1 仓库的对象 ID 时使用对象头和原始正文，并用 `git hash-object --stdin` 验证结果。[Git 对象格式](https://git-scm.com/book/en/v2/Git-Internals-Git-Objects#_object_storage)

### 括号与 C 字符串

- [统计括号嵌套](treesitter/01_count_bracket_nesting.xl)，[观察引号中括号的影响](treesitter/02_observe_quoted_bracket_counting.xl)。当前 treesitter 1.0.0 的 `maxDepth` 按字符统计。
- [核对 UTF-8 的字节长度](cString/01_read_utf8_byte_length.xl)，[观察 `strlen` 的零字节边界](cString/02_stop_at_first_nul.xl)，[显式转换 `c_size` 后完成格式化](cString/03_format_c_size_in_reports.xl)。需要 cString 1.0.0。包内 `examples/records.xl` 直接插值 `c_size` 时，当前运行时会在生成代码时报告转换错误。

### Terraform State 1.0.0

读入随课分发的固定 JSON，再查找头字段、地址、实例属性与输出。[状态文件课程](terraform_state/README.md)

### 本地配置与容器参数

- netrc 1.0.0 练习[选择主机配置](netrc/01_choose_machine_or_default.xl)、[在临时目录保存教学数据](netrc/02_save_a_demo_file.xl)和[读取错误行号](netrc/03_locate_invalid_directive.xl)。
- Docker 1.0.0 练习[读取简单映射的容器端口](docker/01_read_container_side_port.xl)，使用固定的 `主机端口:容器端口` 文本。
- Kubernetes 1.0.0 练习[把 CPU 请求换算为毫核](kubernetes/01_sum_cpu_in_millicores.xl)和[分别读取 Pod 阶段与就绪条件](kubernetes/02_read_phase_and_readiness.xl)，输入均为本地样本。[CPU 单位](https://kubernetes.io/docs/concepts/configuration/manage-resources-containers/) · [Pod 条件](https://kubernetes.io/docs/concepts/workloads/pods/pod-lifecycle/#pod-conditions)

### COM 0.1.0

需要系统已注册 `Scripting.Dictionary`。课例调用字典方法、读取属性并显式释放对象。设置键的比较模式时，先配置再插入键。[比较模式](https://learn.microsoft.com/en-us/office/vba/language/reference/user-interface-help/comparemode-property)

- [调用字典方法并读取 Count 属性](com/01_write_and_read_a_dictionary.xl)
- [为字典设置区分大小写的比较方式](com/02_choose_dictionary_comparison.xl)

## 参数文本与配置查询（Windows）

- Shellwords 1.0.0：[在拆分时保留引号里的空格与空参数](shellwords/01_preserve_quoted_arguments.xl)，[把参数写成文本再读回](shellwords/02_round_trip_argument_text.xl)。
- HCL 1.0.0：[读取整数并为缺失项提供默认值](hcl/01_read_integer_or_default.xl)，[对照表达式文本和原始属性值](hcl/02_compare_expression_and_source.xl)。

## 文本比较与排版

### Diff 1.0.0（Windows）

- [逐行显示两个版本的差异](diff/01_show_changes.xl)
- [统计增加、删除和未变的行](diff/02_count_changes.xl)

### Tabulate 1.0.0（Windows）

- [用表头和数据行排版文本表格](tabulate/01_render_table.xl)
- [在表格中保留空白单元格](tabulate/02_fill_missing_cell.xl)

## 二进制序列化

先练习[标准库 Buffer](../stdlib/05-bytes/03_append_buffer.xl)，再看不同格式怎样表示文档、整数、数组和原始字节。

### BSON 3.0.0（Windows）

- [编码并读回 BSON 文档](bson/01_encode_document.xl)
- [连续解码两份 BSON 文档](bson/02_decode_documents.xl)

### CBOR 1.0.0（Windows）

- [比较整数值与 CBOR 编码字节](cbor/01_encode_integer.xl)
- [在 CBOR 解码时处理截断输入](cbor/02_reject_short_input.xl)

### MessagePack 1.0.0（Windows）

- [编码并读回 MessagePack 数组](msgpack/01_encode_array.xl)
- [解码含零字节的二进制值](msgpack/02_decode_binary.xl)

## XML、订阅源与文档

先读写 XML 节点，再按事件遍历文档。订阅源、日历和属性列表使用各自的字段。最后把 Markdown 转成 HTML。

### XML DOM 1.0.0（Windows）

- [从 XML 节点读取属性和文字](xml-dom/01_read_node.xl)
- [更新一个属性并输出 XML](xml-dom/02_update_attribute.xl)

### xml.etree 1.0.0（Windows）

- [查询多层嵌套的 XML 后代元素](xml-etree/01_find_descendants.xl)
- [构建 XML 树并读回含特殊字符的文本](xml-etree/02_build_tree_and_read_text.xl)

### XML SAX 1.0.0（Windows）

- [按顺序读取元素开始事件](xml-sax/01_read_start_events.xl)
- [从临时文件统计指定元素](xml-sax/02_count_file_elements.xl)

### RSS 1.0.0（Windows）

- [读取订阅源名称和条目标题](rss/01_read_titles.xl)
- [生成 RSS 并读回含特殊字符的标题](rss/02_build_feed.xl)

### iCalendar 1.0.0（Windows）

- [读出折行的事件标题](ical/01_read_folded_summary.xl)
- [生成事件并读回开始时间](ical/02_build_event.xl)

### Plist 1.0.0（Windows）

- [用 XML 属性列表保存配置](plist/01_read_xml_config.xl)
- [在二进制属性列表中保存 UID](plist/02_read_binary_uid.xl)

### MD4C 0.1.0（Windows）

- [将 Markdown 标题和粗体转成 HTML](md4c/01_render_markdown.xl)
- [把原生 HTML 标签当作文字渲染](md4c/02_render_raw_tag_as_text.xl)

## 网页与电子文档

先用转义和空元素规则生成 HTML 片段，再查询样式声明。接着读写站点地图和路径规则，最后生成一本小型电子书并检查导航。

### HTML5 1.0.0（Windows）

- [转义要放进 HTML 文本节点的内容](html5/01_escape_text_node.xl)
- [按空元素规则生成标签](html5/02_write_void_element.xl)

### CSS 1.0.0（Windows）

- [按选择器读取声明中的属性](css/01_read_declared_property.xl)
- [移除 CSS 注释时保留引号内的文字](css/02_keep_quoted_comment_markers.xl)

### Sitemap 1.0.0（Windows）

- [生成站点地图并读回 URL](sitemap/01_round_trip_page_url.xl)
- [用索引列出两份站点地图](sitemap/02_index_two_sitemaps.xl)
- [对照 robots.txt 的重叠路径规则](sitemap/03_compare_robots_rules.xl)

### EPUB 1.0.0（Windows）

- [生成单章 EPUB 并读回元数据](epub/01_build_one_chapter.xl)
- [在两章 EPUB 中检查导航与正文](epub/02_check_navigation_and_chapters.xl)

## 命令行与终端

### CLI 1.0.0

从一个有默认值的命令行选项开始。

- [读取命名命令行选项](cli/01_named_option.xl)
- [从参数解析结果中检测未知选项](cli/02_reject_option.xl)

### ANSI 1.0.0

从去除颜色样式开始，再计算文字实际占用的终端列数。

- [从终端样式文本提取纯文本](ansi/01_strip_style.xl)
- [计算有颜色的文字占几列](ansi/02_display_width.xl)

### Progress 1.0.0（Windows）

- [按完成的条目推进进度](progress/01_advance_work_items.xl)
- [设置宽度并渲染单行进度](progress/02_render_progress_line.xl)

### Ratatui 1.0.0（Windows）

两课使用包内百分比计算接口，结果输出为普通文本。

- [把完成比例限制到显示范围](ratatui/01_compute_a_bounded_progress_percentage.xl)
- [总数未知时显示等待状态](ratatui/02_label_progress_when_total_is_unknown.xl)

## 调度、文件变化与前台服务（Windows）

各课使用固定时间、临时文件或本进程，实例锁课可自行启动一个短时子进程。

### crontab 1.0.0

时间戳按本地日历解释。前两课使用分钟字段，第三课用日期和星期组合观察匹配与不可达的情况。

- [辨认有效的定时规则](crontab/01_validate_schedule.xl)
- [从时间戳查找下一次调度时间](crontab/02_find_next_minute.xl)
- [区分语法有效的规则和可达日期](crontab/03_distinguish_valid_and_reachable.xl)

### Watch 1.0.0

- [轮询文件的创建和删除](watch/01_poll_created_file.xl)
- [从目录事件观察同长度的文件改动](watch/02_detect_directory_change.xl)

### daemon 1.0.0

- [写入和释放前台服务的 PID 文件](daemon/01_manage_pid_file.xl)
- [在批次边界响应停止请求](daemon/02_request_cooperative_stop.xl)

### singleinstance 1.0.0

- [按名称获取并释放实例锁](singleinstance/01_hold_and_release_lock.xl)
- [让子进程观察锁冲突，再重试](singleinstance/02_retry_after_other_process_releases.xl)

### Sharedmem 1.0.0

先用两个句柄读写同一个映射，再观察读取快照。最后用随机名称在父子进程间交接数据，以子进程启动和退出安排读写顺序。

- [按名称打开映射并读取文本](sharedmem/01_read_named_mapping.xl)
- [清零映射后核对读出的快照](sharedmem/02_keep_read_snapshot.xl)
- [让子进程读取请求并写回结果](sharedmem/03_read_and_write_across_processes.xl)

## 本机状态与遥测数据（Windows）

- Procps 1.0.0：[在快照中查找当前进程](procps/01_find_current_process.xl)，[区分 RSS 读数和不可用状态](procps/02_handle_unavailable_process_memory.xl)。
- Sysinfo 1.0.0：[按字节读取系统内存容量](sysinfo/01_measure_memory_capacity.xl)。
- Prometheus 1.0.0：[格式化有标签和无标签的指标样本](prometheus/01_format_metric_samples.xl)。课例输出指标文本，可直接核对标签和数值。
- OpenTelemetry 1.0.0：[区分信号、跨度角色与状态](opentelemetry/01_describe_server_span.xl)，[生成固定种子的跟踪 ID 夹具](opentelemetry/02_make_trace_id_fixture.xl)。课例用本地数据演示包中用于表示遥测数据的辅助函数。

## 数据库

### SQLite 0.1.0（Windows）

- [打开和关闭内存数据库](sqlite/01_open_memory.xl)
- [执行查询并读取第一列](sqlite/02_read_query.xl)
- [用参数绑定向 SQLite 查询传值](sqlite/03_bind_parameter.xl)
- [提交事务，再重新打开文件读取](sqlite/04_commit_and_reopen.xl)
- [用保存点撤销事务中较晚的改动](sqlite/05_rollback_to_savepoint.xl)
- [遇到重复主键时回滚整个事务](sqlite/06_rollback_after_duplicate_key.xl)
- [按分类汇总库存](sqlite/07_group_stock_totals.xl)
- [在左连接中保留没有供应商的商品](sqlite/08_keep_rows_without_a_match.xl)
- [绑定分页查询的行数和偏移量](sqlite/09_bind_limit_and_offset.xl)

后三课使用内存数据库和固定库存数据，可以逐条核对结果。[SQLite SELECT 文档](https://www.sqlite.org/lang_select.html)

### LevelDB 2.0.0

从写入和读取开始，再区分缺键、空值和含零字节的键，最后练习控制已有数据库的打开方式。

- [在 LevelDB 中写入并按键读取](leveldb/01_put_get.xl)
- [区分 LevelDB 缺键和空值](leveldb/02_missing_and_empty.xl)
- [用中间含零字节的键区分两条记录](leveldb/03_keep_binary_keys_distinct.xl)
- [独占创建遇到已有数据库时保留原记录](leveldb/04_protect_existing_store.xl)

### RocksDB 2.0.0

先重开已有数据库，再按键删除数据、在关闭后使用已取出的值，最后读回带字段的库存记录。四课都自行清理临时数据。

- [关闭 RocksDB 后重新打开并读取数据](rocksdb/01_reopen.xl)
- [移除 RocksDB 中已有的键](rocksdb/02_remove_key.xl)
- [关闭数据库后使用调用方持有的值](rocksdb/03_keep_value_after_close.xl)
- [重开数据库并读取 JSON 库存记录](rocksdb/04_read_a_json_record.xl)

### 服务数据格式与协议字段（Windows）

以下 1.0.0 扩展包的课例在本机内存中构造和读取固定样本，只需安装相应的发行包。

- ClickHouse：[跨过 Varint 的单字节边界](clickhouse/01_cross_varint_byte_boundary.xl)，[按传输方向解释包编号](clickhouse/02_distinguish_directional_packet_ids.xl)。
- InfluxDB：[构造包含三种字段类型的数据行](influxdb/01_build_line_with_typed_fields.xl)，[转义 measurement 和标签值](influxdb/02_escape_measurement_and_tag.xl)。[InfluxDB 行协议参考](https://docs.influxdata.com/influxdb/v2/reference/syntax/line-protocol/)
- TDengine：[构造超级表和带标签的子表定义](tdengine/01_build_a_tagged_table.xl)，[构造首尾相接的时间窗口](tdengine/02_build_half_open_time_range.xl)。
- Neo4j：[从 Bolt 地址读取主机与端口](neo4j/01_read_host_and_port.xl)，[识别 Bolt 记录与执行结果](neo4j/02_label_bolt_result_messages.xl)。
- MinIO：[检查三种存储桶名称](minio/01_check_bucket_names.xl)，[拼出对象地址并识别媒体类型](minio/02_compose_an_object_address.xl)。
- LDAP：[检查简单的条目标识](ldap/01_check_simple_distinguished_names.xl)，[比较三种目录搜索范围](ldap/02_compare_search_scopes.xl)。
- SNMP：[往返 BER 对象标识符](snmp/01_round_trip_an_oid.xl)，[观察正整数 BER 编码的前导零](snmp/02_keep_positive_ber_integer.xl)。

### 记录布局与键（Windows）

- LMDB 1.0.0：[往返短文本键值记录](lmdb/01_round_trip_key_value_record.xl)，[按页面大小估算载荷用量](lmdb/02_estimate_pages_for_payload.xl)。
- FlatBuffers 1.0.0：[计算标量对齐](flatbuffers/01_align_scalar_offset.xl)，[计算虚表的字段槽偏移](flatbuffers/02_find_vtable_slot.xl)。
- etcd 1.0.0：[将短文本键写成十六进制并还原](etcd/01_round_trip_key_hex.xl)，[生成不同方案名的端点文本](etcd/02_format_endpoint_address.xl)。

这些课使用发行包已提供的记录、布局与地址辅助函数。

### Memcached 1.0.0（Windows）

直接读写内存中的协议报文，再让客户端通过本机回环与课程对端交换应答。

- [生成读取多个键的命令](memcached/01_build_multi_key_get.xl)
- [从响应读出含零字节和非 UTF-8 字节的值](memcached/02_read_binary_reply_value.xl)
- [等到 END 行后解析完整响应](memcached/03_wait_for_complete_reply.xl)
- [通过回环区分空值和缺键](memcached/04_distinguish_empty_value_on_loopback.xl)

### MySQL 2.0.0

准备独立的本机实例和测试账号。第二课还需要创建临时表的权限。[连接与运行说明](mysql/README.md)

- [执行 SELECT 并从结果读取一列](mysql/01_select_value.xl)
- [用预处理参数插入带引号的文本](mysql/02_bind_text.xl)

### MongoDB 2.0.0

准备独立的本机实例。第二课在可写测试数据库中创建并清理一个集合。[连接与运行说明](mongodb/README.md)

- [发出 ping 命令并检查应答](mongodb/01_ping.xl)
- [插入文档并按 ID 查询](mongodb/02_find_document.xl)

### PostgreSQL 2.0.0

从读取结果开始，接着练习可空参数、事务回滚和 SQLSTATE。运行条件见[本机 PostgreSQL 练习](postgresql/README.md)。

- [读取查询结果的列名和单元格](postgresql/01_read_cell.xl)
- [绑定文本和 SQL NULL](postgresql/02_bind_nullable_values.xl)
- [回滚事务并比较前后行数](postgresql/03_rollback.xl)
- [读取 SQLSTATE 并继续查询](postgresql/04_read_sqlstate.xl)

## 文本输入、向量评分与模型推理（Windows）

先估算文本长度，再用固定向量比较评分。张量课从手算形状与字节数推进到运行小型 ONNX 模型。

### 文本准备

- Tokenizers 1.0.0：[比较 UTF-8 字节、Unicode 码点和空白分段](tokenizers/01_compare_text_counts.xl)。`charCount` 在当前包返回字节数。
- SentencePiece 1.0.0：[用文本辅助函数观察空格边界](sentencepiece/01_mark_piece_boundaries.xl)。
- Embeddings 1.0.0：[读取包内模型表的维数与输入长度](embeddings/02_read_model_input_limits.xl)。

### 向量评分与分类

- Embeddings 1.0.0：[把固定向量缩放到单位长度](embeddings/01_normalize_vector.xl)。
- FAISS 1.0.0：[区分欧氏距离与余弦相似度](faiss/01_compare_distance_and_direction.xl)，[逐个评分以寻找最近候选](faiss/02_find_nearest_in_small_collection.xl)。
- HNSWlib 1.0.0：[比较两个候选与查询点的平方距离](hnswlib/01_compare_squared_distances.xl)。
- VectorDB 1.0.0：[改变搜索预算，比较包内的召回估算](vectordb/01_compare_search_budgets.xl)。
- LIBSVM 1.0.0：[比较 RBF 核得分](libsvm/01_compare_rbf_scores.xl)，[计算预测间隔的合页损失](libsvm/02_measure_hinge_loss.xl)。

### 从张量规格到实际推理

- GGML 1.0.0：[逐项应用 ReLU](ggml/01_apply_relu_to_scores.xl)。
- ncnn 1.0.0：[计算卷积和池化的输出宽度](ncnn/01_follow_image_width.xl)。
- MNN 1.0.0：[估算卷积的运算量](mnn/01_estimate_convolution_operations.xl)。
- OpenVINO 1.0.0：[比较两种精度的张量字节数](openvino/01_compare_tensor_byte_counts.xl)。
- ONNX Runtime 0.1.0：[查看模型接口、执行推理并修正形状](onnxruntime/README.md)。

### 图像、文字与局部特征

CLIP 1.0.0 的三课依次读取模型表、比较固定向量的方向并查看预处理次序。

- [从包内目录读模型和向量维度](clip/01_compare_embedding_sizes_in_the_catalog.xl)
- [比较同向与正交的短向量](clip/02_compare_integer_vector_directions.xl)
- [查询图像缩放、裁切和归一化名称](clip/03_read_preprocessing_step_names.xl)

DINOv3、RapidOCR 和 XFeat 的课例从已知像素与坐标出发，逐步观察实际推理、识别输出、几何定位和运行状态。[图像推理、文字识别与局部特征](rapidocr/README.md)

### 生成参数与语音时间轴

Llama 1.0.0 用固定分数练习采样规则和评价指标。

- [用同一温度缩放两个固定 logit](llama/01_scale_two_logits_with_temperature.xl)
- [找出累积概率达到阈值的最后一个位置](llama/02_find_the_last_index_in_a_top_p_prefix.xl)
- [把平均负对数似然换算为困惑度](llama/03_turn_average_loss_into_perplexity.xl)

Whisper 1.0.0 从语音片段的显示时间以及识别任务的选项入手。

- [把跨分钟的音频片段格式化为时间戳](whisper/01_format_a_segment_crossing_a_minute.xl)
- [读取语音语言与任务选项名称](whisper/02_label_language_and_task_options.xl)

### 坐标、结果与本地工具（Windows）

[坐标、结果与本地工具](xbot/README.md)从 XBot 的数据对象和 OP 的本机状态入手，再用 XBot Agent 练习调用参数、返回消息和执行记录。

## 连接与协议

### HTTP 扩展

[跟着 HTTP 扩展路线](xhttp/README.md)学习 URL、查询参数、正文与表单，最后在本机收发一次 HTTP 请求。

### 云 API 的离线处理（Windows）

[云 API 查询、签名预览与响应](volc-core/README.md)从查询编码推进到云手机响应和 STS 临时凭证字段。课例使用固定占位值与响应样本。

### xmail 1.0.0（Windows）

[邮件正文与本机协议](xmail/README.md)先构造和解析 MIME，再用课堂对端练习 SMTP 点号转义、POP3 多行响应和 IMAP 分块读取。

### Redis 1.0.0

从请求和应答的字节格式开始。最后一课用本机回环和课程内的对端收发二进制数据。

- [把 Redis 的 PING 命令编码成 RESP](redis/01_encode_ping.xl)
- [从 RESP 应答读取一个整数](redis/02_decode_integer.xl)
- [区分空正文和空值应答](redis/03_distinguish_empty_and_null_bulk.xl)
- [通过回环收发含零字节的 RESP 数据](redis/04_echo_binary_bytes_on_loopback.xl)

### RabbitMQ 2.0.0

使用独立的本机消息代理，先看空队列，再发布、读取并确认一条消息。运行条件见[本机消息队列练习](rabbitmq/README.md)。

- [声明独占队列并识别空结果](rabbitmq/01_empty_queue.xl)
- [发布、读取并确认一条消息](rabbitmq/02_publish_and_ack.xl)

### 串口 1.0.0

串口回环提供自足的读写练习。实际设备连接有独立的前置和清理条件。

- [通过串口回环收发文本](serial/01_loopback_text.xl)
- [在串口数据中保留零字节](serial/02_loopback_bytes.xl)

### 设备状态与描述符（Windows）

[GPIO 与 USB 的模拟设备](gpio/README.md)从引脚生命周期和电平，推进到设备标识、查找和 USB 描述符请求。

## 报文构造与解析（Windows）

先在内存里往返验证报文。MQTT 的最后一课在本机随机端口交换发布和确认帧，使用自建的两个 TCP 端点。

- Canbus 1.0.0：[从标准表示读回标识符和数据](canbus/01_round_trip_standard_fields.xl)，[比较标准与扩展标识符](canbus/02_compare_identifier_widths.xl)。
- Modbus 1.0.0：[构造只读寄存器请求](modbus/01_build_read_only_request.xl)，[读出寄存器值](modbus/02_decode_register_response.xl)，[识别异常码](modbus/03_read_exception_code.xl)。
- CoAP 1.0.0：[构造单路径段 GET](coap/01_encode_get_path.xl)，[读取确认应答的头部](coap/02_read_response_header.xl)。
- MQTT 1.0.0：[读回二进制发布帧的字段](mqtt/01_read_binary_publish_fields.xl)，[从前缀决定帧长度](mqtt/02_measure_frame_from_prefix.xl)，[在回环连接确认一次发布](mqtt/03_acknowledge_publish_on_loopback.xl)。
- FIX 1.0.0：[构造和读取心跳字段](fix/01_build_heartbeat_fields.xl)，[校验被改动的消息](fix/02_detect_checksum_mismatch.xl)。
- NTP 1.0.0：[读取请求的版本和模式](ntp/01_read_client_header_bits.xl)，[将应答时间戳换算为 Unix 秒](ntp/02_convert_transmit_timestamp.xl)。
- DNS 1.0.0：[编码名称的标签](dns/01_encode_name_labels.xl)，[检查点分名称](dns/02_check_dotted_name.xl)。

CoAP 课例使用单段路径。当前发行包对多段路径不断增加选项编号，规范要求后续 Uri-Path 仍用同一编号。[RFC 7252 §3.1](https://www.rfc-editor.org/rfc/rfc7252.html#section-3.1)

### 固定首部与本机协议交换

[从固定首部到本机协议交换](pcap/README.md)从 PCAP 的标记、以太网、IPv4 和 TCP 首部开始，逐步读 FTP 应答和 RTMP 事件，再练习 SOCKS5 回环报文与 XSSH 增量解析。

### 消息分帧与服务发现

用固定文本练习包内的消息和发现报文辅助接口。各课在内存中构造或读取数据。

- Nanomsg 1.0.0：[读回请求与应答的类型和正文](nanomsg/01_read_request_and_reply_fields.xl)，[构造进程内与 TCP 地址](nanomsg/02_compare_transport_addresses.xl)。
- ZeroMQ 1.0.0：[读取短帧的字节长度](zeromq/01_read_short_frame_size.xl)，[用长度和 MORE 标志拆分两帧](zeromq/02_split_two_short_frames.xl)。
- ENet 1.0.0：[按大端序读取头字段](enet/01_read_header_words.xl)，[区分两种发送命令](enet/02_compare_send_commands.xl)。
- NSQ 1.0.0：[验证主题和订阅通道名](nsq/01_validate_topic_and_channel.xl)，[检查当前包的消息标识符格式](nsq/02_check_message_identifier.xl)。
- mDNS 1.0.0：[往返读取服务名标签](mdns/01_round_trip_service_labels.xl)，[核对 PTR 查询的长度](mdns/02_estimate_ptr_question_size.xl)。`buildQuery` 返回字节数。
- UPnP 1.0.0：[查看 SSDP 请求的搜索目标](upnp/01_read_ssdp_search_target.xl)，[从固定应答读取设备位置](upnp/02_read_simulated_discovery_reply.xl)。

## 颜色与图像

先读颜色和像素，再编码、缩放或比较小图。输入由程序生成，需要磁盘文件的课程会清理临时目录。

### Color 1.0.0（Windows）

- [展开短写颜色并读取蓝色分量](color/01_normalize_hex.xl)
- [比较两种文字颜色的对比度](color/02_choose_text_color.xl)

### stb_image 0.1.0（Windows）

- [解码小图并读取像素](stb-image/01_decode_pixels.xl)
- [解码时请求 alpha 分量](stb-image/02_request_alpha.xl)

### stb_image_write 0.1.0（Windows）

- [在内存中把像素编码为 PNG](stb-image-write/01_encode_png.xl)
- [写入 BMP 文件并读取文件签名](stb-image-write/02_write_bmp_file.xl)

### stb_image_resize2 0.1.0（Windows）

- [把灰度图缩为一个像素](stb-image-resize2/01_resize_grayscale.xl)
- [按行跨度跳过填充字节](stb-image-resize2/02_skip_row_padding.xl)

### ImageHash 0.1.0（Windows）

- [为生成的小图计算感知指纹](imagehash/01_hash_generated_image.xl)
- [比较两张方向相反的渐变图](imagehash/02_compare_gradients.xl)

### OpenCV 0.1.0（Windows）

需要随包提供的 Windows 桥接 DLL。[运行条件](opencv/README.md)

- [转为灰度并比较通道数](opencv/01_grayscale_channels.xl)
- [缩放小图并对照前后尺寸](opencv/02_resize_image.xl)

## 二维码与条码（Windows）

先查看编码后得到的模块，再把它们写到 SVG。两个写文件范例的命令都接收一个尚不存在的输出路径。

- QR 1.0.0：[读取版本与模块矩阵边长](qr/01_measure_module_matrix.xl)，[比较纠错级别需要的版本](qr/02_compare_correction_levels.xl)，[写出带静区和比例的 SVG](qr/03_write_scaled_svg.xl)。
- Barcode 1.0.0：[计算并核对 EAN-13 校验位](barcode/01_check_ean13_checksum.xl)，[读取起始保护条](barcode/02_read_ean13_guard_pattern.xl)，[写出可调整条高的 UPC-A SVG](barcode/03_write_upc_svg.xl)。

## 字体与版面尺寸（Windows）

- stb_truetype 0.1.0：[把字形前进量换算成像素](stb_truetype/01_measure_glyph_advance.xl)，[在终端查看栅格化字形](stb_truetype/02_print_glyph_mask.xl)，[判断字体是否覆盖某个码点](stb_truetype/03_check_font_coverage.xl)。
- FreeType 1.0.0：[把字号换算成像素](freetype/01_convert_point_size_to_pixels.xl)。
- HarfBuzz 1.0.0：[累加已经测得的字形前进量](harfbuzz/01_sum_measured_advances.xl)。
- PDF 1.0.0：[把点数换算成毫米](pdf/01_convert_points_to_millimeters.xl)。
- PDFium 1.0.0：[按目标 DPI 估算页面像素宽度](pdfium/01_estimate_page_pixel_width.xl)。
- PPTX 1.0.0：[把形状位置从 EMU 换算成毫米和厘米](pptx/01_convert_shape_position.xl)。

字形课使用包内的 `test/assets/DejaVuSans-test.ttf` 子集和同目录许可。从发行目录运行时，编译器按所在目录找到该字体。单独运行 AOT 程序时，将这两个文件随程序放在同级的 `extlibs/stb_truetype/test/assets/` 下。FreeType、HarfBuzz、PDF、PDFium 和 PPTX 课例使用当前包公开的度量与换算接口。

## 图形与界面

### XGE 3.0.0

先用 CPU 练习路径、场景、SVG 文档和像素，再过渡到帧回调和真正的绘制。前四组无需窗口、GPU 或外部资源。

#### 路径、坐标和边界

- [创建二维路径并释放形状](xge/01_create_shape.xl)
- [复制形状后单独修改副本](xge/02_clone_shape.xl)
- [先缩放再平移二维坐标，并用逆矩阵还原](xge/06_scale_then_translate.xl)
- [导出 SVG 路径并用几何边界验证往返](xge/07_round_trip_svg_path.xl)
- [从边界读出矩形原点与大小](xge/08_measure_rectangle_bounds.xl)
- [比较外接矩形和实际三角形的命中](xge/09_test_a_point_inside_a_triangle.xl)

#### 场景、快照与批次

- [关闭场景后读取命中的形状](xge/10_keep_hit_after_closing_scene.xl)
- [用父场景坐标查询平移后的形状](xge/11_pick_using_scene_coordinates.xl)
- [按深度优先顺序访问嵌套场景](xge/12_visit_shapes_in_nested_scenes.xl)
- [从路径快照读取顶点](xge/13_read_path_points_from_snapshot.xl)
- [形状编辑后读取原先的虚线样式](xge/14_read_dash_snapshot_after_edit.xl)
- [观察批次中每个矩形生成的三角形](xge/21_count_prepared_rectangles_as_triangles.xl)

#### SVG 文档

- [分别读取画布与内容边界](xge/15_compare_svg_canvas_and_content.xl)
- [修改 SVG 副本的画布尺寸](xge/16_resize_an_svg_copy.xl)
- [按名称移动单个 SVG 元素](xge/17_move_one_named_svg_element.xl)

画布定义图形可以展示的区域，内容边界描述已绘制元素占据的范围。关系还会受 SVG 的坐标系统和 `viewBox` 影响。[W3C SVG 坐标系统与边界框](https://www.w3.org/TR/SVG/coords.html)

#### PNG 与像素

- [读取内存中 PNG 的尺寸](xge/18_read_png_dimensions_in_memory.xl)
- [关闭图像后读取像素副本](xge/19_keep_decoded_pixels_after_close.xl)
- [预乘半透明像素的颜色分量](xge/20_premultiply_pixel_channels.xl)

#### 帧回调、窗口状态与纹理

- [手动派发两次帧回调](xge/22_dispatch_two_frames_by_hand.xl)
- [替换当前的帧回调](xge/23_replace_a_frame_callback.xl)
- [修改标题并比较两次读回的字符串](xge/24_keep_a_title_snapshot.xl)
- [在初始化前读取后端与 EGL 编译能力](xge/25_query_render_backend_capabilities.xl)
- [只更新纹理中的一个像素](xge/26_replace_one_texture_pixel.xl)
- [关闭原引用后读取共享纹理](xge/27_keep_a_shared_texture.xl)

这六课无需打开窗口。后端课的输出取自本地发行包。EGL 的编译能力与机器上的驱动支持是两项独立的条件。[Khronos EGL 资料](https://www.khronos.org/egl)

#### 桌面绘制与离屏目标

- [绘制一帧并退出窗口](xge/29_draw_one_desktop_frame.xl)
- [清除离屏目标后读回像素](xge/30_read_clear_color_from_a_target.xl)
- [在两像素目标里只画左侧像素](xge/31_draw_into_one_target_pixel.xl)
- [把小纹理画进离屏目标](xge/32_draw_a_texture_into_a_target.xl)
- [使用隐藏上下文清除离屏目标](xge/28_clear_without_a_visible_window.xl)（Windows，需支持 OpenGL 3.3 核心上下文）

前四课需要可用的桌面图形后端，窗口会自动退出。Linux 的 XGE 发行包可通过桌面窗口创建渲染环境，再绘制到离屏目标。Linux 发行包当前未启用 EGL；在无桌面环境下使用带 GLX、Mesa 的 Xvfb 可验收桌面课程。[Mesa 软件渲染环境变量](https://docs.mesa3d.org/envvars.html)

从仓库根目录启用渲染课验收。用 `--lesson` 选择一课，可重复指定。

```powershell
python -X utf8 tools/check_learning_examples.py --runtime release/win_x64 --aot --with-graphics --lesson extlibs/xge/28_clear_without_a_visible_window.xl
```

```sh
xvfb-run -a -s '-screen 0 800x600x24' env LIBGL_ALWAYS_SOFTWARE=1 python3 -X utf8 tools/check_learning_examples.py --runtime release/linux_x64 --aot --with-graphics --lesson extlibs/xge/30_read_clear_color_from_a_target.xl
```

#### 输入队列与动作

这些课程在进程内提供固定事件或采样值，无需窗口、系统输入法或实际手柄。

- [按顺序读取按键和松键事件](xge/33_read_key_events_in_order.xl)
- [扩大缓冲区后重读输入法组合文本](xge/34_retry_an_ime_read_with_more_space.xl)
- [沿 UTF-8 字节偏移读取码点](xge/35_step_through_utf8_byte_offsets.xl)
- [区分动作的按下、持续按住与释放](xge/36_track_action_press_hold_release.xl)
- [为模拟摇杆输入设置死区](xge/37_ignore_small_analog_motion.xl)
- [读回模拟手柄的按键和轴](xge/43_read_simulated_gamepad_state.xl)

输入法课按 UTF-8 字节数分配缓冲区。一个 Unicode 码点可以占多个字节，偏移也随编码长度变化。[Unicode UTF-8 说明](https://www.unicode.org/faq/utf_bom.html)

#### 触点与拖放

- [复制触点记录后独立修改副本](xge/38_copy_a_touch_record.xl)
- [把宿主触点换算为帧缓冲像素](xge/39_scale_host_touch_coordinates.xl)
- [触点顺序改变后继续按 ID 查找](xge/40_follow_a_touch_by_id.xl)
- [按拖放数据的媒体类型决定是否接受](xge/41_accept_dragged_plain_text.xl)
- [只选择拖放源允许的操作](xge/42_honor_allowed_drag_effects.xl)

#### 场景、诊断与宿主回调

- [打开菜单时暂停原场景，关闭后继续](xge/44_pause_a_scene_while_menu_is_open.xl)
- [在回调结束后读取已复制的诊断](xge/45_keep_an_error_message_after_callback.xl)
- [从内存资源提供者读取含零字节的数据](xge/46_read_bytes_from_a_resource_provider.xl)
- [检查帧请求是否交给宿主回调](xge/47_request_a_frame_from_a_host.xl)
- [改变设备像素比并读回帧缓冲尺寸](xge/48_resize_a_host_canvas.xl)

#### 粒子曲线与发射定义

- [用两个关键帧比较线性和阶梯插值](xge/49_sample_linear_and_step_curves.xl)
- [为空曲线提供默认值](xge/50_fall_back_when_a_curve_is_empty.xl)
- [在粒子寿命中途采样渐变颜色](xge/51_sample_the_middle_of_a_gradient.xl)
- [在一份定义中保存两个发射器的参数](xge/52_keep_emitter_values_in_a_definition.xl)
- [通过 JSON 保存并重新读取发射参数](xge/53_round_trip_emission_settings_as_json.xl)
- [读取无效粒子定义留下的诊断](xge/54_capture_invalid_definition_diagnostics.xl)

#### 粒子模拟与绘制

先核对发射容量、固定步和生命周期，再接入碰撞和绘制。前七节只用 CPU。最后一节需要[桌面图形后端](#桌面绘制与离屏目标)，通过 `--with-graphics` 加入验收。[Godot 的粒子概念与固定帧率说明](https://docs.godotengine.org/en/stable/tutorials/2d/particle_systems_2d.html)

- [让单次发射遵守发射器的容量](xge/55_bound_a_manual_particle_burst.xl)
- [把两次半步累积成一次模拟步](xge/56_accumulate_time_to_a_fixed_step.xl)
- [确认暂停不推进粒子年龄，恢复后继续](xge/57_pause_particle_age_and_resume.xl)
- [从队列读取粒子出生和到期事件](xge/58_poll_birth_and_expiry_events.xl)
- [求粒子移动线段上的平面接触点](xge/59_find_where_a_particle_crosses_a_plane.xl)
- [把碰撞查询接到粒子世界并读取事件](xge/60_remove_a_particle_on_collision.xl)
- [用同一份定义在两个位置启动效果](xge/62_play_two_effects_from_one_definition.xl)
- [绘制一颗粒子，分别读回背景与中心像素](xge/61_read_back_a_rendered_particle.xl)

[XGE 原版范例对照](xge/legacy-topics.md)

### XGE3D 3.0.0

先读变换与投影矩阵，再沿场景层级和相机射线理解坐标。最后用 CPU 查询射线命中，无需窗口或 GPU。

- [把位移写入三维变换矩阵](xge3d/01_translation_matrix.xl)
- [从正交投影矩阵读出宽度缩放](xge3d/02_orthographic_scale.xl)
- [在大世界坐标中保留微小偏移](xge3d/03_preserve_small_world_offset.xl)
- [从屏幕中心得到相机射线](xge3d/04_trace_ray_from_screen_center.xl)
- [修改父节点并观察子节点的世界位置](xge3d/05_move_a_scene_parent.xl)
- [用最大距离区分射线命中和未命中](xge3d/06_limit_ray_distance.xl)
- [从场景碰撞查询取出最近节点](xge3d/07_pick_nearest_scene_collider.xl)

#### 三维粒子

- [读取容量不足时的计数](xge3d/08_count_particles_dropped_at_capacity.xl)
- [让现有粒子到期，并暂停自动补发](xge3d/09_drain_particles_without_replenishing.xl)
- [关闭模拟后读取公告板快照的坐标和宽度](xge3d/10_read_geometry_from_a_billboard_snapshot.xl)

三节课使用启用三维粒子的 XGE3D 发行包，在 CPU 上运行，无需图形设备。最后一课取得可交给渲染器的几何数据。

[XGE3D 原版范例对照](xge3d/legacy-topics.md)

### XUI 3.0.0

先在无窗口环境操作图形路径，再建立控件树、执行布局并派发指针事件。最后练习测量回调与回调快照。课例禁用系统字体，无需显示设备。首次运行需要编译绑定，本地验收中耗时数分钟。

- [在无窗口的 XUI 中构建路径](xui/01_headless_path.xl)
- [读取控件的局部坐标和视口坐标](xui/02_read_widget_world_position.xl)
- [按固定高度和间距排列一列控件](xui/03_lay_out_a_column.xl)
- [把指针事件派发给按钮并读取条目编号](xui/04_route_button_click.xl)
- [用测量回调计算受宽度约束的内容大小](xui/05_measure_with_a_constraint.xl)
- [关闭原控件后为目标控件安装回调快照](xui/06_reuse_measurement_callback.xl)

[XUI 代码编辑器的文档、选区与批处理](xui/code-editor/README.md)从 UTF-8 字节范围与选区开始，逐步练习撤销、查找、两文档提交、后台准备、折叠和诊断。

[XUI 原版范例对照](xui/legacy-topics.md)

### 布局与宿主数据（Windows）

这些课程练习当前发行包对布局、属性和宿主文本提供的辅助函数。运行结果可直接从终端核对。

- ImGui 1.0.0。[比较两种拖动方向的矩形面积](imgui/01_compare_forward_and_reverse_drag_area.xl)，[限制透明度数值](imgui/02_clamp_an_opacity_setting.xl)。
- Sciter 1.0.0。[观察像素辅助函数读取的整数前缀](sciter/01_read_only_the_leading_integer.xl)，[组成两条显示声明](sciter/02_build_two_display_declarations.xl)。
- WebView 1.0.0。[观察 URL 前缀检查](webview/01_compare_url_prefix_checks.xl)，[构造脚本文本](webview/02_build_a_script_reference_as_text.xl)。两课读取辅助函数结果，无需加载页面。
- GLAD 1.0.0。[计算交错顶点的字节宽度](glad/01_calculate_interleaved_vertex_stride.xl)，[辨认类型表缺失编号](glad/02_distinguish_an_unknown_type_id.xl)。[OpenGL 顶点属性规范](https://registry.khronos.org/OpenGL/specs/gl/glspec46.core.pdf)
- clipboard 0.1.0。[按编号查询标准剪贴板格式名](clipboard/01_label_known_clipboard_formats.xl)。程序只用固定编号查表。[Windows 标准剪贴板格式](https://learn.microsoft.com/en-us/windows/win32/dataxchg/standard-clipboard-formats)

### Windows UI Automation

[Windows 测试窗口与控件定位](uia/README.md)依次介绍元素值、组合条件、复选框，以及带窗口范围的 `ui.auto` 定位器。课程各自创建、查找并关闭自己的测试窗口。默认验收会列出桌面前置条件，用 `--with-graphics` 启用。

### XGE 旧扩展包导入状态（Windows）

随发行版提供的 `xge_shape_ex` 2.0.0 依赖 `_xge_native` 2.0.0 ABI 1，当前安装的是 `_xge_native` 3.0.0 ABI 2。导入旧扩展时，编译器报告包依赖版本不匹配。同一发行目录已验收的形状和 SVG 课可以从 [XGE 3.0.0 课程](#xge-300)进入。

## 音频数据与格式

### XGE 3.0.0

用程序生成短 PCM WAV，逐步验证解码结果。三个课例都使用 CPU 音频解码，无需音频设备。

- [在内存中解码 WAV，读取声道、帧数和样本](xge/03_decode_pcm_wave_in_memory.xl)
- [写出 WAV，再从磁盘读回来解码](xge/04_write_and_read_pcm_wave.xl)
- [以解码后的字节数限制资源开销](xge/05_limit_decoded_audio_size.xl)

[XGE 原版音频范例对照](xge/legacy-topics.md#音频)

### 音频参数与元数据（Windows）

以下课例使用发行包的查询、换算和校验接口。

- Libsndfile 1.0.0：[按扩展名查询容器](libsndfile/01_identify_format_from_extension.xl)，[拆分容器和样本格式码](libsndfile/02_split_container_and_sample_format.xl)。
- Opus 1.0.0：[在 48 kHz 下读取帧时长](opus/01_read_frame_duration.xl)，[根据码率估算单帧字节预算](opus/02_estimate_frame_byte_budget.xl)。
- PortAudio 1.0.0：[按帧数计算缓冲区字节数](portaudio/01_count_frame_bytes.xl)，[查询采样率表](portaudio/02_check_sample_rate_table.xl)。
- SoX 1.0.0：[验证十分之一分贝表示的增益](sox/01_check_gain_parameter_range.xl)，[为双声道数据加上声道名称](sox/02_label_stereo_measurements.xl)。
- TagLib 1.0.0：[读取 ID3 字段的显示名称](taglib/01_label_common_id3_fields.xl)，[检查 ISRC 文本的形状](taglib/02_check_isrc_text_shape.xl)。

## 压缩与归档

先压缩一段文本或二进制数据，再练习分块、成员边界、截断和输出上限。最后用 ZIP 或 TAR 打包多个带路径的条目。TAR 课把完整归档再压成 gzip 文件。

### Zstd 1.0.0（Windows）

- [压缩一个 Buffer 并验证解压结果](zstd/01_round_trip.xl)

### Gzip 1.0.0（Windows）

- [在内存中压缩并读回文本](gzip/01_round_trip_text.xl)
- [在临时目录压缩并解压文件](gzip/02_file_round_trip.xl)

### Brotli 1.0.0（Windows）

- [压缩并还原含零字节的数据](brotli/01_round_trip_bytes.xl)
- [限制解压后的输出大小](brotli/02_limit_output.xl)

### Bz2 1.0.0（Windows）

- [压缩并还原 UTF-8 文本](bz2/01_round_trip_utf8.xl)
- [拼接两个独立压缩成员并一起解码](bz2/02_join_compressed_members.xl)

### LZ4 1.0.0（Windows）

- [从 LZ4 帧恢复带零字节的原数据](lz4/01_restore_binary_bytes.xl)
- [分段输入并收集完整压缩帧](lz4/02_drain_compressed_chunks.xl)

### LZMA 1.0.0（Windows）

- [暂存分段输入并生成 XZ 流](lzma/01_encode_buffered_xz.xl)
- [为 XZ 解压结果设字节上限](lzma/02_bound_restored_bytes.xl)

### Miniz 1.0.0（Windows）

- [读取 zlib 头并还原文本](miniz/01_read_zlib_header.xl)
- [拒绝缺少尾部校验字节的 zlib 流](miniz/02_reject_short_stream.xl)

### Snappy 1.0.0（Windows）

- [观察 Snappy 流标识并恢复原文](snappy/01_read_stream_identifier.xl)
- [把流标识分成两段再解码](snappy/02_decode_split_input.xl)

### ZIP 1.0.0（Windows）

- [在内存中创建并读回 ZIP 归档](zip/01_in_memory_archive.xl)
- [按归档内的路径查找条目](zip/02_find_entry.xl)

### TAR 1.0.0（Windows）

- [顺序读取归档内的路径与内容](tar/01_read_named_entries.xl)
- [保存压缩归档并从中查找一项](tar/02_read_compressed_archive.xl)

## 校验、散列与认证（Windows）

先用小样本比较校验值和散列表示，再练习分块计算、限制文件输入和核对认证结果。课例使用临时文件或内存数据。

### 校验与散列表

- CRC32 1.0.0：[核对文件和内存的校验值](crc32/01_compare_file_and_memory.xl)，[读取中间校验值后继续追加](crc32/02_read_incremental_checksum.xl)。
- Murmur3 1.0.0：[比较整数和小端十六进制表示](murmur3/01_compare_digest_representations.xl)，[从同一前缀分出两个散列状态](murmur3/02_share_hash_prefix.xl)，[由进度回调取消文件散列](murmur3/03_cancel_file_hash.xl)。
- xxHash 1.0.0：[改变种子](xxhash/01_change_noncryptographic_seed.xl)，[比较 XXH3 的输出位宽](xxhash/02_compare_xxh3_widths.xl)。
- MD5 1.0.0：[核对旧清单中的 MD5 值](md5/01_compare_legacy_file_digest.xl)。

### 摘要长度与文件输入

- BLAKE2 1.0.0：[在计算 BLAKE2b 时指定摘要长度](blake2/01_choose_digest_size.xl)。
- BLAKE3 1.0.0：[从同一状态读取不同长度的输出](blake3/01_read_variable_output.xl)。
- SHA3 1.0.0：[读取固定宽度的 SHA3 摘要](sha3/01_choose_sha3_width.xl)，[为 SHAKE128 选择输出字节数](sha3/02_choose_shake_output_length.xl)，[限制文件散列的输入大小](sha3/03_bound_file_hash_input.xl)。

### 密钥和密码记录

- BLAKE2 1.0.0：[用带密钥的 BLAKE2b 核对认证标签](blake2/02_check_keyed_tag.xl)。
- BLAKE3 1.0.0：[给不同用途设置各自的派生上下文](blake3/02_derive_with_context.xl)。
- SipHash128 1.0.0：[分块计算含零字节的带密钥散列](siphash128/01_hash_binary_in_chunks.xl)。
- Argon2 2.0.0：[验证密码记录](argon2/01_verify_password_record.xl)，[检查旧记录的参数是否需要更新](argon2/02_check_record_parameters.xl)。

### 凭据字段与本地存储

从 PKCS 的 DER 编码和 Passkey 的字段入手，再用 RFC 测试向量核对 TOTP。Vault 课准备离线请求，XACME 课在临时目录和内存里练习账号记录与 DNS 回调。[DER 编码、认证数据与账号存储](xacme/README.md)

## 查找、缓存与统计

先按键或区域查找数据，再学习缓存淘汰、分片路由和统计汇总。

### LRU 1.0.0（Windows）

- [读出缓存命中值与缺失默认值](lru/01_read_cached_value.xl)
- [观察缓存保留最近访问的项](lru/02_keep_recent_entry.xl)

### SkipList 1.0.0（Windows）

- [按键顺序遍历跳表](skiplist/01_ordered_keys.xl)
- [取出两个键之间的记录](skiplist/02_read_range.xl)

### RTree 1.0.0（Windows）

- [查询与矩形区域相交的记录](rtree/01_search_area.xl)
- [比较边界相接与留有间隙](rtree/02_touching_edges.xl)

### 一致性哈希 1.0.0（Windows）

- [为同一个键查找负责节点](consistent-hash/01_route_key.xl)
- [新增节点后找出改变路由的键](consistent-hash/02_add_node.xl)

### HyperLogLog 1.0.0（Windows）

- [比较输入次数和去重估计值](hyperloglog/01_estimate_unique.xl)
- [合并包含重复元素的计数](hyperloglog/02_merge_estimates.xl)

### Statistics 1.0.0（Windows）

- [比较平均数和中位数](statistics/01_mean_and_median.xl)
- [读取一组有序样本的分位值](statistics/02_read_percentiles.xl)

## 集合、空间网格与图

先用整数集合查编号、求交集，再用概率过滤器筛查候选并核对原始记录。空间部分练网格精度与边界，图部分从按边数选路走到按权重计算代价。

### Roaring 1.0.0（Windows）

- [保存稀疏整数编号](roaring/01_store_sparse_ids.xl)
- [求两个整数集合的交集](roaring/02_intersect_id_sets.xl)

### Bloom 1.0.0（Windows）

- [用过滤器排除不在集合中的键](bloom/01_screen_missing_keys.xl)
- [用精确记录核对一次误判](bloom/02_confirm_a_filter_hit.xl)

### Cuckoo 1.0.0（Windows）

- [插入条目并检查指纹命中](cuckoo/01_record_filter_entries.xl)
- [确认键已登记后再删除](cuckoo/02_remove_known_key.xl)

### Geohash 1.0.0（Windows）

- [比较同一点的粗网格和细网格](geohash/01_compare_grid_precision.xl)
- [查找经度边界另一侧的网格](geohash/02_step_across_antimeridian.xl)

### Graph 1.0.0（Windows）

- [找出用边最少的路径](graph/01_find_fewest_hops.xl)
- [按边权重求最小代价](graph/02_compare_weighted_routes.xl)

## 单位与数值计算（Windows）

- Units 1.0.0：[对照 KiB 与 kB](units/01_compare_binary_and_decimal_sizes.xl)，[把混合时间单位换算成秒](units/02_parse_deadline_duration.xl)。
- Linalg 1.0.0：[把二维向量转换为单位方向](linalg/01_normalize_direction.xl)，[验证二阶矩阵的逆](linalg/02_invert_two_by_two_matrix.xl)，[处理奇异矩阵](linalg/03_handle_singular_matrix.xl)。
- FloatEnv 1.0.0：[恢复线程的舍入模式](floatEnv/01_restore_rounding_mode.xl)，[保存、清除并恢复浮点标志](floatEnv/02_hold_and_restore_flags.xl)。
- DataFrame 1.0.0：[比较均值与中位数](dataframe/01_compare_mean_and_median.xl)。
- pkg.math 1.0.0：[用完整包名调用函数并观察默认参数](pkg.math/01_call_dotted_package.xl)。

## 本地化与文本

### Unicode 计数（Windows）

- ICU 1.0.0：[读取单个有效码点的 UTF-8 编码宽度](icu/01_read_utf8_scalar_width.xl)。
- Jieba 1.0.0：[对照一段有效 UTF-8 文本的码点数和字节数](jieba/01_count_code_points_in_utf8.xl)。当前发行包公开码点计数和分词相关的名称查询。

从生成文字辅助键、判断输入语言开始，再练习界面翻译、金额显示和字幕时间轴。

### Pinyin 1.0.0（Windows）

- [转写并保留字表外的文字](pinyin/01_keep_unmapped_text.xl)
- [按拼音首字母查找固定标签](pinyin/02_match_initials.xl)

### Langdetect 1.0.0（Windows）

- [从文字线索推断语言代码](langdetect/01_identify_message.xl)
- [将无法确认语言的消息送去复核](langdetect/02_review_unknown_language.xl)

### Gettext 1.0.0（Windows）

- [查询译文并在缺失时显示原文](gettext/01_translate_or_fall_back.xl)
- [用上下文区分同一个原文的译法](gettext/02_translate_by_context.xl)

### Money 1.0.0（Windows）

- [按币种显示最小单位金额](money/01_format_minor_units.xl)
- [用整数比例计算折扣金额](money/02_scale_minor_units.xl)

### SRT 1.0.0（Windows）

- [读取字幕的起止时间和正文](srt/01_read_cue.xl)
- [把字幕的起止时间一起延后](srt/02_delay_timestamps.xl)

## 文本检索与整理

### XRegex 1.0.0（Windows）

- [依次读取多处匹配的捕获组](xregex/01_read_repeated_captures.xl)
- [用回调决定每处匹配的替换文本](xregex/02_replace_with_match_callback.xl)
- [用模式集合找出命中的规则编号](xregex/03_classify_with_pattern_set.xl)

先练词表的精确查找和前缀计数，再从文本中定位多个关键词、从候选中找近似项。需要整理原始输入时，可以生成可读标签或检查字节编码。

### Trie 1.0.0（Windows）

- [区分查整词和查前缀](trie/01_check_word_and_prefix.xl)
- [删除一个词后重新计算前缀词数](trie/02_update_prefix_count.xl)

### aho_corasick 1.0.0（Windows）

- [定位多个关键词的字节区间](aho-corasick/01_find_keyword_offsets.xl)
- [在跨分块的文本中继续匹配](aho-corasick/02_scan_across_chunks.xl)

### Fuzzy 1.0.0（Windows）

- [用编辑距离衡量拼写差异](fuzzy/01_compare_edit_distance.xl)
- [从多行候选中选出最匹配的标签](fuzzy/02_rank_candidate_labels.xl)

### Slugify 1.0.0（Windows）

- [把标题转换为可读标签](slugify/01_make_readable_label.xl)
- [用已有编号区分同标签的记录](slugify/02_keep_distinct_record_keys.xl)

### Chardet 1.0.0（Windows）

- [用原始字节猜测编码](chardet/01_detect_text_encoding.xl)
- [分别检查 BOM 和 UTF-8 合法性](chardet/02_check_bom_and_content.xl)
