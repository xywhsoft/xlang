# XUI 原版范例对照

[返回图形与界面路线](../README.md#图形与界面)

左列从 Windows 或 Linux 发行目录中的 `examples/xui/` 开始。短课使用无窗口控件树，带窗口的原版范例需要可用的图形显示环境和同目录的 `_window.xl`。

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `widget_inspect.xl` | [读出控件的局部和视口坐标](02_read_widget_world_position.xl) | 原版在指定视口点查询控件，读取深度和宽度，也无需窗口。 |
| `basic.xl` | [按列安排控件位置](03_lay_out_a_column.xl)、[派发指针点击](04_route_button_click.xl) | 原版手动定位按钮、标签和开关，在窗口中查看状态变化。 |
| `button.xl` | [让按钮响应指针点击](04_route_button_click.xl) | 原版在窗口中用真实点击更新按钮文字。 |
| `widget_user_data.xl` | [在回调中读取触发按钮的条目编号](04_route_button_click.xl) | 原版将取出的条目编号用于更新窗口文字。 |
| `widget_measure.xl` | [计算受宽度约束的内容大小](05_measure_with_a_constraint.xl) | 原版在窗口中测量带字体的标签，再据结果定位它。 |
| `widget_callback_snapshot.xl` | [将测量回调迁移到另一个控件](06_reuse_measurement_callback.xl) | 原版独立演示回调快照，与窗口和字体无关。 |
| `code_document.xl` | [字符、字节和行数](code-editor/01_count_utf8_bytes_and_lines.xl)、[字节与行列换算](code-editor/02_translate_utf8_offsets_to_line_and_column.xl)、[编辑组](code-editor/06_undo_and_redo_a_group_of_edits.xl)、[变更回调](code-editor/07_observe_a_committed_text_change.xl) | 原版在同一文档中展示编辑组回调、撤销和重做。 |
| `code_models.xl` | [用字节范围选中文本](code-editor/03_select_a_utf8_range_by_byte_offsets.xl)、[选词并替换](code-editor/04_select_one_word_and_replace_it.xl) | 原版还为关键字设置主题颜色。 |
| `code_edit_models.xl` | [选择多字节文字](code-editor/03_select_a_utf8_range_by_byte_offsets.xl) | 原版使用窗口里编辑器持有的文档和选区。 |
| `code_editing.xl` | [选词并替换](code-editor/04_select_one_word_and_replace_it.xl)、[选中多行缩进](code-editor/05_indent_selected_lines_as_one_operation.xl) | 原版继续用同一选区切换行注释。 |
| `code_search.xl` | [继续查找文字](code-editor/08_find_the_next_plain_text_match.xl)、[找出捕获组](code-editor/09_read_a_regex_capture_range.xl) | 原版在同一份带中文前缀的文档中做两种查找。 |
| `code_replace.xl` | [替换捕获组并一次撤销](code-editor/10_replace_regex_matches_with_one_undo.xl) | 原版同时演示纯文字替换和正则替换。 |
| `code_document_batch.xl` | [两文档提交和单独撤销](code-editor/11_commit_two_documents_and_undo_one.xl)、[过期提交保留原值](code-editor/12_preserve_both_documents_when_a_batch_is_stale.xl) | 原版在两份文档里分别撤销同一批次的各自修改。 |
| `code_document_batch_worker.xl` | [后台准备载荷并在原线程提交](code-editor/13_stage_a_batch_on_a_worker_and_commit_on_the_owner.xl) | 原版用后台线程准备两份文档的修改。 |
| `code_folding.xl`、`code_editor_folding.xl` | [把可见行映射回原文档](code-editor/14_map_visible_rows_after_folding.xl) | 窗口版可点击折叠边栏展开代码。 |
| `code_tokens.xl`、`code_editor_tokens.xl` | [发布新版本后读取旧快照](code-editor/15_keep_a_token_snapshot_after_republishing.xl) | 窗口版复用编辑器持有的标记缓冲并读取其中的标记。 |
| `code_annotations.xl`、`code_editor_annotations.xl` | [定位搜索高亮](code-editor/16_capture_a_search_highlight_at_an_offset.xl)、[读回诊断](code-editor/17_attach_one_diagnostic_to_a_byte_range.xl) | 窗口版还在边栏保存书签。 |
| `code_diagnostics.xl` | [为字节范围附上诊断](code-editor/17_attach_one_diagnostic_to_a_byte_range.xl) | 原版按编辑器版本发布诊断，通过悬停查看详细消息。 |
