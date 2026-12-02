# XGE 字体与文字成形

用固定字体创建实例，读取字形、轮廓和位图，再观察连字和自定义 Emoji。需要 XGE 3.0.0（ABI 2）。从仓库或平台发布目录的根目录执行课首的命令。所有课程用手动模式启动引擎，无需显示窗口。[启动命令](../../../README.md#开始运行)

## 获取字体和度量

1. [从内存中的字体面创建实例](01_create_a_font_from_memory.xl)
2. [用两种字号比较字形前进量](02_scale_a_glyph_advance.xl)
3. [从字体族中按字重选取字体面](03_resolve_a_face_from_a_family.xl)
4. [用共享句柄继续读原字体](04_keep_a_shared_font_reference.xl)
5. [观察字体加载完成回调](08_observe_a_font_load_callback.xl)
6. [请求系统等宽字体](14_load_a_system_monospace_font.xl)

## 读取和保存字形

1. [关闭字体后读取独立的轮廓路径](05_keep_an_outline_after_closing_a_font.xl)
2. [读取 CPU 字形位图的尺寸](06_inspect_a_rasterized_glyph.xl)
3. [从内存中的 XRF 恢复烘焙字形](07_restore_a_baked_font_from_memory.xl)

## 从文本得到字形序列

1. [观察连字把三个字节成形为一个字形](09_count_glyphs_after_shaping_a_ligature.xl)
2. [读取连字内部的光标位置](10_read_carets_inside_a_ligature.xl)
3. [关闭成形结果后读取保留的簇记录](11_read_a_retained_glyph_cluster.xl)
4. [查找最长的 Emoji 前缀](12_find_the_longest_emoji_prefix.xl)
5. [用自定义 Emoji 资源成形文本](13_shape_text_with_a_custom_emoji.xl)

保留同目录的 `font_fixture.xl` 和 `font_fixture.ttf`。字体是仓库 `lib/bindings/xge/examples/data/font_fixture.ttf` 中的生成夹具，与两平台原版范例的字体逐字节一致。系统等宽字体课还需要运行环境提供等宽字体，输出只检查像素尺寸和有效前进量。 [字体夹具来源](../../xui/document-view/FONT-NOTICE.md)

[原版 XGE 字体范例对照](../legacy-topics.md#字体与文字成形)
