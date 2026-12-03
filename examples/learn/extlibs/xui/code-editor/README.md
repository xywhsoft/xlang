# XUI 代码编辑器的文档、选区与批处理

在装有 XUI 3.0.0（ABI 2）的 Windows 或 Linux 发行目录运行。课例直接创建文档、选区、折叠状态等对象，使用固定文本，无需窗口、字体或图形后端。

## 从文本到选区

先比较字符、字节和行数。XUI 文档的区间以 UTF-8 字节表示，包含起点并止于终点之前。行号和列号从零开始，课例用汉字核对字节偏移换成字符列的结果。

- [区分文档的字符数、字节数和行数](01_count_utf8_bytes_and_lines.xl)
- [在 UTF-8 字节偏移和行列之间换算](02_translate_utf8_offsets_to_line_and_column.xl)
- [用半开字节范围选择多字节字符](03_select_a_utf8_range_by_byte_offsets.xl)

## 编辑、撤销与查找

先在选区内替换词和缩进行，再用编辑组控制撤销粒度。随后观察文档变更回调，练习从上次匹配的末尾继续查找，用捕获组定位号码或替换多处文本。

- [选择光标所在的词并替换](04_select_one_word_and_replace_it.xl)
- [把选区覆盖的两行一起缩进](05_indent_selected_lines_as_one_operation.xl)
- [把两次修改合成一步撤销和重做](06_undo_and_redo_a_group_of_edits.xl)
- [用回调观察文本变化并取消订阅](07_observe_a_committed_text_change.xl)
- [从上一次的终点继续查找文字](08_find_the_next_plain_text_match.xl)
- [读取正则表达式捕获组的范围](09_read_a_regex_capture_range.xl)
- [使用捕获组替换多处匹配并一次撤销](10_replace_regex_matches_with_one_undo.xl)

## 同时提交与后台准备

准备批次时记录各文档的文本和版本。提交时再核对版本，过期的批次保留期间发生的修改。线程课把快照和文本交给工作线程，文档留在创建它的线程，准备好的载荷返回后再提交。

- [提交两份文档并单独撤销其中一份](11_commit_two_documents_and_undo_one.xl)
- [批量编辑过期时保留两份文档的现值](12_preserve_both_documents_when_a_batch_is_stale.xl)
- [在线程中准备变更并由文档线程提交](13_stage_a_batch_on_a_worker_and_commit_on_the_owner.xl)

## 折叠、词法标记与诊断

从可见行映射回原始行，接着观察词法标记发布到新版本后如何读取旧快照。最后把搜索高亮或诊断附到固定的字节范围，再按位置读回。

- [把折叠后的可见行映射回原文档](14_map_visible_rows_after_folding.xl)
- [重新发布词法标记后读取旧快照](15_keep_a_token_snapshot_after_republishing.xl)
- [从指定字节位置读取搜索高亮范围](16_capture_a_search_highlight_at_an_offset.xl)
- [为一个字节范围附上诊断并读回](17_attach_one_diagnostic_to_a_byte_range.xl)

## 视口、光标与页边栏

固定行高和字宽，让每个坐标都可以手算。先读可见行，再把行列换成光标坐标，或者从视口坐标反查文本位置。最后读布局快照、计算页边栏的宽度并查看行变更标记。

- [读取视口里的行与各行字节范围](18_read_only_the_rows_in_the_viewport.xl)
- [计算行列对应的光标位置并观察滚动](19_compute_a_caret_position_after_scrolling.xl)
- [把视口坐标换算为行列与字节偏移](20_turn_viewport_coordinates_into_a_text_offset.xl)
- [关闭文档后读回布局快照](21_read_layout_after_closing_its_document.xl)
- [用两条页边栏计算正文区域](22_measure_two_gutters_and_the_text_area.xl)
- [隐藏页边栏并核对让出的宽度](23_hide_a_gutter_and_recover_the_width.xl)
- [查看新增行并清除行变更标记](24_track_an_inserted_line_and_clear_its_marker.xl)

## 主题与编辑器命令

从标记种类找到主题样式，再比较带修饰键和不带修饰键的绑定。随后直接对文档执行全选，并把一段文本作为值交给自定义命令。

- [通过主题修改关键字标记的前景色](25_apply_a_foreground_to_keyword_tokens.xl)
- [按按键和完整修饰键集合查找命令](26_match_a_shortcut_with_its_exact_modifiers.xl)
- [在独立文档和选区模型中执行全选](27_execute_select_all_on_standalone_models.xl)
- [把文本参数传给自定义编辑器命令](28_pass_a_text_value_to_a_local_editor_command.xl)

## 语言注册、词法与折叠回调

通过文件后缀读回语言登记。接着分别用词法回调输出标记、用折叠回调计算行范围，再把正则词法规则与折叠回调注册给同一种语言。

- [从文件后缀找到已注册的语言](29_resolve_a_file_suffix_to_a_language.xl)
- [在词法回调中产生一个标记](30_emit_one_token_from_a_lexer_callback.xl)
- [让折叠回调使用文档的真实行数](31_compute_a_fold_range_from_the_document.xl)
- [给同一种语言注册正则词法和折叠回调](32_pair_regex_tokenization_with_a_fold_provider.xl)

## 补全与悬停

用本地规则生成补全候选。悬停课在编辑器关闭后从已保存的快照读取字节范围和说明。

- [按输入前缀返回本地补全候选](33_filter_local_completions_by_prefix.xl)
- [关闭编辑器后读取保留的悬停说明](34_read_hover_details_after_closing_the_editor.xl)

从 Windows 发行目录运行第一课。

```powershell
.\xl.exe run examples/learn/extlibs/xui/code-editor/01_count_utf8_bytes_and_lines.xl
```

从 Linux 发行目录运行同一课。

```sh
./xl run examples/learn/extlibs/xui/code-editor/01_count_utf8_bytes_and_lines.xl
```

每课源码开头给出预期输出和一个可以调整的输入。

接下来可在[编辑辅助与输入处理](../code-assistance/README.md)中练习输入回调、标记样式、补全版本和签名帮助。在[原版范例对照](../legacy-topics.md)中可以找到带窗口的完整演示。
