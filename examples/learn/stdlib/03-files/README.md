# 路径和文件

[返回标准库路线](../README.md#路径和文件)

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
- [为文件分别设置访问时间和修改时间](45_file_times.xl)
- [读取并原样写回临时文件属性](46_file_attributes.xl)

## 分段读取

从内存里的几个字节开始。先按长度或行分段读取，再练习复制。下一步把同样的操作放到文件上。

- [从 Reader 读取指定数量的字节](03_read_exact.xl)
- [逐行读取并去掉行尾](04_read_lines.xl)
- [按上限复制并查看实际字节数](05_copy_up_to.xl)
- [相对于指定目录打开文件](13_open_file_relative_to_root.xl)

## 遍历目录

- [遍历文件时跳过一个子目录](12_skip_directory_during_walk.xl)

## 异步读取

先取得等待中的结果，再使用 `await` 取回字节。最后两课负责关闭已经打开的句柄。

- [等待异步文件读取](06_read_file_async.xl)
- [从指定字节偏移异步读文件](09_read_file_at_offset.xl)
- [把打开的文件交给异步句柄](10_transfer_file_to_async_handle.xl)

## 虚拟文件

- [从虚拟路径读取挂载的内存资源](07_mount_memory.xl)
- [定位并读取挂载的文件](11_seek_in_mounted_file.xl)
