# BSON 文档、字段类型与文件

使用 Windows 或 Linux x64 发行目录中的 xlang 0.6.2 和 BSON 3.0.0（ABI 1）。课程无需数据库或网络服务。文件课需要可写的临时目录，运行结束会清理自己创建的文件。 [启动命令](../../README.md#开始运行)

## 文档和字段

1. [编码并读回一个字段](01_encode_document.xl)
1. [读回两份连续文档](02_decode_documents.xl)
1. [核对文档头的四字节长度](03_read_the_little_endian_document_length.xl)
1. [逐层读取嵌套字段](04_read_a_field_inside_a_nested_document.xl)
1. [读回数组和显式空值](05_read_an_array_and_a_null_field.xl)

`encode` 将字典写成 BSON 字节。开头的四字节小端整数给出整份文档的长度，`toHex` 便于查看其中的字段类型和载荷。 [BSON 1.1 规范](https://bsonspec.org/spec.html)

## 数值、日期和字节

1. [比较 Int32 和 Int64 的类型字节](06_compare_int32_and_int64_encodings.xl)
1. [从固定字节解码 Double](07_decode_a_known_double_field.xl)
1. [保留 Unix 纪元前的日期毫秒](08_preserve_a_date_before_the_unix_epoch.xl)
1. [往返零字节和非 UTF-8 载荷](09_round_trip_a_binary_field_with_zero_bytes.xl)
1. [保留字符串值中的零字符](10_preserve_a_nul_inside_a_text_value.xl)
1. [处理字段名中不允许的零字符](11_reject_a_nul_inside_a_document_key.xl)

## 文档边界和 ObjectId

1. [检查外层长度，再验证正文](12_check_a_document_envelope_before_decoding.xl)
1. [为单文档和连续文档选择解码入口](13_choose_between_one_document_and_a_document_stream.xl)
1. [从 ObjectId 读出创建秒数](14_read_the_seconds_from_an_object_id.xl)
1. [观察 ObjectId 读成字符串后的编码](15_observe_the_string_projection_of_an_object_id.xl)

`docLength` 检查外层长度与结束字节，正文由 `decode` 或 `decodeAll` 校验。BSON Date 的载荷为 Unix 毫秒，ObjectId 开头四字节为大端 Unix 秒。当前包把文档里的 ObjectId 映射成十六进制字符串，重新编码会得到 BSON String。 [BSON 类型说明](https://bsonspec.org/spec.html)

## 本地文件

1. [保存文档并从非 ASCII 路径读回](16_save_and_load_a_bson_document.xl)
1. [处理文件缺失后保存并读回](17_handle_a_missing_file_then_read_the_saved_document.xl)
1. [保存新文档替换已有文件](18_replace_an_existing_bson_file.xl)

包内的 `extlibs/bson/examples/numeric_fields.xl` 将四类数值和日期放到同一份固定报文中。`extlibs/bson/examples/bson.xl` 另演示生成 ObjectId，可传入输出路径来保存文件。 [Windows 原版对照](../legacy-topics.md) · [Linux 原版对照](../legacy-linux.md)
