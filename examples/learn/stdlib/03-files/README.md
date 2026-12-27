# 路径和文件

[返回标准库路线](../README.md#路径和文件)

## 第一遍保存一份订单

1. **选好文件名**　先[从路径读出文件名](01_path_parts.xl)，再[把目录和文件名拼成路径](16_join_and_split.xl)。这两课只处理文本。
2. **创建临时目录和空文件**　对照[空目录](31_empty_directory.xl)和[空文件](32_new_file.xl)。路径已经存在于变量里时，磁盘上是否一定有这个文件？
3. **写入并读回**　[把 tea 写入文件](02_temporary_text.xl)。把它换成另外一份订单，找出 `finally` 中清理文件和目录的两行。
4. **处理第二笔订单**　[比较追加和覆盖](33_append_or_replace.xl)。先预测第二笔订单写入后还能不能读到第一笔，再看[如何保留原稿的副本](37_copy_then_edit.xl)。

完成这条路线后，可按需要选读[分段读取](#分段读取)、[遍历目录](#遍历目录)或[异步文件与目录](#异步文件与目录)。

## 文件名与目录

先把路径当作一段文字。下面的课程不要求磁盘上真的有这些目录或文件。

- [从路径文本提取文件名](01_path_parts.xl)
- [拆出不带扩展名的主名和扩展名](14_name_parts.xl)
- [改扩展名或替换整个文件名](15_change_suffix.xl)
- [按当前系统的分隔符拼接路径](16_join_and_split.xl)
- [区分路径分隔符和路径列表分隔符](17_two_separators.xl)

## 路径的写法和位置

输入来自其他系统时，先指定路径风格，再讨论怎样整理、拼接和计算相对位置。

- [在同一个程序里解析两种风格的路径](18_parse_two_styles.xl)
- [去掉重复分隔符和多余的目录段](19_clean_path.xl)
- [从目录和文件名数组构造路径](20_build_from_parts.xl)
- [从一个指定目录计算到另一个文件的相对路径](21_relative_route.xl)
- [逐段读出路径](22_iterate_parts.xl)
- [区分可以整理的相对路径和归档条目名](23_local_or_entry.xl)

## 本机目录和临时资源

先区分工作目录与可执行文件所在目录，再练习生成文件名和创建临时目录。最后一课会临时改变当前进程的工作目录，可在掌握错误处理后选读。

- [把相对路径转为绝对路径再转回来](24_working_directory.xl)
- [区分根目录和从根目录出发的路径](25_root_or_rooted.xl)
- [找到当前进程的可执行文件和程序目录](26_locate_executable.xl)
- [查询用户目录和临时目录](27_home_and_temp.xl)
- [检查系统能否列出根目录](47_system_roots.xl)
- [给临时文件名保留前缀和扩展名](28_random_candidate.xl)
- [解析一个真实存在的临时目录](29_resolve_existing_directory.xl)
- [临时切换工作目录并在退出时恢复](30_restore_working_directory.xl)

## 第一次读写文件

从空目录开始，先看路径对应的文件是否存在，再观察内容和大小。每课在本次运行新建的临时目录中操作，`finally` 负责清理。请保留这一步，尤其不要把清理目标换成已有的个人目录。

- [在临时目录中观察空目录的状态](31_empty_directory.xl)
- [创建空文件并检查字节数](32_new_file.xl)
- [写入并读取临时文本文件](02_temporary_text.xl)
- [对比追加一行和改写整个文件](33_append_or_replace.xl)
- [对照字符数与文件字节数](34_text_size.xl)

## 字节与文本

先检查中间的零字节是否保留下来，再比较不同编码。想了解编码细节，可以回到[字节和编码](../README.md#字节和编码)。

- [让二进制记录保留中间的零字节](35_append_bytes.xl)
- [按字节长度保留文件的开头](36_shorten_file.xl)
- [用文件头标记识别 UTF-16 文本](42_text_bom.xl)

## 副本与新版本

先区分复制、改名和移动。发布新版本时，已经备好另一个文件可以用 `replace`，只有新内容时可以直接用原子写入。

- [修改原稿后读回副本](37_copy_then_edit.xl)
- [给同一个文件换名字](38_rename_file.xl)
- [将订单移入归档目录](39_move_to_archive.xl)
- [用准备好的文件替换现有版本](40_publish_file.xl)
- [原子替换文件中的文本](08_replace_text_atomically.xl)
- [一次发布完整的二进制记录](41_atomic_bytes.xl)

## 文件信息

- [从文件信息中读取名称和大小](44_file_fields.xl)
- [对照修改前后的文件信息](43_stat_snapshot.xl)
- [比较文本文件名与原始字节](120_snapshot_names.xl)
- [为文件分别设置访问时间和修改时间](45_file_times.xl)
- [在文件信息中区分访问时间与修改时间](122_compare_file_times.xl)
- [读取并原样写回临时文件属性](46_file_attributes.xl)

## 分段读取

从内存里的几个字节开始。先按长度或行分段读取，再练习复制。下一步把同样的操作放到文件上。

- [从字节串分两次读取](85_read_in_chunks.xl)
- [从 Reader 读取指定数量的字节](03_read_exact.xl)
- [判断读取流能否定位和报告总长度](86_reader_seek.xl)
- [从缓冲区建立只读快照](87_copy_from_buffer.xl)
- [在已有缓冲区末尾接着读取](88_read_into_buffer.xl)

### 按行读取

从只看文字到检查行尾。遇到空行时，用是否读到一行的标志判断是否继续。

- [逐行读取并去掉行尾](04_read_lines.xl)
- [区分空行和输入结束](89_empty_line_or_end.xl)
- [分辨三种行尾状态](90_line_endings.xl)

### 写入和复制

从拼接字节串到流之间的复制。先复制全部剩余内容，再区分“最多复制”和“必须复制”指定的字节数。

- [用写入流拼成一条记录](91_assemble_record.xl)
- [回到前面补写一位数量](92_patch_record.xl)
- [把剩余内容复制到写入流](93_copy_all.xl)
- [按上限复制并查看实际字节数](05_copy_up_to.xl)
- [复制一段固定长度的记录](94_copy_exact.xl)
- [统计写入量而不保留内容](95_count_without_saving.xl)

### 文件流和标准流

先把内存流换成文件流，再试标准输入、输出和错误流。最后两课无需键入内容。

- [用原始字节写入和追加文件](96_raw_io.xl)
- [通过文件流追加并刷新内容](97_file_streams.xl)
- [查询标准输入能否回退和预知长度](98_standard_input.xl)
- [将处理结果和进度分到两个输出流](99_separate_diagnostics.xl)

## 文件位置和生命周期

先观察自动删除的时机。接着在同一个打开的文件中写入、移动位置、读回内容。这里的偏移和长度都以字节为单位。

- [观察临时文件关闭前后的状态](69_temp_lifetime.xl)
- [关闭后保留临时文件供另一次读取](70_keep_temporary_file.xl)
- [核对只读文件的打开标志](84_open_mode.xl)
- [写完后回到开头再读取](71_seek_to_start.xl)
- [区分请求的字节数和实际读到的字节数](72_read_remaining.xl)
- [从末尾回退到最后一个字段](74_seek_from_end.xl)
- [从给定位置取样并保留原来的读取进度](73_read_position.xl)
- [按实际写入量核对局部更新](76_short_writes.xl)
- [从指定字节偏移更新一段内容](75_update_at_offset.xl)
- [将当前位置设为文件末尾](77_truncate_at_cursor.xl)
- [按目标长度缩短打开的文件](78_resize_handle.xl)

### 从文件取得其他资源

读取流、写入流、映射和锁都使用已打开的文件。每例都先释放内层资源，再关闭外层文件。映射和锁可以留到需要时选读。

- [从已打开的文件取得读取流](79_read_through_stream.xl)
- [借助写入流写入两个字段](80_write_through_stream.xl)
- [按区间读出内存映射中的字节](81_map_file.xl)
- [修改映射后对照修改前的字节副本](82_map_snapshot.xl)
- [让文件锁只覆盖本次修改](83_lock_scope.xl)

### 相对目录打开文件

先创建一个根目录句柄，再用相对名称查找文件或进入下一层。用完子目录和迭代器后，再关闭根目录。

- [在指定根目录下创建子目录](115_root_directory.xl)
- [相对于指定目录打开文件](13_open_file_relative_to_root.xl)
- [从根目录逐项读取子目录](116_root_iterator.xl)
- [把子目录作为新的起点](117_narrow_root.xl)

### 链接和平台差异

以下两课需要支持硬链接的本地文件系统。先回看[修改原稿后读回副本](37_copy_then_edit.xl)。硬链接给同一个文件增加名字，通过任何一个名字追加的数据都能从其他名字读到。

- [比较硬链接与独立副本](118_hard_link.xl)
- [删除一个硬链接后用另一个名称读取](119_unlink_one_name.xl)

下面四课只在 Linux x64 上运行。需要临时目录所在的文件系统支持 POSIX 权限、符号链接和命名管道。Windows 读者可以跳到[遍历目录](#遍历目录)。

- [在 Linux 上调整临时文件权限](123_linux_permissions.xl)
- [在 Linux 上读取符号链接指向的相对路径](124_linux_symbolic_link.xl)
- [在 Linux 上相对根目录建立符号链接](125_linux_root_link.xl)
- [在 Linux 上创建并识别命名管道](126_linux_fifo.xl)

## 遍历目录

### 先列出一层

创建目录后，先看有几个条目，再筛选特定名称和类型。读取多个文件时，练习只输出总数或合计大小，避免依赖文件系统的返回顺序。

- [一次创建两级目录](48_nested_directories.xl)
- [按文件和子目录分别计数](49_list_entries.xl)
- [比较当前层和整棵目录树的数量与大小](50_recursive_count.xl)
- [用通配符选出文件名](51_filename_pattern.xl)
- [列出文件名和字节数](52_entry_details.xl)
- [读取目录条目的父目录和文件名](121_entry_snapshot.xl)
- [只累计匹配的文本文件大小](53_match_and_sum.xl)
- [区分保存的条目快照和重新查询的结果](54_saved_entries.xl)
- [逐条读取目录中的文件信息](55_directory_iterator.xl)
- [处理条目数超过查询上限的情况](56_limit_directory_listing.xl)

### 深度与遍历顺序

先用现成的统计函数。需要决定是否继续访问时，再让回调函数返回操作指令。注意“跳过当前目录”和“结束整次遍历”的区别。

- [读取递归查找结果的深度](57_depth_and_name.xl)
- [一次查询目录、文件和字节总数](58_directory_stats.xl)
- [限制统计时进入的目录深度](59_limit_depth.xl)
- [观察遍历进入和离开目录的顺序](60_visit_events.xl)
- [遍历文件时跳过一个子目录](12_skip_directory_during_walk.xl)
- [找到第一个文件后停止整次遍历](61_stop_at_first_file.xl)
- [在遍历失败时定位缺失的目录](62_walk_error.xl)

### 复制、移动和清理

下面的清理操作会删除内容。每课只使用刚创建的临时子目录。比较前两课的源目录是否保留，然后练习核对复制数量和保留空目录。

- [将一个目录连同文件一起复制](65_copy_directory.xl)
- [用移动操作归档整个目录](66_move_directory.xl)
- [核对目录树的复制结果](67_count_copied_bytes.xl)
- [清空内容并保留目录本身](63_clean_directory.xl)
- [为下一轮处理准备空目录](64_ensure_empty.xl)
- [删除临时目录树时保留最外层](68_keep_tree_root.xl)

## 异步文件与目录

先看[等待异步函数返回结果](../../language/09-async/01_await_value.xl)和[捕捉等待时的错误](../../language/09-async/03_catch_await_error.xl)。读写同一个文件时，先确认写入完成再读取。每一步都可以和上面的同步写法对照。

### 整个文件

- [等待异步文件读取](06_read_file_async.xl)
- [等文本写入完成再读回](100_wait_for_write.xl)
- [按顺序等待两次追加](101_append_in_order.xl)
- [在等待文件内容时处理缺失输入](109_async_error.xl)
- [观察提交写入时保存的字节副本](102_byte_snapshot.xl)
- [只追加约定长度的字节](103_append_byte_prefix.xl)
- [等待新文本和二进制版本分别发布](104_publish_async.xl)
- [复制后移动副本并删除临时原稿](105_copy_and_move_async.xl)

### 异步句柄

先打开并关闭一个句柄，再学习如何把同步文件交给异步对象。最后两课观察长度和关闭过程。

- [从指定字节偏移异步读文件](09_read_file_at_offset.xl)
- [异步修改中间两个字节并刷新](106_async_write_at.xl)
- [把打开的文件交给异步句柄](10_transfer_file_to_async_handle.xl)
- [等待异步调整文件长度的结果](107_async_size.xl)
- [关闭异步文件时等待已提交的读取](108_pending_read.xl)

### 异步目录操作

- [异步创建并移除空目录](110_async_create_remove.xl)
- [等待多级目录创建完成再统计大小](111_async_tree_size.xl)
- [异步复制目录并移动副本](112_async_copy_move.xl)
- [比较异步清空和删除目录](113_async_cleanup.xl)
- [删除副本后读取先前保存的复制统计](114_async_tree_snapshot.xl)

## 虚拟文件

先把内存资源挂到一个前缀下，再像读文件一样访问它。挂载同一前缀的两个来源时，试着预测每个文件会从哪一层读到。

- [从虚拟路径读取挂载的内存资源](07_mount_memory.xl)
- [区分资源相对名称和完整虚拟路径](127_mounted_names.xl)
- [浏览挂载目录中的条目](128_mounted_folder.xl)
- [定位并读取挂载的文件](11_seek_in_mounted_file.xl)
- [把临时文件夹挂到虚拟路径](129_mount_directory.xl)
- [观察同一路径下的资源优先级和回退](130_resource_priority.xl)

### 从资源包读取

先看各项限制，再读取只有一个条目的示例包。后三课共用同目录的 `lesson_pack.xl` 准备数据，无需下载素材。最后一课可以和[把打开的文件交给异步句柄](10_transfer_file_to_async_handle.xl)对照，检查哪个对象负责释放资源。

- [给小型资源包设置条目、解码和缓存上限](131_pack_limits.xl)
- [识别并挂载一个只有单个条目的资源包](132_open_pack.xl)
- [对照第一次读取和重复读取的缓存统计](133_pack_cache.xl)
- [把打开的文件交由资源包管理](134_take_pack.xl)
