# 文本

初次学习可以沿着 [清理](01_trim.xl) → [拆分](03_split.xl) → [拼接](07_join_fields.xl) 走一遍，再根据遇到的问题回到各组练习。下面链接按学习顺序排列。

## 清理和比较

先分清输入是空的、全是空白，还是只有两端需要清理。比较商品代码时，决定大小写是否重要。

- [去掉输入两端的空白](01_trim.xl)
- [区分空串和只含空白的输入](12_empty_or_blank.xl)
- [只清理标签的一端](13_trim_one_end.xl)
- [统一商品代码中英文字母的大小写](14_ascii_case.xl)
- [判断相等和排列先后](15_compare_codes.xl)

## 查找与替换

只需知道有没有时，用布尔结果。需要位置或数量时，再选用查找或计数函数。

- [检查文件名的开头、结尾和中间文字](16_check_filename.xl)
- [定位第一次和最后一次出现的字符](17_find_positions.xl)
- [计算互不重叠的子串个数](18_count_matches.xl)
- [查找并剔除一组分隔符](19_filter_characters.xl)
- [替换或删除整段文字](20_replace_words.xl)

## 字符和字节

先观察一个汉字占多少字节，再试着取出、插入或删除它。这里的字符指 Unicode 标量，组合文字或表情可能包含多个标量。

- [区分字符数与 UTF-8 字节数](02_utf8_length.xl)
- [从两端取出编号和单位](21_extract_parts.xl)
- [按起点和数量截取中间一段](22_slice_label.xl)
- [按位置插入和删除文字](23_edit_at_position.xl)
- [按字符反转字符串](24_reverse_text.xl)
- [读取同一位置上的字符和字节](25_character_or_byte.xl)
- [将字符串展开成字符和字节](26_chars_and_bytes.xl)

## ASCII 字符分类

从一位字符开始，再用循环验证整个商品编号。全角数字和汉字都在 ASCII 范围之外。

- [区分 ASCII 字母、数字和其他字符](37_letter_or_digit.xl)
- [检查 ASCII 十六进制字符](10_check_ascii_hex_digit.xl)
- [判断和转换单个字母的大小写](38_change_letter_case.xl)
- [区分水平空白与换行](39_horizontal_space.xl)
- [比较控制字符、空格与标点](40_visible_characters.xl)
- [用循环找出商品编号中的非法字符](41_validate_product_code.xl)

## 拆分、拼接和显示

用逗号分列时，缺少的备注也要保留位置。按空白读单词时，多个连续空格可以一起跳过。

- [按分隔符拆分文本](03_split.xl)
- [在拆分记录时保留缺失字段](27_split_empty_fields.xl)
- [拆分混用两种行尾的文本](06_split_lines.xl)
- [在字段之间插入分隔符](07_join_fields.xl)
- [用空白分隔单词](28_fields.xl)
- [分次输出一行文本](11_print_values_and_text.xl)
- [给列补齐宽度并画分隔线](29_pad_columns.xl)
- [给工单编号补前导零](08_format_ticket_number.xl)
- [把比例显示为百分比](09_format_percentage.xl)
- [用同一个函数格式化三种数字](30_format_by_type.xl)

## 网页中的普通文字

同一段文字放在正文和普通属性值里，用到的转义规则不同。下面只讨论这两个位置，脚本、样式和 URL 各有自己的规则。

- [在 HTML 正文中显示尖括号和与号](42_escape_html_text.xl)
- [为带引号的 HTML 属性值转义](43_escape_attribute.xl)

## 逐项读取

先对照上面几课的数组结果，再试着只取第一项。最后一课会用到[可空值和默认值](../../language/04-data/02_nullable_default.xl)。

- [逐个取出带空列的字段](33_iterate_columns.xl)
- [逐行读取并观察空行](34_iterate_lines.xl)
- [逐个读取单词](35_iterate_words.xl)
- [取出第一个单词后关闭迭代器](36_stop_reading.xl)

## 模式和相似度

按文件名的形状查找时可用通配符。要容许拼写差异，可以比较编辑距离。需要提取指定部分时，再练正则表达式。

- [用通配符匹配文件名](31_wildcard_filename.xl)
- [用编辑距离和相似度检查拼写](32_spelling_distance.xl)

## 正则表达式

先在商品编号中找数字，再要求整行符合规则。比较 `test` 和 `find` 的返回值，想想什么时候只需要一个布尔值。注意匹配位置使用 UTF-8 字节偏移。

- [判断是否包含数字和是否全是数字](44_search_or_validate.xl)
- [用正则找出第一段数字](04_find_number.xl)
- [从指定位置开始匹配](45_match_here.xl)
- [读取匹配的起点与终点字节偏移](46_match_offsets.xl)
- [把带点号的搜索词作为普通文字查找](47_literal_query.xl)
- [为重复使用的表达式设置忽略大小写](48_ignore_letter_case.xl)

## 从匹配中取值

把 `ORD-42` 分成订单类型和编号，再对照按编号读取与按名称读取。第 0 组保留完整匹配。

- [按编号读出整个匹配和两个分组](49_capture_groups.xl)
- [用命名捕获提取订单号](05_named_capture.xl)
- [区分可选分组缺席和捕获到空串](50_optional_group.xl)
- [在匹配前后按名称查询分组](51_group_names.xl)

## 读取多段内容

要读出规则命中的文字，用 `all`。要得到分隔符之间的片段，用 `split`。试着把逗号改成连续两个逗号，预测两种拆分方式各会留下哪些片段。

- [逐次取出文本中的所有数量](52_list_matches.xl)
- [关闭迭代器后查看已取出的匹配](53_match_snapshot.xl)
- [用多个分隔符拆分商品名称](54_split_on_separators.xl)
- [指定是否保留分隔符之间的空项](55_skip_empty_parts.xl)
- [拆分文本时保留分隔符及其位置](56_capture_separators.xl)

## 替换和重排

先给数量加方括号，再用分组调换字段顺序。需要计算新值时，回顾[函数](../../language/README.md)后试试回调。最后四课会用到[缓冲区](../05-bytes/README.md)或显式创建的替换器，可以留到第二遍。

- [限制替换次数并保留原匹配](57_replace_first.xl)
- [用分组引用调整两个字段的顺序](58_reorder_fields.xl)
- [用回调计算每次替换的新数量](59_replace_callback.xl)
- [将替换结果追加到已有的缓冲区](60_replace_into_buffer.xl)
- [用回调统一大小写并保存结果](61_callback_to_buffer.xl)
- [在替换器的回调内读取当前匹配](62_run_replacer.xl)
- [把替换器的输出写到缓冲区](63_run_replacer_to_buffer.xl)

## 一次检查多条规则

给每条商品规则分配一个数组下标。先找一条命中的规则，再取出所有命中的规则，最后定位写错的表达式。

- [检查一组规则中是否存在匹配](64_first_matching_rule.xl)
- [找出所有命中的规则编号](65_all_matching_rules.xl)
- [定位无法编译的正则规则](66_locate_invalid_rule.xl)

## 路径匹配

用 `/items/42` 练习一条规则，所有操作都在内存中完成。只学过[拆分文本](03_split.xl)也可以从这里开始。与正则表达式的捕获编号有一处差别，`Pattern` 的第 0 个捕获就是第一个占位符，整个输入另由 `input` 保存。

- [用一个占位符匹配商品编号](67_match_one_segment.xl)
- [从匹配结果读取第一个片段](68_read_segment.xl)
- [按名称选取中间的片段](69_name_segments.xl)
- [读取由多个片段组成的剩余路径](70_match_a_suffix.xl)
- [在固定前后缀之间取出中文名称](71_capture_boundaries.xl)
- [把点号设为分隔符](72_change_separator.xl)

## 多条路径规则

读规则时可以看到占位符的名称，读匹配结果时还能看到对应的值。试着预测 `/items/new` 会命中哪条规则，再交换优先级运行。

- [先查看规则中有几个命名片段](73_read_pattern.xl)
- [对照原始输入、规则和捕获值](74_describe_match.xl)
- [从多条规则中找出命中的一条](75_choose_pattern.xl)
- [让固定路径优先于通用规则](76_set_priority.xl)

## 更新路径规则

用构建器保存修改，用编译后的结果查询。固定规则只需编译一次。需要增删时，先保存每条规则的键，再比较更新前后的结果。

- [逐条添加规则并检查返回的键](77_add_rules.xl)
- [修改规则后保留旧版查询结果](78_update_rule.xl)
- [按键删除规则并清空其余规则](79_remove_rules.xl)
- [找出一组规则中漏写右花括号的位置](80_invalid_expression.xl)
- [确认批量添加失败后原规则仍有效](81_transactional_add.xl)
- [查看规则数量与编译资源限制](82_rule_limits.xl)

练习：给商品页面增加 `/items/{id}/price`，用 `find` 取出编号。先试 `/items/42/price`，再验证缺少编号的 `/items//price` 会返回 `null`。

[返回标准库](../README.md#文本)
