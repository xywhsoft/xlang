# 压缩与归档

这些课使用 Windows 发布目录中的同名扩展包 1.0.0（ABI 1）。TAR 另需随包发布的压缩依赖。文件课在自己创建的临时目录内运行，需要该目录可写。 [启动命令](../../README.md#开始运行)

## 从文本和字节起步

1. [用 Gzip 压缩并读回文本](../gzip/01_round_trip_text.xl)
2. [用 Bz2 往返 UTF-8 文本](../bz2/01_round_trip_utf8.xl)
3. [用 Brotli 往返含零字节的数据](../brotli/01_round_trip_bytes.xl)
4. [用 LZ4 恢复含零字节的数据](../lz4/01_restore_binary_bytes.xl)
5. [用 Zstd 往返 Buffer](../zstd/01_round_trip.xl)
6. [读取 Gzip 头中的时间戳](../gzip/03_read_the_header_timestamp.xl)
7. [查看 zlib 头并还原文本](../miniz/01_read_zlib_header.xl)
8. [查看 Snappy 流标识并还原正文](../snappy/01_read_stream_identifier.xl)

Gzip 的时间戳占头部偏移 4 至 7 的字节，低位在前。短课使用固定的 `mtime`，因此每次运行都能观察到同一组字节。 [RFC 1952 第 2 节](https://www.rfc-editor.org/rfc/rfc1952.html#section-2)

## 分块、成员和帧

1. [统计 Brotli 收到的 UTF-8 字节数](../brotli/03_count_stream_input_bytes.xl)
2. [收集 Gzip 的分段输出](../gzip/04_finish_an_incremental_stream.xl)
3. [把 LZ4 的分段输出合成完整帧](../lz4/02_drain_compressed_chunks.xl)
4. [从 Miniz 收齐 zlib 尾部](../miniz/03_collect_the_zlib_trailer_after_finish.xl)
5. [分两次输入并生成 XZ 流](../lzma/01_encode_buffered_xz.xl)
6. [顺序读出两个 Bz2 成员](../bz2/02_join_compressed_members.xl)
7. [把 Snappy 流标识分两段再解码](../snappy/02_decode_split_input.xl)
8. [读取两个串联的 Snappy 流](../snappy/03_join_two_framed_streams.xl)
9. [按顺序解码两个 Zstd 帧](../zstd/02_decode_two_frames_in_order.xl)

每次 `update` 可以只提供一段数据。完成时按包的接口收尾。Gzip 的 `finish` 返回剩余字节，Miniz 的 `finish` 封存流，剩余字节由下一次 `drain` 取走。

## 检查结束条件和输出上限

1. [区分 LZ4 的空帧与零字节输入](../lz4/04_distinguish_an_empty_frame_from_empty_input.xl)
2. [拒绝缺少尾部校验字节的 zlib 流](../miniz/02_reject_short_stream.xl)
3. [拒绝 Zstd 串联数据中截断的末帧](../zstd/03_reject_a_truncated_final_frame.xl)
4. [限制 Brotli 的解压输出](../brotli/02_limit_output.xl)
5. [限制 Zstd 的解压输出](../zstd/04_limit_restored_output.xl)
6. [限制 XZ 的解压输出](../lzma/02_bound_restored_bytes.xl)

## 文件、条目和覆盖策略

1. [用 Gzip 压缩并解压文件](../gzip/02_file_round_trip.xl)
2. [用 Brotli 压缩并解压文件](../brotli/04_round_trip_a_file.xl)
3. [用 LZ4 恢复二进制文件](../lz4/03_recover_binary_from_a_file.xl)
4. [记录 Bz2 的文件进度](../bz2/03_record_file_progress.xl)
5. [取消 Bz2 的文件更新后重试](../bz2/04_cancel_a_file_update_and_retry.xl)
6. [在内存中创建并读回 ZIP 归档](../zip/01_in_memory_archive.xl)
7. [按归档内的路径查找 ZIP 条目](../zip/02_find_entry.xl)
8. [读回 ZIP 条目注释](../zip/03_read_an_entry_comment.xl)
9. [保留目标目录中的现有文件](../zip/04_preserve_an_existing_file_when_extracting.xl)
10. [顺序读取 TAR 的路径与条目](../tar/01_read_named_entries.xl)
11. [从 gzip 压缩的 TAR 中查找条目](../tar/02_read_compressed_archive.xl)
12. [让 TAR 按文件头识别外层压缩格式](../tar/03_open_an_archive_by_its_compression_header.xl)

[旧扩展范例对照](../legacy-topics.md)列出发布目录中 `examples/extlibs/compression/` 的原版脚本。先做短课，再打开综合脚本查看同一包的其他接口。
