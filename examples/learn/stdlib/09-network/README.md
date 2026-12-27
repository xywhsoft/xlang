# 网络地址与本机通信

可以先用纸笔写下 `127.0.0.1:8080`，区分前面的地址和末尾的端口。先学会读取这个值，再练习列表、工作线程和本机通信。学习路径按本页顺序排列。

## 一个端点

先修改端口号，看看地址部分是否改变。前三课只创建和读取值，不会开始监听或建立连接。

- [把 IPv4 地址与端口分开读取](07_numeric_ip.xl)
- [对照 IPv4 和 IPv6 回环地址](08_loopback_families.xl)
- [读取显式端口或采用默认端口](09_parse_endpoint.xl)
- [更换端口时保留原来的端点](10_port_copy.xl)
- [比较相同地址上的端口顺序](11_order_endpoints.xl)
- [在设置端口时处理超出范围的值](12_port_range.xl)

## 地址的范围与表示

第 13 课解释后续实验为什么选用回环。第一次阅读可以先跳到[地址列表](#地址列表)，需要处理 IPv6 或二进制地址时再看后面的例子。

- [区分未指定地址和回环地址](13_unspecified_address.xl)
- [辨认私有地址、链路本地地址和组播地址](14_address_categories.xl)
- [检查地址字节长度和副本](15_address_bytes.xl)
- [还原映射到 IPv6 的 IPv4 地址](16_ipv4_mapping.xl)
- [区分不同作用域内的链路本地地址](17_link_scope.xl)

## 地址列表

下面全部使用数字地址。先看一个地址，再处理可能有多项的结果。最后把同步的 `resolveAll` 与先拿到任务、再用 `await` 等待的 `resolveAsync` 对照起来。

- [比较直接解析和解析器返回的地址](18_numeric_resolution.xl)
- [检查数字地址和端口](01_numeric_endpoint.xl)
- [按顺序读取两个本机端点](19_address_list.xl)
- [更新一组端口并观察列表去重](20_unique_endpoints.xl)
- [只在有效范围内按下标读取端点](21_address_bounds.xl)
- [异步解析数字地址并读取端口](04_resolve_numeric_endpoint_async.xl)

## 分批收到的字节

读取 TCP 数据时，一次收齐或分成好几次都很常见。下面先用内存模拟，避免把数据边界与真实网络时序混在一起。需要复习普通 `Buffer` 时先读[字节基础](../05-bytes/README.md)。

- [读取不可变数据中的零字节](48_net_bytes.xl)
- [从一段网络数据中只复制需要的部分](49_net_bytes_slice.xl)
- [向缓冲区的两端添加数据](50_grow_network_buffer.xl)
- [比较预览和取走同一段字节](51_peek_or_read.xl)
- [寻找换行符并只取出第一行](52_read_to_separator.xl)
- [把预览和读取的内容写入已有缓冲区](53_peek_into_buffer.xl)
- [把剩余数据从一个缓冲区移到另一个](54_buffer_ownership.xl)
- [保留不可变数据中的一段](55_buffer_reference.xl)
- [把分散的片段合在一起](56_buffer_compact.xl)
- [在追加数据前后观察缓冲区上限](57_buffer_limit.xl)

## 一条消息在哪里结束

分帧就是从连续的字节中找出一条完整消息。假设要传送 `tea` 与 `pot` 两条消息，若直接拼成 `teapot`，接收方就难以找出分界。下面分别约定用换行或长度标记分界。

### 用换行分隔

先给出两条消息，再把一个分隔符切成两段。尝试只改动输入的分批方式，检查得到的两行文字是否一致。

- [从一次输入中读取两条消息](58_read_two_lines.xl)
- [等到分隔符完整才取走一行](59_wait_for_line.xl)
- [查看一帧的正文和分隔符长度](60_peek_frame.xl)
- [保留分隔符并复制整行](61_keep_delimiter.xl)
- [将已经收到的数据交给分行器](62_line_from_buffer.xl)
- [处理超长行并清理失败状态](63_line_too_long.xl)
- [丢弃一段不需要的残行再开始](64_reset_line.xl)

### 用长度标记

正文中也可能有换行，发送方可以先写明后面有多少个字节。第 65 课读完 `tea` 后，试着再追加一份长度前缀和 `pot`，并多读一次。第 67 课专门区分零长度消息和输入不足。

- [读出四字节长度前缀后的消息](65_length_frame.xl)
- [分两次提供长度前缀](66_partial_length.xl)
- [区分空消息和等待更多输入](67_empty_frame.xl)
- [读取带类型字节的小端长度字段](68_little_endian_frame.xl)
- [分别交付长度字段和不可变正文](69_length_input_parts.xl)
- [在等待正文前发现整帧过长](70_length_limit.xl)

## 网络后端和配置

网络后端负责通知程序何时可以处理数据。先查看系统默认选择，再创建一份只有一个工作线程的配置。下面几课都无需启动引擎。

- [查看系统会使用哪种网络后端](22_backend_choice.xl)
- [从能力标记中检查唤醒和投递功能](23_backend_capabilities.xl)
- [给配置副本指定线程数和后端](24_worker_settings.xl)
- [分别设置空闲等待时间和每批事件数](25_idle_and_batch.xl)
- [区分命令队列容量和定时器上限](26_queue_limits.xl)
- [捕获无效配置并继续使用原值](32_invalid_options.xl)

### 选读资源限制

第一次尝试本机通信可以跳到[回环和线程](#回环和线程)。需要了解资源配置时，再分别看缓存、事件端口和线程栈。例子中的小数值用于辨认单位，实际部署前应结合工作负载测量。

- [按字节分配缓冲区和节点缓存额度](27_cache_sizes.xl)
- [只调整第一档缓冲块的缓存数量](28_buffer_class.xl)
- [区分事件端口的投递和监听上限](29_port_limits.xl)
- [设置事件端口操作数和可复用的缓存数](30_operation_cache.xl)
- [为工作线程指定栈大小](31_worker_stack.xl)

## 回环和线程

先确认系统存在回环接口，再学习启动和关闭网络引擎。引擎负责在后台处理网络事件，即使练习提前结束，也要在 `finally` 中释放它。

- [按接口标志找到本机回环](06_find_loopback_interface.xl)
- [等待网络引擎的后台线程退出](05_wait_for_net_engine_shutdown.xl)

## 引擎的启动和停止

先用 `net.engine(1)` 创建只有一个工作线程的引擎。需要暂停后重启时使用 `stop` 或 `tryStop`。程序退出时先 `close` 停止接收新的工作，再用 `wait` 等待关闭完成。

- [先看尚未启动的网络引擎](33_idle_engine.xl)
- [核对工作线程实际采用的后端](34_live_backend.xl)
- [停止后再次启动同一个引擎](35_stop_restart.xl)
- [尝试立即停止并处理尚未完成的情况](36_try_stop.xl)
- [对照关闭前后的状态快照](37_engine_snapshot.xl)
- [在启动引擎前检查 TCP 缓冲区大小](47_socket_buffer_sizes.xl)

## 把工作交给引擎

先投递一个没有返回值的短任务，再用 `submit` 和 `await` 取回结果。试着把相同的错误分别放进 `submit` 和 `post`，看看在哪一行能捕获它。引擎的工作线程需要及时返回，不要在回调里等待自己的引擎关闭。

- [投递一次不需要返回值的工作](38_post_work.xl)
- [等待工作线程返回一个合计](39_await_work.xl)
- [在等待返回值的位置处理任务错误](45_task_error.xl)
- [在关闭时检查无返回值工作的错误](46_post_error.xl)

### 延迟和取消

先用毫秒数指定一小段延迟，再对照已经到达的绝对时刻。第 43 课取消一个返回结果的任务，第 44 课用定时器编号取消不返回结果的回调。

- [在短暂延迟后取得结果](40_delay_result.xl)
- [提交到期时间已经过去的工作](41_due_task.xl)
- [为两个任务传递同一份取消令牌](42_cancellable_work.xl)
- [在定时工作执行前取消并确认结果](43_cancel_delayed_work.xl)
- [用定时器编号取消回调](44_cancel_timer.xl)

## 本机收发

两课都用系统临时分配的端口，无需另开服务器。TCP 接收时可能要把多次读取的内容拼起来，UDP 则按数据报交付。比较两课中读取 `tea` 的位置。

- [只通过本机 TCP 发送和读取字节](02_loopback_tcp.xl)
- [通过回环地址收发一个 UDP 数据报](03_loopback_udp.xl)

接下来可以用[HTTP 例子](../10-http/README.md)练习如何从连续的字节中取出一条完整的消息。

[返回标准库](../README.md#网络地址)
