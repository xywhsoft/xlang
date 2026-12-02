# MessagePack 值、时间戳与消息边界

使用 Windows 或 Linux x64 发行目录的 xlang 0.6.2 和 MessagePack 1.0.0（ABI 1）。课程自带输入，从终端按课首命令运行。 [启动命令](../../README.md#开始运行)

## 从一个值到一条消息

1. [编码后读回数组](01_encode_array.xl)
1. [读回含零字节的二进制值](02_decode_binary.xl)
1. [比较 127 和 128 的编码长度](03_cross_the_positive_fixint_boundary.xl)
1. [对照相同字节的文本和二进制类型](04_distinguish_utf8_text_from_binary.xl)
1. [往返带数组的通知配置](05_read_a_nested_message_after_round_trip.xl)
1. [观察字典的写出顺序](06_observe_map_write_order.xl)

`encode` 写出 XLang 值，`encodeBytes` 写出原始字节串。两者都得到可保存或传输的 `Buffer`，`toHex` 便于在终端查看。当前包按字典的迭代顺序写出键值对，读取时按键取值。 [MessagePack 格式表](https://github.com/msgpack/msgpack/blob/master/spec.md#formats)

## 分清输入和记录边界

1. [区分两类十六进制文本错误](07_handle_bad_hex_before_decoding.xl)
1. [处理值后的多余字节](08_reject_extra_bytes_after_one_value.xl)
1. [区分截断扩展与未知扩展类型](09_distinguish_truncated_and_unknown_extensions.xl)

`fromHex` 先把十六进制文本转成缓冲区，`decode` 接受一个完整的 MessagePack 值。传入两个拼接的值时，后一个值属于多余字节。

## 从整秒到纪元前的时间戳

1. [写出 32 位整秒时间戳](10_encode_a_whole_second_timestamp.xl)
1. [用 64 位时间戳保留毫秒](11_keep_milliseconds_in_a_timestamp.xl)
1. [用 96 位时间戳表示纪元前时刻](12_encode_a_time_before_the_unix_epoch.xl)
1. [处理超出 XLang 时间精度的输入](13_reject_sub_millisecond_timestamp_precision.xl)
1. [读入长扩展头并重新编码](14_read_a_timestamp_with_a_longer_extension_header.xl)

三类时间戳以秒和纳秒的不同组合表示时刻。课程从 `time.fromUnixMs` 构造 XLang 值，并验证外部报文中的整毫秒可以精确读回。 [MessagePack 时间戳格式](https://github.com/msgpack/msgpack/blob/master/spec.md#timestamp-extension-type)

## 处理分段到达的记录

1. [按长度分开解码两条记录](15_decode_two_length_prefixed_records.xl)
1. [等正文补齐后再解码](16_wait_for_a_complete_record_before_decoding.xl)

这两课的练习协议在每条记录前加一个长度字节。读到长度后先确认正文是否齐全，再把该条记录单独交给解码器。

发行包的 `extlibs/msgpack/examples/msgpack.xl` 将字典、最大无符号整数和时间组在一条消息里，可传入路径保存字节。`timestamp_frames.xl` 展示三类时间戳与二进制往返。 [Windows 原版对照](../legacy-topics.md) · [Linux 原版对照](../legacy-linux.md)
