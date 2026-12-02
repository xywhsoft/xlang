# FIX 报文编解码

从一条心跳看清字段分隔、正文长度和校验和，再练习有序解析与错误处理。需要 Windows 或 Linux 发布目录中的 FIX 1.0.0（ABI 1）。课程使用固定的内存报文，无需连接服务。[启动命令](../../README.md#开始运行)

## 构造和查看报文

1. [构造并读回心跳](01_build_heartbeat_fields.xl)
2. [把字段分隔符显示成可见字符](03_display_the_field_separator.xl)
3. [按字节核对正文长度](04_measure_body_length_in_bytes.xl)
4. [从报文字节复算校验和](05_compute_the_checksum_from_bytes.xl)
5. [让构建器填写 8、9 和 10](11_leave_framing_tags_to_the_builder.xl)

实际报文用 SOH（0x01）分隔字段。`BodyLength` 按字节计数。`CheckSum` 是标签 10 之前各字节之和对 256 取模，再写成三位十进制文本。

## 保留值并判断错误

1. [按顺序读回重复标签](06_read_duplicate_tags_in_order.xl)
2. [保留值里面的等号](07_keep_equals_signs_inside_a_value.xl)
3. [校验一个被改动的等长字段](02_detect_checksum_mismatch.xl)
4. [识别正文长度有误的报文](08_reject_a_wrong_body_length.xl)
5. [区分标签写法和数字值里的前导零](09_distinguish_tag_grammar_from_value_text.xl)
6. [捕获解析时抛出的 ValueError](10_handle_a_parse_error.xl)

`validate` 可在读取字段前筛掉格式错误。通过后用 `parse` 取得有序字段数组，包括 8、9 和 10。帧校验覆盖标签格式、长度和校验和。业务字段的约束由应用层处理。

## 综合练习

[构造并读回一条离线应用消息](12_round_trip_an_offline_order_sample.xl)。把一种消息类型、标识与整数数量编码成文本，再按标签找回。发布目录中的原版 `examples/extlibs/net/fix.xl` 展示更多同类字段。包内 `examples/validation.xl` 与 `examples/tag_gate.xl` 适合继续练习接收校验。
