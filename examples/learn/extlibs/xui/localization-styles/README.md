# XUI 本地化、主题和样式

使用 Windows x64 或 Linux x64 发行目录中的 XUI 3.0.0（ABI 2）。每节短课创建自己的 XUI 上下文，关闭上下文后释放代理。短课在内存中检查译文和解析后的样式，可直接在无桌面环境运行。运行命令、预期输出和练习写在源码开头。

## 从译文编号到界面文字

1. [在中英文之间切换同一个译文编号](01_translate_a_builtin_label_id.xl)
2. [读取自定义语言包的代号和名称](02_inspect_a_custom_language_pack.xl)
3. [沿语言包的回退关系查找译文](03_fall_back_to_a_parent_translation.xl)
4. [切换语言后刷新现有标签](04_refresh_widget_text_after_switching_language.xl)
5. [枚举包内译文及其文本编号](05_enumerate_entries_with_their_text_ids.xl)
6. [清除当前覆盖并恢复回退译文](06_clear_an_override_and_restore_the_fallback.xl)
7. [观察活动语言的修订及已读取文字](07_detect_a_change_to_the_active_translation.xl)

`Language.text` 读取该包自己的条目，`Context.translate` 从当前语言开始查找。第 3、6 课对照回退与清除覆盖。第 4 课用 `setText` 更新由应用设置的标签。译文编号和动态切换的教学结构参考了 Qt 的本地化文档。 [Qt 文本翻译指南](https://doc.qt.io/qt-6/i18n-source-translation.html)

## 从默认主题到状态样式

8. [修改一项主题色并保留背景色](08_change_one_theme_color.xl)
9. [检查属性描述符中的值类型](09_check_the_type_of_a_style_property.xl)
10. [给同一控件类型设置共享颜色](10_share_a_color_rule_by_widget_type.xl)
11. [只给选中的实例应用样式类](11_apply_a_class_to_one_instance.xl)
12. [从父级命名样式继承颜色](12_inherit_a_property_from_a_named_style.xl)
13. [用一项内联值覆盖样式类](13_override_a_class_with_one_inline_value.xl)
14. [只在禁用状态应用一条类规则](14_apply_a_class_rule_when_a_widget_is_disabled.xl)

主题给上下文一套默认值。类型规则、命名样式、样式类与内联值可以指定更窄的范围。课例用 XUI 的属性描述符和 `getResolvedStyleProperty` 检查实际解析值。样式规则调用中，同一下标对应一项属性。颜色用 `0xRRGGBBAA` 表示，末尾字节是 alpha。类型、类和状态的编排参考了 Qt 的样式表教学结构。 [Qt 样式规则指南](https://doc.qt.io/qt-6/stylesheet-syntax.html)

两端各自保留五份[原版程序对照](../legacy-topics.md#本地化主题与样式)。`localization_entries.xl` 直接打印译文，其余四份原版在窗口中显示标签、主题或样式效果，需要可用桌面和字体。
