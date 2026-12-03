# XUI 文本编辑、查找与替换

[返回图形与界面路线](../../README.md#图形与界面) · [XUI 原版范例对照](../legacy-topics.md#文本编辑查找与替换)

从发行根目录运行下面的命令。课程使用 xlang 0.6.2 和发行目录配套的 XUI 3.0.0（ABI 2）。Windows 与 Linux 都可以在无桌面环境运行。使用控件的课程通过同目录的 `fixture.xl` 建立并关闭无窗口上下文，移动课程文件时请一起移动它。

```text
xl run examples/learn/extlibs/xui/edit-search/01_wrap_multiline_text.xl
```

每课开头写有预期输出和一个可验证的改动。按顺序练习时，先理解编辑框里的文本和选区，再处理普通文本里的匹配，最后让一次查找跨越多个编辑器。

## 从多行文本到编辑历史

| 课程 | 观察点 |
| --- | --- |
| [01 设置自动换行](01_wrap_multiline_text.xl) | 切换自动换行后仍能读回原来的两行。 |
| [02 按字节选择一个汉字](02_select_a_utf8_byte_range.xl) | 在 `a中b` 中，`中` 占据左闭右开的字节区间 `[1, 4)`。 |
| [03 删除、撤销和重做](03_undo_and_redo_a_deletion.xl) | 逐步观察三次编辑操作后的文本。 |
| [04 观察选区事件](04_observe_a_selection_event.xl) | 在 `Input` 回调中复制选区偏移，再到回调外使用。 |
| [05 在只读状态尝试删除](05_protect_a_readonly_selection.xl) | 开启只读后，调用删除选区仍可读回完整文本。 |

本节从显示与文本分离讲到选区、撤销和只读，参考了 Qt `QPlainTextEdit` 对这些操作的组织。 [Qt QPlainTextEdit](https://doc.qt.io/qt-6/qplaintextedit.html)

## 搜索独立文本

| 课程 | 观察点 |
| --- | --- |
| [06 查找完整单词](06_find_a_whole_word.xl) | 从指定字节开始，只匹配独立的 `cat`。 |
| [07 限制保留的结果](07_limit_retained_matches.xl) | 分别读出扫描到的总数和保存到序列的条数。 |
| [08 保留结果序列](08_retain_a_match_sequence.xl) | 关闭查询句柄后，已经取得的 `NativeSequence` 仍可读取。 |
| [09 展开正则替换模板](09_expand_a_regex_capture.xl) | 用 `$1` 把匹配里的数字放入一条替换文本。 |
| [10 复制匹配记录](10_copy_a_capture_record.xl) | 修改副本的捕获组终点，读回原记录和副本的两个值。 |
| [11 批量替换](11_replace_matches_in_text.xl) | 含汉字的字符串生成一份新结果，随后仍能读出原字符串。 |

正则课先取得匹配和捕获，再用捕获内容生成替换文本，参考了 Qt 对正则匹配与捕获组的讲解。XUI 的查找结果使用 UTF-8 字节偏移。 [Qt QRegularExpression](https://doc.qt.io/qt-6/qregularexpression.html)

## 编辑器与跨文档结果

| 课程 | 观察点 |
| --- | --- |
| [12 查找并读取编辑器的选区](12_find_and_select_in_codeedit.xl) | 区分命中后可读的选区与未命中的返回状态。 |
| [13 在编辑器里批量替换](13_replace_matches_in_codeedit.xl) | 核对替换次数和编辑器当前文本。 |
| [14 列出两份文档的结果](14_locate_matches_across_editors.xl) | 给编辑器命名，将结果中的行列转换成读者使用的编号。 |
| [15 激活一条搜索结果](15_activate_a_shared_search_result.xl) | 在激活回调中读取结果位置和预览。 |
| [16 编辑后刷新查找](16_refresh_results_after_an_edit.xl) | 编辑使共享结果失效，再次查询可取得新文本里的结果。 |
