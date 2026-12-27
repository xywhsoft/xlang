# ANSI 样式、列宽与对齐

使用 Windows 或 Linux x64 发行目录中的 ANSI 1.0.0（ABI 1）。下面每一课只打印纯文本、数字或判断结果，可以用重定向日志核对。控制序列保存在字符串中，不会移动光标或清屏。 [启动命令](../../README.md#开始运行)

## 从样式看到控制序列

先给单词加上样式，再用 `strip` 还原正文。隐藏和删除线都不会移除原有文字。把一个字符串保存到文件前，先确定需要的是供终端解释的样式，还是普通正文。

- [从终端样式文本提取纯文本](01_strip_style.xl)
- [对照三种文字强调方式](10_emphasis.xl)
- [辨认隐藏和删除线样式中的原文](11_hidden_content.xl)
- [检查粗体文本后的样式复位](03_check_the_reset_after_bold_text.xl)
- [从反色和闪烁的提示中提取明文](12_status_styles.xl)

样式函数返回包含控制序列的字符串。`\x1b` 表示转义字符，`reset` 恢复默认样式。可以对照 [ECMA-48 控制功能规范](https://ecma-international.org/publications-and-standards/standards/ecma-48/)。

## 颜色与对齐

先比较文字颜色和背景颜色，再看调色板与 RGB。计算列宽时，比较同一标签加样式前后的宽度，并试着把英文字母换成汉字。

- [区分文字颜色和背景颜色](13_background_color.xl)
- [对照调色板编号和 RGB 序列](04_compare_palette_and_rgb_controls.xl)
- [用调色板编号或 RGB 指定背景](14_background_palette.xl)
- [处理越界的颜色编号](08_handle_an_out_of_range_palette_index.xl)
- [计算有颜色的文字占几列](02_display_width.xl)
- [区分 UTF-8 字节数与组合符列宽](05_count_columns_for_a_combining_mark.xl)
- [按终端列数对齐宽字符标签](06_align_a_styled_wide_label.xl)

## 对齐、处理错误和检查光标指令

先在纸上画一个终端窗口，给光标选好初始位置。对照移动指令的行数、列数和方向，再区分清除范围。最后把控制指令和正文组合起来，提取适合保存的明文。

- [检查光标移动序列的字节](09_inspect_a_cursor_move_as_text.xl)
- [按行和列相对移动光标](15_relative_cursor.xl)
- [比较换行并回到行首和指定列](16_move_to_column.xl)
- [区分清除行尾、整行和屏幕](17_erase_scope.xl)
- [给一次状态更新配对隐藏和恢复光标的指令](18_cursor_pair.xl)
- [把窗口标题与另存的日志内容分开](19_window_title.xl)
- [去掉日志中的终端标题序列](07_remove_a_title_sequence_from_saved_text.xl)

`displayWidth` 估算单行文本的终端列数。宽字符、组合符和控制序列的贡献各不相同，复合表情的实际列宽还取决于终端。包内 `extlibs/ansi/examples/ansi.xl` 把样式、颜色、光标和屏幕指令放在同一次运行中。 [Windows 原版范例对照](../legacy-topics.md)
