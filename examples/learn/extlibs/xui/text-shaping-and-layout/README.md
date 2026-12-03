# XUI 文字塑形、换行与富文本

先从短字符串观察 UTF-8 字节怎样对应塑形簇和光标，再控制行宽、行距和高度。掌握布局查询后，可以把同一份布局画到表面，并从富文本视图中跨样式选择文字。

## 运行条件

需要 xlang 0.6.2、XUI 3.0.0（ABI 2）及发行包的随附依赖。课程使用本目录的固定测试字体，不读取系统字体。第 13、14、17 课还需要 XGE 3.0.0（ABI 2）和离屏图形后端。Linux 图形验收可使用 X11 会话或 Xvfb。请保留本目录的辅助源码和字体。 [字体来源](FONT-NOTICE.md)

从对应发行根目录运行第一课。

```powershell
./xl.exe run examples/learn/extlibs/xui/text-shaping-and-layout/01_shape_a_short_string_and_read_its_metrics.xl
```

```sh
./xl run examples/learn/extlibs/xui/text-shaping-and-layout/01_shape_a_short_string_and_read_its_metrics.xl
```

第一课先输出来源字节数 `2`，再输出 `true true`，分别表示宽度和行高均为正值。每课源码开头列出预期输出及练习。

## 塑形簇与光标位置

| 课程 | 观察点 |
| --- | --- |
| [塑形一段短文字并读取尺寸](01_shape_a_short_string_and_read_its_metrics.xl) | 分别读取来源字节数、宽度和行高。 |
| [读取每个塑形簇的 UTF-8 字节范围](02_inspect_utf8_ranges_in_a_shape.xl) | 更换中间的多字节字符，再读各簇的起止位置。 |
| [读取塑形结果中的连字内部光标](03_inspect_internal_carets_in_a_shaped_run.xl) | 观察连字内部保留的字节位置。 |
| [比较组合附标所在的塑形簇](04_keep_a_combining_mark_in_its_cluster.xl) | 观察基础字母和附标共用的字节区间。 |
| [关闭原句柄后从共享句柄读取塑形结果](05_keep_shape_geometry_in_an_independent_handle.xl) | 共享句柄持有同一次塑形的结果。 |

## 排版与离屏绘制

| 课程 | 观察点 |
| --- | --- |
| [读取两行排版结果的字节范围](06_read_byte_offsets_of_two_explicit_lines.xl) | 比较换行前后的行偏移和字节数。 |
| [根据测量宽度逐字换行](07_wrap_letters_using_a_measured_width.xl) | 用一个字形的实测宽度设定列宽。 |
| [比较按词换行与不自动换行](08_compare_word_wrap_and_unwrapped_text.xl) | 用行数和折行类型核对不同模式。 |
| [用新文字重置已有的布局](09_reset_an_existing_layout_with_new_text.xl) | 更新布局内容并重新查询行数。 |
| [测量增加行距后第二行的位置变化](10_measure_the_added_distance_between_two_lines.xl) | 比较调整前后的同一行纵坐标。 |
| [观察高度限制是否截断排版](11_detect_truncation_from_a_height_limit.xl) | 对照高度上限、保留行数与截断标记。 |
| [直接测量文字而不持有布局对象](12_measure_text_without_keeping_a_layout.xl) | 比较字号一致的短字符串所占尺寸。 |
| [把排版结果绘制到离屏表面](13_draw_a_measured_layout_onto_a_surface.xl) | 比较绘制前后的 RGBA 像素。 |
| [移动布局的绘制起点并定位像素变化](14_move_the_same_layout_to_a_different_draw_origin.xl) | 分别核对目标表面左右两半。 |

## 富文本视图与片段

| 课程 | 观察点 |
| --- | --- |
| [在文档视图中跨两个样式区间建立选区](15_select_across_two_rich_text_runs.xl) | 用两段文字的端点组成一个选区，再读回选中的内容。 |
| [只把选中的粗体区间导出为片段](16_export_only_the_bold_run_as_a_fragment.xl) | 核对导出片段保留的样式和范围。 |
| [加入文本区间后重新绘制文档视图](17_render_a_document_view_after_adding_text_runs.xl) | 更新文档后对照同一视图在离屏表面的两次渲染。 |

课程先观察输入与塑形结果的关系，再把排版查询和实际绘制分成可验证的步骤。编排参考 [HarfBuzz 的塑形簇说明](https://harfbuzz.github.io/clusters.html)与 [Qt QTextLayout 文档](https://doc.qt.io/qt-6/qtextlayout.html)。

[查看原版范例对照](../legacy-topics.md#文字塑形换行与富文本)
