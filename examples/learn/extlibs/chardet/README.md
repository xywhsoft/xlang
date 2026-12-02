# Chardet 编码猜测、字节校验与文件

使用 Windows x64 发行目录的 xlang 0.6.2 和 Chardet 1.0.0。文件课需要可写的临时目录。按课首命令运行。 [启动命令](../../README.md#开始运行)

## 猜测、BOM 和字节顺序

1. [比较 ASCII 和非 ASCII UTF-8 的识别等级](01_detect_text_encoding.xl)
1. [分别检查 BOM 与 UTF-8 正文](02_check_bom_and_content.xl)
1. [比较字符串和缓冲区的检测结果](03_compare_string_and_buffer_detection.xl)
1. [从 UTF-16 BOM 识别大小端](04_read_utf16_byte_order_from_a_bom.xl)
1. [区分起始字节相同的 UTF-16 和 UTF-32](05_distinguish_the_utf32_prefix_from_utf16.xl)

`detect` 给出编码猜测，`confidence` 是这个猜测的等级。`bomSize` 返回开头标记的字节数，正文是否合法需要另行校验。 [Unicode 的 BOM 与编码说明](https://www.unicode.org/faq/utf_bom.html)

## 校验原始字节并读取正文

1. [观察空输入的检测与校验结果](06_handle_empty_input_without_guessing_an_encoding.xl)
1. [验证含零和控制字节的 ASCII](07_distinguish_ascii_from_printable_text.xl)
1. [比较截断与完整的 UTF-8 字符](08_detect_a_truncated_utf8_character.xl)
1. [核对 BOM 后读出 UTF-8 文件正文](09_read_a_utf8_file_after_a_bom_check.xl)

文件和网络输入使用 `Buffer` 保存原始字节。最后一课先确认 UTF-8 与 BOM，再按字节跳过标记，将剩余正文交给解码器。 [Windows 原版范例对照](../legacy-topics.md)
