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

从 Windows 发行目录运行第一课。

```powershell
.\xl.exe run examples/learn/extlibs/xui/code-editor/01_count_utf8_bytes_and_lines.xl
```

从 Linux 发行目录运行同一课。

```sh
./xl run examples/learn/extlibs/xui/code-editor/01_count_utf8_bytes_and_lines.xl
```

每课源码开头给出预期输出和一个可以调整的输入。

已经学过基础控件时，可在[原版范例对照](../legacy-topics.md)里找到带窗口的代码编辑器展示。
