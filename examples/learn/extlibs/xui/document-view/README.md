# XUI 文档视图与编辑器

先用[文档模型课程](../document-model/README.md)熟悉事务、快照和源码位置，再学习视图怎样持有文档，编辑器怎样修改文档，以及文字如何得到布局坐标。

需要 XUI 3.0.0（ABI 2）。从仓库或对应平台发布目录的根目录运行源码顶部的命令。课例使用无窗口上下文，通过固定输入查询视图、派发一次更新或计算布局。 [启动命令](../../../README.md#开始运行)

## 绑定文档与控件类型

视图持有文档引用。切换文档后，以前取得的持有式句柄仍可读取原模型。

1. [从视图取得它正在显示的文档](01_read_the_document_that_a_view_displays.xl)
2. [切换视图文档后继续读取旧句柄](02_switch_the_document_without_invalidating_an_old_handle.xl)
3. [在控件类型表中查询编辑器的继承关系](03_ask_whether_an_editor_is_also_a_view.xl)

## 源码编辑与事件

源码模式的选区单位是 UTF-8 字节。只读和命令状态用于控制界面，事件可在更新时报告变化。

1. [在同一个编辑器中比较显示文本和 Markdown 源码](04_read_source_text_or_display_text_by_editor_mode.xl)
2. [在源码模式中按 UTF-8 字节选择一个字](05_select_one_utf8_character_in_source_mode.xl)
3. [只读时查询删除和全选命令](06_query_edit_commands_in_read_only_mode.xl)
4. [通过编辑器替换选中的源码文字](07_replace_the_selected_source_text.xl)
5. [用编辑事件读取字节数而不捕获正文](08_read_changed_byte_count_without_capturing_text.xl)
6. [从视图查询结果中激活一处匹配](09_activate_one_of_a_views_find_results.xl)

## 布局与几何

使用同一快照计算选区和光标的位置。最后给渲染器提供可重复的字体输入。

1. [为跨段选区计算矩形](10_collect_rectangles_for_a_text_selection.xl)
2. [从光标矩形坐标反查文本节点](11_map_a_caret_rectangle_back_to_a_text_node.xl)
3. [布局时用字体解析回调提供本地字体](12_provide_a_local_font_during_document_layout.xl)

源码编辑和文字布局使用项目生成的字体夹具。与源码一同保留 `font_fixture.ttf`，即可在关闭系统字体的上下文中运行。最后一课用同一夹具观察字体解析回调。 [夹具来源说明](FONT-NOTICE.md)

[原版 XUI 文档范例](../legacy-topics.md#文档视图与编辑器) · [Windows 无窗口范例](legacy-windows-headless.md)
