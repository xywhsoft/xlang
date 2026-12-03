# XUI 编辑辅助与输入处理

[返回图形与界面路线](../../README.md#图形与界面) · [XUI 原版范例对照](../legacy-topics.md#编辑辅助与输入处理)

进入对应平台的发行目录后运行。需要 xlang 0.6.2 和配套的 XUI 3.0.0（ABI 2）。第 01 至 07 课可无窗口运行。第 08 至 15 课另需同一套发行包中的 XGE 3.0.0（ABI 2）、离屏图形后端和可用的系统字体。单独复制课例时，除第 04 和 05 课外，请带上同目录的 `fixture.xl`。离屏课还需 `graphics_fixture.xl`。

```powershell
./xl.exe run examples/learn/extlibs/xui/code-assistance/01_configure_bracket_matching_for_c.xl
```

```sh
./xl run examples/learn/extlibs/xui/code-assistance/01_configure_bracket_matching_for_c.xl
```

建议先学过 [代码编辑器的文档与选区](../code-editor/README.md)。该章介绍纯文档模型，本章从设置实际的 `CodeEdit` 控件开始，再观察输入、绘制和补全的不同阶段。每课开头列有预期输出和一道练习。

## 控件设置与文档命令

| 课程 | 观察点 |
| --- | --- |
| [01 配置语言和括号匹配](01_configure_bracket_matching_for_c.xl) | 选择 C 后，读回语言及括号匹配开关。 |
| [02 设置制表位](02_write_and_read_tab_columns.xl) | 观察制表位列数的变化。 |
| [03 读取缩略图宽度](03_measure_the_minimap_after_layout.xl) | 比较配置宽度与布局后缩略图实际占用的宽度。 |
| [04 对独立文档执行行注释](04_toggle_line_comments_in_a_standalone_document.xl) | 在纯文档和选区模型中执行注释命令，再用撤销命令还原。 |
| [05 给编辑命令加上只读约束](05_try_an_editing_command_under_a_readonly_policy.xl) | 检查命令被拒绝时的错误码和文档内容。 |
| [06 读取补全请求位置](06_read_the_completion_version_and_byte_position.xl) | 在含汉字和 emoji 的文本中读取文档版本与 UTF-8 字节偏移。 |
| [07 提交两处控件编辑](07_apply_two_widget_edits_as_one_operation.xl) | 同时替换两个范围，再读回更新后的光标。 |

## 输入阶段、绘制和辅助提示

| 课程 | 观察点 |
| --- | --- |
| [08 在预览阶段插入字符对](08_insert_paired_characters_in_the_input_preview.xl) | 用一次输入替换插入一对字符，并把光标放在中间。 |
| [09 比较预览与提交](09_observe_preview_and_commit_for_one_character.xl) | 一次 Unicode 输入在预览前后的光标偏移。 |
| [10 撤下输入回调](10_remove_an_input_handler_and_keep_default_editing.xl) | 核对撤下回调后的输入和预览次数。 |
| [11 为数字标记覆盖样式](11_override_styles_for_numeric_tokens_during_render.xl) | 在实际渲染过程中返回样式并记录数字范围。 |
| [12 按前缀显示本地候选](12_show_completion_items_for_the_current_prefix.xl) | 将候选与其附加字段按下标传入，核对可见项数。 |
| [13 核对补全结果的文档版本](13_reject_completions_for_an_old_document_version.xl) | 文档已更改时，旧请求的候选列表不会打开。 |
| [14 显示和关闭签名帮助](14_show_and_dismiss_parameter_signature_help.xl) | 设置签名的活动参数，并核对提示开关。 |
| [15 为字节范围显示手动提示](15_attach_a_manual_hint_to_a_utf8_span.xl) | 把说明附到一个汉字的字节范围，再关闭提示。 |

将语法表现与补全、悬停和签名帮助逐项练习的安排，参考了 Visual Studio Code 的语言配置和程序化语言特性文档。 [Language Configuration Guide](https://code.visualstudio.com/api/language-extensions/language-configuration-guide) · [Programmatic Language Features](https://code.visualstudio.com/api/language-extensions/programmatic-language-features)
