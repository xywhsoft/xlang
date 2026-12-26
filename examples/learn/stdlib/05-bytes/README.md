# 字节和编码

[返回标准库路线](../README.md#字节和编码)

从能直接数清的三个字节开始。后面反复使用 `A茶` 两个字符，方便对照同一段文字在不同编码中的样子。

## 先看字节

一个字节可以用两位十六进制数字显示。先试着数一数，再用程序验证长度和内容。

- [读取包含零字节的数据长度](01_embedded_zero.xl)
- [用两位十六进制数字表示一个字节](15_hex_pair.xl)
- [读取带空格的十六进制记录](16_hex_spaces.xl)
- [把两个字符写成 UTF-8 字节](14_utf8_bytes.xl)

## 表示二进制数据

Base64 把字节表示成可打印字符。百分号编码用来转义某个字段，表单里的空格和加号还有专门的规则。

- [将原始字节编码为 Base64](02_base64.xl)
- [观察 Base64 末尾的填充符](17_base64_padding.xl)
- [对照普通和 URL 适用的 Base64 字母表](18_base64_url.xl)
- [编码包含空格和斜杠的单个字段](19_percent_field.xl)
- [分清表单里的加号和空格](20_form_plus.xl)

## 逐步拼接数据

先区分可用容量和已写入长度，再改动一个字节。这里的下标与长度都按字节计算，修改多字节字符前要先找好边界。

- [分清缓冲区的容量和当前长度](33_buffer_capacity.xl)
- [把两段字节追加到同一个 Buffer](03_append_buffer.xl)
- [从单个字节读出字符编码](35_append_byte.xl)
- [替换一个指定位置的字节](37_edit_byte.xl)
- [取出字节值后继续修改 Buffer](04_snapshot_bytes.xl)
- [区分字节取值错误和位置越界](36_invalid_byte.xl)
- [比较整体替换和末尾追加](38_replace_contents.xl)
- [清空内容并复用已预留的空间](34_reset_buffer.xl)

### 编辑、查找和复制

先插入、删除和填充一段内容，再检查查找结果和复制范围。每次只改变一个起点或长度，看看源数据和目标数据各自发生了什么变化。

- [插入一段再按长度删除](39_edit_range.xl)
- [指定填充字节再缩短内容](40_pad_and_trim.xl)
- [用同一字节填充指定范围](41_fill_field.xl)
- [查找分隔符并继续向后搜索](42_find_separator.xl)
- [比较完整字节串和指定长度的前缀](43_compare_prefix.xl)
- [从另一个缓冲区复制指定字段](44_copy_field.xl)
- [在同一缓冲区内复制重叠的片段](45_overlap_copy.xl)

### 文本转换与互操作

从缓冲区直接得到十六进制、Base64 与数字文本。最后一课涉及原始地址，学习 C 互操作时再看即可。

- [用十六进制还原缓冲区并修改一个字节](46_buffer_hex.xl)
- [将缓冲区的二进制内容保存为 Base64](47_buffer_base64.xl)
- [逐项写入整数、进制和小数格式](48_append_numbers.xl)
- [从已有缓冲区复制一段原始字节](49_reuse_buffer_data.xl)

## 读懂 UTF-8 的位置和错误

先用 [字符与字节](../01-text/25_character_or_byte.xl) 复习两种位置单位。验证只回答输入是否完整时，可以用 `encoding.isUtf8`。需要知道错在哪个字节时，改用 `unicode.validate`。

- [判断数字能否表示 Unicode 标量](07_scalar_value.xl)
- [在字符索引和字节偏移之间换算](08_convert_offsets.xl)
- [验证完整和截断的 UTF-8](05_validate_utf8_bytes.xl)
- [定位不完整序列的起始字节](09_find_utf8_error.xl)
- [选择拒绝或替换无效字节](10_decode_utf8.xl)
- [修复被字节上限截断的文字](11_repair_prefix.xl)
- [分块验证跨越边界的汉字](12_validate_chunks.xl)
- [结束截断输入并重新验证下一条记录](13_reset_validator.xl)

## 编码单元和字节序

观察 `A茶` 在每种编码中占用的字节数。把同一段文字换成一个基本平面之外的字符，再比较一次。

- [观察每种编码的基本单元宽度](21_code_unit_size.xl)
- [观察 UTF-16 小端编码并还原文本](06_round_trip_utf16le.xl)
- [用 UTF-16 大端序写同一段文字](22_utf16_big_endian.xl)
- [对照 UTF-32 的两种字节序](23_utf32_orders.xl)
- [比较基本平面之外字符的编码长度](24_surrogate_pair.xl)
- [在运行时选择文本编码](25_choose_encoding.xl)

## 文件头、检测和转码

先判断文件有没有字节顺序标记（BOM），再确认收到的字节是否满足声明的编码。最后练习直接转换已有的字节串。

- [查看不同编码的字节顺序标记](26_bom_prefix.xl)
- [检查标记声明的编码和占用字节数](27_recognize_bom.xl)
- [决定解码时保留还是去掉标记](28_keep_or_strip_bom.xl)
- [接收编码推测、标记宽度和置信度](29_detect_encoding.xl)
- [对照编码识别和正文校验](30_detect_and_validate.xl)
- [把带标记的 UTF-16 直接转成 UTF-8](31_transcode.xl)
- [转码时为目标数据生成新标记](32_write_target_bom.xl)

回到文件练习，试试[用文件头标记识别 UTF-16 文本](../03-files/42_text_bom.xl)。

## 压缩和解压

先往返一条短记录，再处理含零字节的数据。读取已有压缩内容时，需要知道封装格式，还要考虑解压后的大小。

- [把文本压缩为字节再还原](50_compress_round_trip.xl)
- [压缩包含零字节的二进制记录](51_preserve_binary.xl)
- [匹配压缩和解压使用的封装格式](52_select_format.xl)
- [限制一次解压允许产生的字节数](53_output_limit.xl)
- [从缓冲区压缩并从缓冲区解压](54_compress_buffer.xl)

### 分块处理

输入并非一次到齐时，先观察两次写入如何生成一条完整数据。再试着将同一条数据拆开解压。最后对照复用编码器生成两条独立数据的写法。

- [把两次写入合并为一条压缩流](55_compress_chunks.xl)
- [分两次提交同一条压缩流](56_decompress_chunks.xl)
- [识别被截断的压缩流并重新开始](57_truncated_stream.xl)
- [复用编码器生成两个独立的数据包](58_restart_compression.xl)
