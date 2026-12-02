# ANSI 样式、列宽与对齐

使用 Windows 或 Linux x64 发行目录的 xlang 0.6.2 和 ANSI 1.0.0（ABI 1）。按课首命令运行。这组课输出纯文本或布尔值，普通终端与重定向日志中都可以核对预期结果。 [启动命令](../../README.md#开始运行)

## 从样式看到控制序列

1. [去除样式并保留正文](01_strip_style.xl)
1. [计算有颜色的文字占几列](02_display_width.xl)
1. [检查粗体文本后的复位序列](03_check_the_reset_after_bold_text.xl)
1. [对照调色板和 RGB 序列](04_compare_palette_and_rgb_controls.xl)

样式函数返回包含控制序列的字符串。终端解释这些序列，`strip` 可以提取用于明文日志的正文。 [ECMA-48 控制功能规范](https://ecma-international.org/publications-and-standards/standards/ecma-48/)

## 对齐、处理错误和检查光标指令

1. [比较 UTF-8 字节数和组合符的列宽](05_count_columns_for_a_combining_mark.xl)
1. [按列右对齐宽字符标签](06_align_a_styled_wide_label.xl)
1. [去掉日志里的终端标题序列](07_remove_a_title_sequence_from_saved_text.xl)
1. [处理超出调色板范围的编号](08_handle_an_out_of_range_palette_index.xl)
1. [在输出前检查光标移动序列](09_inspect_a_cursor_move_as_text.xl)

`displayWidth` 估算单行文本的终端列数。宽字符、组合符和控制序列的贡献各不相同，复合表情的实际列宽还取决于终端。包内 `extlibs/ansi/examples/ansi.xl` 把样式、颜色、光标和屏幕指令放在同一次运行中。 [Windows 原版范例对照](../legacy-topics.md)
