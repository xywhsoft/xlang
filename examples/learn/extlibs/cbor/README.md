# CBOR 数值、二进制和报文校验

使用 Windows 或 Linux x64 发行目录的 xlang 0.6.2 和 CBOR 1.0.0（ABI 1）。课程自带报文，无需网络服务或额外文件。按课首命令运行。 [启动命令](../../README.md#开始运行)

## 从数值看到编码

1. [编码并读回一个整数](01_encode_integer.xl)
1. [发现缺少数据字节的整数](02_reject_short_input.xl)
1. [比较 23 和 24 的编码长度](03_compare_the_encoding_of_23_and_24.xl)
1. [比较两种负整数的编码](04_encode_two_negative_integers.xl)
1. [往返最大的无符号 64 位整数](05_preserve_the_maximum_unsigned_integer.xl)

`encode` 返回 `Buffer`。可以用 `toHex` 查看其中的字节，再用 `decode` 取回值。 [CBOR 编码与主类型](https://www.rfc-editor.org/rfc/rfc8949.html#section-3.1)

## 文本、容器和字节串

1. [查看 UTF-8 文本长度的编码](06_relate_text_length_to_utf8_bytes.xl)
1. [读回含数组的消息字典](07_round_trip_a_message_with_a_list.xl)
1. [往返包含零字节的二进制载荷](08_round_trip_bytes_without_text_conversion.xl)
1. [识别十六进制文本转换失败](09_distinguish_hex_input_from_cbor_input.xl)

文本和字节串有各自的 CBOR 类型。文本课用 `encode` 编码字符串，原始字节课用 `encodeBytes` 和 `decodeBytes` 直接处理缓冲区。

## 输入边界与恢复

1. [拒绝单项后的多余字节](10_reject_trailing_bytes_after_one_item.xl)
1. [读入以结束标记收尾的数组](11_decode_an_indefinite_length_array.xl)
1. [处理重复的映射键](12_reject_a_repeated_map_key.xl)
1. [区分错误编码和本包未建模的值](13_compare_malformed_and_unsupported_items.xl)
1. [解码失败后读回合法的空值](14_read_a_valid_null_after_a_decode_error.xl)

例程在报文边界报告错误，随后用另一份合法报文验证下一次调用。对合法报文返回的 `null` 可像其他值一样使用。 [CBOR 错误编码示例](https://www.rfc-editor.org/rfc/rfc8949.html#appendix-F)

包内 `extlibs/cbor/examples/cbor.xl` 组合无符号整数和字节串，可传入路径保存报文字节。`validate_wire.xl` 将读取现成报文、校验与恢复放在同一次运行里。 [Windows 原版对照](../legacy-topics.md) · [Linux 原版对照](../legacy-linux.md)
