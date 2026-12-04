# XUI 原版范例对照

[返回图形与界面路线](../README.md#图形与界面)

左列从 Windows 或 Linux 发行目录中的 `examples/xui/` 开始。短课使用无窗口控件树，带窗口的原版范例需要可用的图形显示环境和同目录的 `_window.xl`。Windows 的图册副本也有[控件图册对照](control-states/legacy-windows-gallery.md)。

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `widget_inspect.xl` | [读出控件的局部和视口坐标](02_read_widget_world_position.xl) | 原版在指定视口点查询控件，读取深度和宽度，也无需窗口。 |
| `basic.xl` | [按列安排控件位置](03_lay_out_a_column.xl)、[派发指针点击](04_route_button_click.xl) | 原版手动定位按钮、标签和开关，在窗口中查看状态变化。 |
| `button.xl` | [让按钮响应指针点击](04_route_button_click.xl) | 原版在窗口中用真实点击更新按钮文字。 |
| `widget_user_data.xl` | [在回调中读取触发按钮的条目编号](04_route_button_click.xl) | 原版将取出的条目编号用于更新窗口文字。 |
| `widget_measure.xl` | [计算受宽度约束的内容大小](05_measure_with_a_constraint.xl) | 原版在窗口中测量带字体的标签，再据结果定位它。 |
| `widget_callback_snapshot.xl` | [将测量回调迁移到另一个控件](06_reuse_measurement_callback.xl) | 原版独立演示回调快照，与窗口和字体无关。 |

## 页面布局与滚动

要让窗口原版在绘制一帧后自动退出，可以把环境变量 `XUI_EXAMPLE_FRAMES` 设为 `1`。运行时找不到字体时，可通过 `XUI_EXAMPLE_FONT` 指定本地字体文件。

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `label.xl` | [替换标签文字](layout-scroll/01_replace_the_text_of_a_label.xl) | 原版在窗口中显示两个独立标签。 |
| `widget.xl` | [移动容器并核对子控件位置](layout-scroll/02_move_a_group_without_repositioning_its_child.xl) | 原版把按钮定位到透明容器的局部坐标。 |
| `panel.xl` | [把按钮放进面板客户区](layout-scroll/03_put_a_button_in_a_panel_client.xl) | 原版展示标题与客户区内部的按钮。 |
| `separator.xl` | [设置分隔线的方向、粗细和颜色](layout-scroll/04_set_the_orientation_of_a_separator.xl) | 原版让两行文字夹着一条分隔线。 |
| `window.xl` | [核对浮层窗口的开启与关闭](layout-scroll/05_open_a_window_on_the_floating_layer.xl) | 原版还可以拖动窗口、调整边缘和访问客户区按钮。 |
| `splitlayout.xl` | [计算固定栏、分隔条和伸缩栏的宽度](layout-scroll/06_split_a_fixed_panel_from_a_growing_panel.xl) | 原版拖动分隔条改变两栏大小。 |
| `scrollbar.xl` | [读回滚动条的页长和位置](layout-scroll/07_read_the_page_and_value_of_a_scrollbar.xl) | 原版把水平滚动条与页长放在单独窗口中展示。 |
| `scrollframe.xl` | [查看内容何时需要滚动条](layout-scroll/08_find_when_a_scroll_frame_needs_a_bar.xl) | 原版把十二行标签放进滚动框的视口。 |
| `scrollview.xl` | [限制滚动偏移](layout-scroll/09_limit_an_offset_to_the_content_bounds.xl)、[把指定行移进视口](layout-scroll/10_scroll_a_row_into_the_viewport.xl) | 原版的按钮根据最后一行的内容矩形计算滚动位置。 |
| `canvas.xl` | [从画布读回标记和背景](layout-scroll/12_read_a_saved_mark_from_a_canvas.xl) | 原版画出矩形和圆，还可以按住鼠标继续画线。 |
| `scroll_snapshot.xl` | [对比滚动前后的画布坐标](layout-scroll/11_convert_a_canvas_point_after_scrolling.xl) | 原版无需窗口，输出画布尺寸及已经生效的偏移。 |
| `_window.xl` | [在图形回调中创建并读取画布](layout-scroll/12_read_a_saved_mark_from_a_canvas.xl) | 这是窗口原版共同导入的模块，负责字体、布局、绘制及有限帧数测试。 |

## 菜单、工具栏与命令

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `menu.xl` | [读回菜单文字和命令编号](command-controls/01_keep_a_menu_command_id_separate_from_its_label.xl)、[提交高亮项并核对回调](command-controls/04_receive_a_selected_command_and_toggle_its_check.xl) | 原版点击按钮打开菜单，选择后把命令编号写到标签。 |
| `menu_items.xl` | [修改菜单勾选位](command-controls/02_change_only_the_checked_bit_of_a_menu_item.xl)、[成批替换菜单项并挂接子菜单](command-controls/03_replace_menu_rows_and_attach_a_submenu.xl) | 原版在同一批列数据里同时设置快捷键、启用位与子菜单。 |
| `menubar.xl` | [把菜单挂到菜单栏项目](command-controls/05_attach_a_menu_to_one_menu_bar_item.xl)、[按下标开关菜单](command-controls/06_open_and_close_the_menu_at_a_bar_index.xl) | 原版从文件菜单选中命令后更新页面文字。 |
| `toolbar.xl` | [读回按钮提示](command-controls/07_read_a_toolbar_hint_and_command_id.xl)、[读取溢出范围](command-controls/08_read_commands_hidden_in_toolbar_overflow.xl)、[将隐藏命令交给菜单](command-controls/09_send_a_hidden_toolbar_command_through_a_menu.xl) | 原版在溢出回调中建立菜单，并把它定位到工具栏末端。 |
| `statusbar.xl` | [更新状态栏文字](command-controls/10_update_text_in_the_status_bar.xl)、[限制进度值的范围](command-controls/11_clamp_status_progress_to_its_range.xl) | 原版同时展示文字项和进度条。 |
| `popup.xl` | [把弹层定位到所属按钮](command-controls/12_anchor_a_popup_to_its_owner.xl) | 原版用按钮打开弹层，可以点击外部或按 Esc 关闭。 |
| `poll_event.xl` | [读取并派发一条视口事件](command-controls/13_poll_one_viewport_event_before_dispatching_it.xl) | 原版在访问回调中识别视口事件。 |
| `event_diagnostics.xl` | [保存一条命令事件的诊断](command-controls/14_capture_a_trace_for_one_routed_command.xl) | 原版把原始诊断正文打印到终端。 |

## 本地化、主题与样式

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `localization.xl` | [查找内置译文](localization-styles/01_translate_a_builtin_label_id.xl)、[刷新标签](localization-styles/04_refresh_widget_text_after_switching_language.xl) | 原版选择自定义语言包并把实际译文放进窗口。 |
| `localization_entries.xl` | [检查自定义语言包](localization-styles/02_inspect_a_custom_language_pack.xl)、[枚举文本编号](localization-styles/05_enumerate_entries_with_their_text_ids.xl) | 原版从终端读出复制和粘贴的自定义译文。 |
| `theme.xl` | [改动一项主题色](localization-styles/08_change_one_theme_color.xl)、[按状态应用样式](localization-styles/14_apply_a_class_rule_when_a_widget_is_disabled.xl) | 原版保留默认主题的其余值，并让读者依次悬停和按下按钮。 |
| `style_rules.xl` | [应用样式类](localization-styles/11_apply_a_class_to_one_instance.xl)、[对照内联覆盖](localization-styles/13_override_a_class_with_one_inline_value.xl) | 原版在同一窗口对照普通实例与添加样式类的实例。 |
| `widget_type_style.xl` | [核对属性描述符](localization-styles/09_check_the_type_of_a_style_property.xl)、[用类型共享规则](localization-styles/10_share_a_color_rule_by_widget_type.xl) | 原版显示两只按钮共用的类型样式。 |

## 文本编辑、查找与替换

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `textedit.xl` | [设置自动换行](edit-search/01_wrap_multiline_text.xl)、[按字节选择一个汉字](edit-search/02_select_a_utf8_byte_range.xl) | 在原版窗口中输入多行文字并改变宽度，查看显示换行与文本选区。 |
| `edit_events.xl` | [观察选区事件](edit-search/04_observe_a_selection_event.xl) | 原版用 `Input` 打印中文选区对应的两个字节偏移。 |
| `find_matches.xl` | [限制保留的结果](edit-search/07_limit_retained_matches.xl)、[展开正则替换模板](edit-search/09_expand_a_regex_capture.xl)、[批量替换](edit-search/11_replace_matches_in_text.xl) | 原版在同一份带汉字前缀的输入上比较匹配、捕获展开和批量替换。 |
| `search_value.xl` | [复制匹配记录](edit-search/10_copy_a_capture_record.xl) | 原版从空的结果记录开始，手动填写捕获位置再比较副本。 |
| `edit_search.xl` | [查找并读取编辑器的选区](edit-search/12_find_and_select_in_codeedit.xl)、[在编辑器里批量替换](edit-search/13_replace_matches_in_codeedit.xl) | 原版用同一个 CodeEdit 核对搜索数量、替换后的正文和随后的未命中状态。 |
| `shared_find.xl` | [列出两份文档的结果](edit-search/14_locate_matches_across_editors.xl)、[激活一条搜索结果](edit-search/15_activate_a_shared_search_result.xl)、[编辑后刷新查找](edit-search/16_refresh_results_after_an_edit.xl) | 原版展示两种编辑器注册入口，并从结果取回具体编辑器后修改它。 |

## 单行输入、装饰与标签

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `input.xl` | [在两端添加装饰](line-input/02_add_leading_and_trailing_decorations.xl)、[点击尾端清空按钮](line-input/06_clear_text_by_clicking_a_decoration.xl) | 原版窗口里可以直接编辑 UTF-8 文字，再点击尾端按钮。 |
| `input_decorations.xl` | [把纹理交给装饰](line-input/07_let_a_decoration_retain_its_texture.xl)、[在回调里绘制装饰](line-input/08_paint_into_a_decoration_rectangle.xl) | 原版同时显示文字、清空按钮、纹理和自绘色块。 |
| `input_callbacks.xl` | [组合修饰键和按键](line-input/10_bind_the_modifier_and_key_to_a_callback.xl)、[注销一个快捷键](line-input/11_unregister_a_shortcut.xl) | 点击原版按钮或按 Ctrl+F2 可观察状态文字，它也注册了底层错误通知。 |
| `input_events.xl` | [将文字送给焦点控件](line-input/09_deliver_text_to_the_focused_input.xl)、[复用插入命令](line-input/12_reuse_one_insert_command_from_two_paths.xl) | 原版通过按钮和快捷键执行同一个心形字符插入命令。 |
| `taginput.xl` | [初始化并读回标签](line-input/13_initialize_and_read_named_tags.xl)、[把草稿提交为标签](line-input/14_turn_a_tag_draft_into_a_committed_tag.xl)、[删除标签并接收通知](line-input/15_remove_a_tag_and_observe_the_new_count.xl) | 原版窗口里可按回车提交草稿，或点击标签上的关闭按钮。 |

## 消息列表、消息框与通知

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `message_nodes.xl` | [按下标读消息各列](messages-and-notifications/02_read_a_row_from_message_columns.xl)、[折叠辅助消息](messages-and-notifications/03_collapse_an_auxiliary_message.xl) | 无窗口原版用平行列登记一条主体消息和一条辅助消息，再读回辅助消息的标题。 |
| `messagelist.xl` | [按编号追加文字](messages-and-notifications/01_append_text_to_an_existing_message.xl)、[在选择回调中读编号](messages-and-notifications/04_copy_the_selected_message_id_in_a_callback.xl) | 原版在窗口中选择消息并把发送人和正文显示在标签上。 |
| `message_renderer.xl` | [自绘系统消息并采样](messages-and-notifications/05_paint_a_system_message_and_sample_its_color.xl) | 原版同屏展示普通消息和自绘的系统消息背景。 |
| `msgbox.xl` | [读回按钮结果](messages-and-notifications/08_read_the_result_of_a_clicked_message_box_button.xl)、[通过 Esc 取消](messages-and-notifications/10_cancel_a_modal_message_box_with_escape.xl) | 原版把确定或取消的结果反馈到窗口标签。 |
| `msgtip.xl` | [配置短提示](messages-and-notifications/11_configure_a_short_hint_before_showing_it.xl)、[观察短提示到期](messages-and-notifications/13_expire_a_short_hint_with_fixed_update_steps.xl) | 原版点击按钮后显示一个两秒的提示。 |
| `toast.xl` | [按编号关闭通知](messages-and-notifications/15_dismiss_one_notification_by_its_id.xl)、[观察待显示通知进入活动区](messages-and-notifications/16_admit_a_pending_notification_after_dismissal.xl) | 原版反复点击按钮即可堆叠通知，也可点击关闭。 |

## 图标与资源

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `asset_names.xl` | [按名称定位图集区域](icon-assets/01_find_a_named_region_in_the_builtin_atlas.xl)、[查验矢量图标的名称](icon-assets/02_test_whether_a_builtin_vector_name_exists.xl) | 原版在无窗口环境中打印两套内置名称。 |
| `icon_memory.xl` | [从内存登记一个 SVG](icon-assets/08_register_svg_bytes_from_memory.xl)、[用编号设置当前图标](icon-assets/11_select_an_icon_by_its_id.xl) | 原版在窗口中切换圆形和正方形。 |
| `icon_file.xl` | [预备文件 SVG](icon-assets/09_prepare_a_file_svg_for_a_requested_size.xl)、[读取 PNG 尺寸](icon-assets/10_read_the_size_of_a_raster_icon.xl) | 原版展示批量登记，以及通过已经加载的 Surface 共享位图。需要原目录中的 SVG 和 PNG 文件。 |
| `icon_picker.xl` | [生成选择器文字](icon-assets/12_format_the_selected_icon_in_a_callback.xl)、[点击弹层网格](icon-assets/13_choose_an_icon_through_a_popup_cell.xl) | 原版在窗口里从三种形状中选择，并用回调提供显示名。 |
| `icon_custom.xl` | [采样自绘图标](icon-assets/14_sample_a_custom_painted_icon.xl) | 原版自绘底色、边框，再把预先登记的三角形叠到图标里。 |
| `icon_user_data.xl` | [让别名拥有独立的业务数据](icon-assets/06_keep_alias_user_data_independent.xl) | 原版打印图标和别名携带的两种数据，无需窗口。 |
| `inventory_icons.xl` | [让两个库存槽共享同一位图](icon-assets/15_share_one_surface_between_two_inventory_slots.xl) | 原版关闭最初的位图句柄后，窗口里的两个库存槽仍显示图标。 |

## 颜色、日期与文件选择

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `colorpicker.xl` | [读回 RGBA 分量](pickers-and-dialogs/01_read_the_four_rgba_channels.xl)、[展开面板并定位色格](pickers-and-dialogs/06_locate_the_palette_in_an_open_popup.xl) | 点击原版的色块，打开面板并调节颜色。 |
| `datepicker.xl` | [显示固定日期](pickers-and-dialogs/07_display_a_fixed_calendar_date.xl)、[在展开的日历里找日期](pickers-and-dialogs/12_open_the_calendar_and_locate_a_day.xl) | 原版从当前日期开始，可展开日历选择另一日。 |
| `filedialog.xl` | [复制确认后的路径](pickers-and-dialogs/15_copy_the_accepted_file_path.xl)、[处理取消选择](pickers-and-dialogs/16_handle_a_cancelled_file_selection.xl) | 在原版窗口中点击按钮，确认时显示所选路径，取消时更新提示。 |

## 编辑辅助与输入处理

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `codeedit.xl` | [配置语言和括号匹配](code-assistance/01_configure_bracket_matching_for_c.xl)、[设置制表位](code-assistance/02_write_and_read_tab_columns.xl)、[读回缩略图宽度](code-assistance/03_measure_the_minimap_after_layout.xl) | 原版显示较长的 C 文本，可移动光标并拖动右侧缩略图。 |
| `standalone_code_commands.xl` | [对独立文档添加行注释并撤销](code-assistance/04_toggle_line_comments_in_a_standalone_document.xl)、[给编辑命令加只读约束](code-assistance/05_try_an_editing_command_under_a_readonly_policy.xl) | 原版执行全选、注释和撤销，按顺序打印两个文档内容。 |
| `code_input_handler.xl` | [在输入预览中插入字符对](code-assistance/08_insert_paired_characters_in_the_input_preview.xl)、[比较预览与提交](code-assistance/09_observe_preview_and_commit_for_one_character.xl) | 在原版窗口中手动输入左括号，观察光标在括号对里的位置。 |
| `code_token_style.xl` | [为数字标记覆盖样式](code-assistance/11_override_styles_for_numeric_tokens_during_render.xl) | 原版窗口里可比较关键字和两个数字的前景色。 |
| `code_assist.xl` | [读出补全请求的位置](code-assistance/06_read_the_completion_version_and_byte_position.xl)、[显示和关闭签名帮助](code-assistance/14_show_and_dismiss_parameter_signature_help.xl) | 原版创建离屏编辑器，打印初始请求位置后检查签名帮助是否已打开。 |

## 停靠面板与布局恢复

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `dockpanel.xl` | [共用标签窗格](dock-layout/03_put_two_windows_in_one_pane.xl)、[选中标签](dock-layout/04_choose_the_active_tab_in_a_pane.xl)、[查询标签滚动按钮](dock-layout/08_inspect_tab_scroll_buttons_when_tabs_overflow.xl) | 原版把十个检查器窗口加入同一窗格，可在窗口中操作溢出的标签栏。 |
| `dock_queries.xl` | [拆分窗格](dock-layout/05_split_a_pane_to_place_tools_alongside.xl)、[指定侧栏宽度](dock-layout/06_give_a_side_region_a_pixel_width.xl)、[查询放置位置](dock-layout/07_query_a_drop_target_in_dock_coordinates.xl) | 原版还打印窗口快照、宿主控件及实际渲染树中第一个节点的几何。 |
| `dock_state.xl` | [比较布局快照](dock-layout/13_count_floating_windows_in_a_saved_snapshot.xl)、[恢复隐藏前的布局](dock-layout/14_restore_a_layout_after_hiding_a_window.xl)、[核对窗口业务数据](dock-layout/15_restore_layout_while_retaining_current_window_data.xl) | 原版在同一窗口内保存、隐藏并恢复属性面板，再读出快照数量。 |

## 工具提示与本地链接

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `widget_tooltip.xl` | [设置静态提示](tooltips/01_set_a_static_tooltip.xl)、[设置锚点和偏移](tooltips/02_set_an_anchor_and_read_its_offsets.xl)、[核对悬停延迟](tooltips/06_advance_hover_time_to_open_a_tip.xl) | 把光标放到原版按钮上，原版会在按钮右侧显示提示。 |
| `custom_tooltip.xl` | [测量自定义提示](tooltips/08_measure_the_bounds_of_a_custom_tip.xl)、[绘制并采样色块](tooltips/12_paint_a_swatch_inside_a_tooltip.xl) | 原版在自定义提示内画一个带内边距的色块。 |
| `dynamic_tooltip.xl` | [按当前控件状态刷新](tooltips/10_refresh_a_tip_from_current_control_state.xl)、[用空回复隐藏提示](tooltips/11_hide_a_tip_by_leaving_the_reply_empty.xl) | 在原版里点击并重新悬停，提示会显示保存后的按钮状态。 |
| `hyperlink.xl` | [用可访问性动作激活本地链接](tooltips/04_activate_a_local_hyperlink.xl)、[按状态设置下划线](tooltips/05_choose_underline_states_for_a_link.xl) | 在原版窗口里点击链接，回调会改写链接本身的文字。 |

## 选择、导航与可访问性

| 原版脚本 | 逐课入口 | 深入练习 |
| --- | --- | --- |
| `tabs.xl` | [选择标签并读取页面](control-states/45_select_a_tab_and_read_its_page.xl)、[移除页面后查找选择](control-states/46_find_the_selected_tab_after_removing_a_page.xl) | 原版展示可滚动标签、关闭按钮和隐藏项列表。 |
| `breadcrumb.xl` | [用业务编号表示路径](control-states/47_keep_breadcrumb_values_separate_from_labels.xl) | 原版显示三级路径和不可点击的末级。 |
| `page.xl` | [计算页数](control-states/48_compute_page_count_from_items.xl)、[控制翻页通知](control-states/49_choose_whether_to_notify_on_paging.xl) | 原版还设置和读回本地化的翻页文字。 |
| `stepbar.xl` | [读出当前步骤的标题](control-states/50_read_the_title_of_the_current_step.xl) | 原版在窗口中显示四个流程步骤。 |
| `accordion.xl` | [对照单展开与多展开](control-states/51_compare_single_and_multiple_accordion_expansion.xl)、[折叠后核对内容](control-states/52_keep_a_child_when_its_section_collapses.xl) | 原版在分区中分别放入按钮和标签供交互。 |
| `carousel.xl` | [控制循环翻页](control-states/53_wrap_a_carousel_only_when_looping.xl)、[把内容放到指定页](control-states/54_attach_content_to_one_carousel_page.xl) | 原版用左右箭头切换三张页面。 |
| `cascader.xl` | [读取路径的业务编号](control-states/55_read_a_cascader_path_as_business_values.xl)、[发现无效路径](control-states/56_reject_a_path_through_a_different_branch.xl) | 原版设置中文分类和初始选中路径。 |
| `accessibility_provider.xl` | [读取按钮的角色和名称](control-states/57_read_a_buttons_accessible_name_and_role.xl)、[发布并激活自定义节点](control-states/58_expose_and_activate_a_custom_accessible_node.xl) | 原版点击按钮后派发激活动作并改变显示文字。 |
| `accessibility_events.xl` | [核对通知的修订号](control-states/59_observe_accessible_state_notification_revisions.xl) | 原版点击按钮后显示通知次数和最新修订号。 |
| `flow_model.xl` | [连线](flow-workflow/03_connect_an_output_to_an_input.xl)、[配置副本](flow-workflow/05_change_a_copy_of_a_flow_node_configuration.xl)、[撤销移动](flow-workflow/06_undo_and_redo_a_flow_node_move.xl)、[保留模型](flow-workflow/07_keep_a_flow_graph_through_a_shared_reference.xl) | 原版把连线、配置副本和历史合在一个无窗口程序中。 |
| `flow_canvas.xl` | [点击节点和空白处](flow-workflow/09_select_a_node_then_clear_selection_on_a_blank_area.xl) | 原版在窗口中通过右键切换选中状态。 |
| `workflow_model.xl` | [设置节点默认值](flow-workflow/10_set_a_workflow_schema_default_and_an_instance_override.xl)、[读取变量快照](flow-workflow/11_read_back_a_workflow_variable_snapshot.xl) | 原版还从节点类型生成固定控制端口，并在关闭工作流后读取一份保留的图模型。 |
| `workflow_callbacks.xl` | [更新动态端口](flow-workflow/12_rebuild_dynamic_workflow_ports_after_configuration_changes.xl)、[发布与清除诊断](flow-workflow/13_publish_and_clear_a_workflow_diagnostic.xl) | 原版用同一个配置同时控制端口和诊断。 |
| `workflow_canvas.xl` | [读出控件保留的工作流](flow-workflow/14_access_the_model_retained_by_a_workflow_widget.xl) | 原版创建带内部画布的工作流控件，在窗口中显示右键坐标。 |
| `timeline.xl` | [设置播放头](timeline/01_keep_the_playhead_separate_from_frame_count.xl)、[修改区间](timeline/04_edit_an_existing_span_by_id.xl) | 原版在窗口中用一条图层和一个区间展示初始播放头。 |
| `timeline_queries.xl` | [比较滚动前后的命中](timeline/07_hit_a_span_after_scrolling_the_timeline.xl) | 原版在无窗口布局里读取帧号、区间命中和滚动偏移。 |
| `timeline_state.xl` | [清除关键帧](timeline/03_clear_a_keyframe_without_clearing_its_neighbor.xl)、[读取区间元数据副本](timeline/05_save_metadata_on_a_span_and_read_a_snapshot.xl) | 原版同时给图层、帧和区间附加项目数据。 |
| `timeline_renderers.xl` | [为一个区间提供自绘](timeline/10_draw_one_span_with_a_custom_renderer.xl) | 原版在窗口中高亮其中一段，另一段使用默认样式。 |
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
| `code_layout.xl` | [视口中的行](code-editor/18_read_only_the_rows_in_the_viewport.xl)、[光标坐标](code-editor/19_compute_a_caret_position_after_scrolling.xl)、[从坐标反查](code-editor/20_turn_viewport_coordinates_into_a_text_offset.xl)、[关闭文档后读取布局](code-editor/21_read_layout_after_closing_its_document.xl) | 原版把可见行和光标坐标放在同一个例子中。 |
| `code_margin.xl`、`code_edit_margin.xl` | [计算正文区域](code-editor/22_measure_two_gutters_and_the_text_area.xl)、[隐藏一条栏](code-editor/23_hide_a_gutter_and_recover_the_width.xl) | 窗口版还在自定义栏处理点击并重绘。 |
| `code_edit_line_margin.xl` | [读出并清除新增行标记](code-editor/24_track_an_inserted_line_and_clear_its_marker.xl) | 原版还设置行号的对齐方式。 |
| `code_editor_theme.xl` | [从标记种类读回主题样式](code-editor/25_apply_a_foreground_to_keyword_tokens.xl) | 原版在窗口里展示修改后的着色。 |
| `code_commands.xl` | [匹配完整的快捷键组合](code-editor/26_match_a_shortcut_with_its_exact_modifiers.xl)、[执行全选命令](code-editor/27_execute_select_all_on_standalone_models.xl) | 原版还重载默认快捷键并读取第一条绑定。 |
| `code_command_value.xl`、`code_editor_commands.xl` | [把文本值传给命令](code-editor/28_pass_a_text_value_to_a_local_editor_command.xl)、[查找绑定](code-editor/26_match_a_shortcut_with_its_exact_modifiers.xl) | 窗口版用真实按键调用回调，并将文字插入文档。 |
| `code_language_tools.xl` | [按后缀读回语言登记](code-editor/29_resolve_a_file_suffix_to_a_language.xl) | 原版继续用已登记的 C 词法器统计标记和折叠范围。 |
| `code_language_callbacks.xl` | [用词法回调生成标记](code-editor/30_emit_one_token_from_a_lexer_callback.xl) | 原版展示前三个字节的标记。 |
| `code_fold_provider.xl` | [从文档行数计算折叠范围](code-editor/31_compute_a_fold_range_from_the_document.xl) | 原版折叠其报告的整章内容。 |
| `code_language_regex_folding.xl`、`code_editor_language.xl` | [组合正则词法与折叠回调](code-editor/32_pair_regex_tokenization_with_a_fold_provider.xl) | 窗口版把注册的正则规则交给具体编辑器，用于高亮标题。 |
| `code_provider_set.xl`、`code_providers.xl` | [按前缀返回补全](code-editor/33_filter_local_completions_by_prefix.xl) | 窗口版从当前选区位置打开补全列表。 |
| `code_edit_provider_snapshot.xl`、`code_pointer_hover.xl` | [关闭编辑器后读回悬停快照](code-editor/34_read_hover_details_after_closing_the_editor.xl) | 窗口版使用实际指针位置请求说明。 |
| `checkbox.xl` | [设置三态](control-states/01_set_a_checkbox_state.xl)、[派发点击](control-states/02_cycle_a_three_state_checkbox.xl) | 原版在实际窗口中切换三个选中状态。 |
| `checkcard.xl` | [观察卡片变化](control-states/03_observe_a_check_card_change.xl) | 原版在卡片内部添加文字子控件。 |
| `toggle.xl` | [按开关状态显示提示](control-states/04_choose_toggle_text_from_a_click.xl) | 原版用实际点击切换启用状态。 |
| `radio.xl` | [建立互斥的单选项](control-states/05_keep_radios_mutually_exclusive.xl) | 原版分别创建两个单选按钮并放进一组。 |
| `radiogroup.xl` | [按控件引用进行单选](control-states/06_select_a_radio_option_by_widget.xl) | 原版还设置组的方向和间距。 |
| `combobox.xl` | [按编号选中条目](control-states/07_select_a_combo_item_by_business_value.xl) | 原版把选项放到窗口中供操作。 |
| `combobox_items.xl` | [读取条目状态](control-states/08_inspect_disabled_and_separator_combo_items.xl) | 原版批量设置普通、禁用和分隔条目。 |
| `slider.xl` | [读取钳制后的值](control-states/09_clamp_and_normalize_a_slider.xl)、[读取填充宽度](control-states/10_fill_only_a_fraction_of_a_slider_track.xl) | 原版在实际拖动后更新另一个标签。 |
| `rangeslider.xl` | [读取范围端点](control-states/11_read_both_range_slider_endpoints.xl) | 原版用两个手柄调节区间。 |
| `numericinput.xl` | [设置数字步长](control-states/12_step_a_numeric_input_at_its_limit.xl)、[格式化显示](control-states/13_format_a_numeric_input_value.xl) | 原版提供输入和增减按钮。 |
| `progress.xl` | [读取进度文字](control-states/14_show_the_current_progress_value.xl) | 原版由另一个按钮推动进度。 |
| `listview.xl` | [选中列表行](control-states/15_select_a_list_row.xl)、[删除后恢复选择](control-states/16_restore_list_selection_after_removal.xl) | 原版在窗口中点击和滚动列表。 |
| `list_selection_buffer.xl` | [读共享的多选结果](control-states/17_read_list_multi_selection_from_a_buffer.xl) | 原版只读取多选结果，课程还会清空选择。 |
| `list_virtual_rows.xl` | [按需取得虚拟行文字](control-states/18_read_an_item_from_a_virtual_list.xl) | 原版滚动到虚拟列表的最后一行。 |
| `list_row_events.xl` | [禁用已选中的行](control-states/19_clear_selection_when_a_list_row_is_disabled.xl) | 原版还用实际指针和按键派发点击与激活回调。 |
| `treeview.xl` | [用可见行找到节点](control-states/20_map_visible_tree_rows_to_node_ids.xl)、[删除分支后检查选中节点](control-states/22_restore_tree_selection_after_removing_a_branch.xl) | 原版在窗口中逐层展开并选择文件。 |
| `tree_nodes.xl` | [从节点编号读取业务数据](control-states/21_read_tree_path_data_by_node_id.xl) | 原版在同一次更新中传入名称与文件路径。 |
| `table_columns.xl` | [读回列宽与列标识](control-states/23_read_a_tables_resolved_column_width.xl) | 原版先建立离屏图形环境再读取列。 |
| `tableview.xl` | [读取单元格的选中坐标](control-states/24_read_a_selected_table_cell.xl)、[从表格数据适配器读取文字](control-states/25_read_a_table_cell_through_an_adapter.xl)、[增加业务行再刷新适配器](control-states/26_refresh_a_table_after_adding_a_row.xl) | 原版还绘制表头装饰、单元格色条并显示内容坐标。 |
| `table_column_format.xl` | [核对列的格式化名称](control-states/27_format_a_table_column_for_readers.xl) | 原版还为个别行设置不同的高度和底色。 |
| `table_column_callbacks.xl` | [列与格式化回调一起发布](control-states/28_publish_a_table_column_with_its_formatter.xl) | 原版在可访问节点中观察回调设置的值。 |
| `tablegrid.xl` | [编辑布尔单元格并写回](control-states/29_commit_a_boolean_table_cell.xl) | 原版在窗口里双击编辑，提交时写回数据。 |
| `inventorygrid.xl` | [区分当前槽和多选状态](control-states/31_distinguish_current_slot_from_multi_selection.xl)、[控制选择通知](control-states/32_notify_a_slot_selection_change.xl) | 原版通过窗口点击和方向键切换当前槽位。 |
| `inventory_content.xl` | [读回槽位内容](control-states/30_read_inventory_slot_content.xl)、[按名称和数量查询](control-states/33_rank_inventory_slots_by_matching_text.xl)、[按回调条件筛选](control-states/34_filter_inventory_slots_with_a_predicate.xl) | 原版在一次更新中写入物品、热键和动画样式。 |
| `inventory_queries.xl` | [转换命中查询的坐标](control-states/35_translate_a_slot_point_to_world_coordinates.xl) | 原版也用可见范围核对滚动前后的位置。 |
| `inventory_scroll.xl` | [滚动到最后一槽](control-states/36_scroll_an_inventory_slot_into_view.xl) | 原版通过两个按钮在开头与末尾之间跳转。 |
| `inventory_drag.xl` | [遵循空槽规则移动物品](control-states/37_move_inventory_content_to_an_empty_slot.xl) | 原版从交互拖放回调接收槽位下标和拖放模式。 |
| `inventory_snapshot.xl` | [关闭网格后读取旧快照](control-states/38_read_an_inventory_snapshot_after_closing.xl) | 原版关闭上下文后读取保存的槽位数量。 |
| `inventory_paint.xl` | [读回槽位动画的样式参数](control-states/39_read_back_inventory_animation_style.xl) | 原版在图形环境调用自绘和动画渲染器。 |
| `propertygrid.xl` | [查找分组和属性](control-states/40_find_property_rows_by_stable_names.xl)、[比较折叠与展开](control-states/41_keep_property_identity_when_sections_collapse.xl)、[读取有备用值的整数](control-states/42_read_a_typed_property_with_a_fallback.xl)、[校验布尔编辑](control-states/43_validate_a_boolean_property_edit.xl)、[观察属性提交](control-states/44_observe_a_property_edit_writeback.xl) | 原版在窗口中编辑文本，选择枚举并调整数字。 |

## 文档模型

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `document_model.xl` | [从 Markdown 文档读取纯文本](document-model/01_read_words_from_markdown.xl)、[提交一段包含文字节点的文档](document-model/02_commit_a_paragraph_and_text_node.xl)、[中止草稿并读回正式文档](document-model/03_abort_a_draft_without_changing_the_document.xl)、[用快照保留文档的旧版本](document-model/04_retain_a_snapshot_of_an_earlier_revision.xl)、[撤销并重做一次源码事务](document-model/13_undo_and_redo_one_source_edit.xl) | 原版创建段落及文字节点并从快照复制文本。事务中止、版本和撤销各有一节独立练习。 |
| `document_metadata.xl` | [用源码位置读取链接地址与标题](document-model/06_read_a_markdown_links_address_and_title.xl) | 原版同时读取链接与节点的文本字段。链接地址仅作为数据读取。 |
| `document_node_attributes.xl` | [写入并读回文字节点的字号和语言](document-model/07_round_trip_text_node_attributes.xl) | 原版在同一节点中保存字体、字号和语言。 |
| `document_queries.xl` | [找到匹配范围并从快照取出文字](document-model/05_find_words_and_read_the_matching_ranges.xl)、[转换 CommonMark 前检查格式是否会丢失](document-model/14_check_formatting_before_commonmark_export.xl) | 原版在同一模型中查找语义文字并检查 CommonMark 转换损失。 |
| `document_exports.xl` | [比较纯文本与 HTML 两种导出](document-model/08_compare_plain_text_and_html_exports.xl)、[序列化快照并恢复为独立文档](document-model/09_serialize_a_snapshot_and_restore_a_new_document.xl) | 原版一次检查纯文本、HTML 和可恢复的序列化字节。 |
| `document_source_index.xl` | [取消源码索引构建并从同一快照重试](document-model/10_retry_a_cancelled_source_index.xl) | 原版在取消后重试构建，读取源码字节数和标记计数。 |
| `document_source_patches.xl` | [用候选源码的字节位置连续改两处](document-model/11_prepare_two_source_patches_before_publishing.xl) | 原版在同一候选源码上执行两次替换，再一起发布。 |
| `document_streaming.xl` | [将两段 Markdown 输入合并发布](document-model/12_publish_a_markdown_stream_as_one_document.xl) | 原版分块传入 Markdown 并延后发布。 |

## 文档视图与编辑器

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `document_ui_headless.xl` | [从视图取得它正在显示的文档](document-view/01_read_the_document_that_a_view_displays.xl)、[切换视图文档后继续读取旧句柄](document-view/02_switch_the_document_without_invalidating_an_old_handle.xl)、[在控件类型表中查询编辑器的继承关系](document-view/03_ask_whether_an_editor_is_also_a_view.xl)、[只读时查询删除和全选命令](document-view/06_query_edit_commands_in_read_only_mode.xl) | 原版在同一上下文中比较视图与编辑器的控件类型、文档标识和只读状态。 |
| `documenteditor.xl` | [在同一个编辑器中比较显示文本和 Markdown 源码](document-view/04_read_source_text_or_display_text_by_editor_mode.xl)、[在源码模式中按 UTF-8 字节选择一个字](document-view/05_select_one_utf8_character_in_source_mode.xl)、[通过编辑器替换选中的源码文字](document-view/07_replace_the_selected_source_text.xl)、[用编辑事件读取字节数而不捕获正文](document-view/08_read_changed_byte_count_without_capturing_text.xl)、[从视图查询结果中激活一处匹配](document-view/09_activate_one_of_a_views_find_results.xl) | 原版有交互窗口。输入文本后在状态栏显示 UTF-8 字节数。 |
| `document_selection_geometry.xl` | [为跨段选区计算矩形](document-view/10_collect_rectangles_for_a_text_selection.xl)、[从光标矩形坐标反查文本节点](document-view/11_map_a_caret_rectangle_back_to_a_text_node.xl) | 原版使用系统字体计算语义选区的矩形，换行位置随字体而变。 |
| `document_font_resolver.xl` | [布局时用字体解析回调提供本地字体](document-view/12_provide_a_local_font_during_document_layout.xl) | 原版读取 XUI_RENDERER_FONT 指向的 TTF，交给字体解析回调。 |

## 文档图片与资源

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `custom_proxy_rgba.xl` | [创建一个 RGBA 像素并读回四个通道](document-images/01_round_trip_one_pixel_in_memory.xl) | 原版用一个像素解释内存后端的 RGBA 读写回调。 |
| `document_image_resource.xl` | [从 PNG 字节建立一个有名称的表面资源](document-images/02_decode_png_bytes_into_a_surface_resource.xl)、[加载本地图片，再通过名称查询登记表](document-images/03_look_up_a_document_image_loaded_from_disk.xl)、[从 Markdown 图片节点读取资源名并在上下文中查询](document-images/04_resolve_a_markdown_image_name_in_the_context.xl) | 原版把本地文件登记为命名图片，再由 Markdown 引用。 |
| `named_resources.xl` | [加载本地图片，再通过名称查询登记表](document-images/03_look_up_a_document_image_loaded_from_disk.xl)、[登记同名新图片时保留原来的表面引用](document-images/05_keep_the_old_surface_when_a_resource_is_replaced.xl) | 原版用登记表中的表面为图标选择器提供图片。 |
| `resource_reservation.xl` | [观察临时保留如何改变资源引用计数](document-images/06_observe_a_scoped_resource_reservation.xl) | 原版展示显式引用和回调作用域中的临时保留。 |
| `image.xl` | [把表面交给图片控件再关闭调用方引用](document-images/07_give_an_image_widget_its_own_surface_reference.xl) | 原版把生成的表面交给窗口中的图片控件。 |
| `document_image_async.xl` | [按像素数量检查图片加载上限](document-images/08_enforce_a_pixel_limit_before_registering_an_image.xl)、[轮询异步图片并读取发布的表面](document-images/09_publish_an_async_file_decode_and_take_its_surface.xl)、[发布前取消图片请求并检查登记表](document-images/10_cancel_an_async_image_before_publication.xl)、[资源名被重用后从旧请求查询结果](document-images/11_look_up_an_async_result_after_the_name_is_reused.xl)、[区分异步解码失败与已登记的结果](document-images/12_recognize_an_async_png_decode_failure.xl) | 原版每帧查询本地文件解码状态，再更新图片控件。 |

## 文档浏览器对象

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `document_html_interaction.xl` | [从本地 HTML 节点读回源码并核对转义导出](document-objects/04_export_an_html_node_as_escaped_source.xl)、[探测 HTML 交互面板并保留原始内容](document-objects/10_probe_html_interaction_and_keep_the_source.xl) | 原版用桌面窗口打开文档节点内的本地 HTML。见下列运行条件。 |
| `document_web_view.xl` | [比较两种 Markdown 方言识别公式的结果](document-objects/02_compare_math_in_two_markdown_dialects.xl)、[读取扩展 Markdown 的 Mermaid 对象标记](document-objects/03_recognize_a_diagram_fence_in_extended_markdown.xl)、[在无浏览器布局中读取公式占位矩形](document-objects/06_measure_a_formula_placeholder_without_a_browser.xl)、[检测文档 WebProvider 并保留普通布局](document-objects/09_handle_an_unavailable_document_web_provider.xl) | 原版将 WebProvider 安装到 DocumentView，更新后由视图绘制本地对象。 |
| `document_web_object.xl` | [写入公式块并从快照读回原始文字](document-objects/01_save_the_exact_source_of_a_formula_block.xl)、[在布局回调中为指定公式提供尺寸](document-objects/07_supply_dimensions_for_a_formula_in_a_layout_callback.xl)、[检测文档 WebProvider 并保留普通布局](document-objects/09_handle_an_unavailable_document_web_provider.xl) | 原版等待公式测量完成，并把结果画到独立表面。 |
| `document_web_formula.xl` | [把公式作为带标记的转义文字导出](document-objects/05_preserve_formula_operators_in_html_export.xl)、[在无浏览器布局中读取公式占位矩形](document-objects/06_measure_a_formula_placeholder_without_a_browser.xl)、[移除测量回调并重新计算占位尺寸](document-objects/08_invalidate_layout_after_removing_a_measure_callback.xl)、[检测文档 WebProvider 并保留普通布局](document-objects/09_handle_an_unavailable_document_web_provider.xl) | 原版把 WebProvider 接入 DocumentRenderer，再绘制本地公式。 |

原版窗口示范需要启用 WebView2 的 Windows XUI 构建和匹配的运行时。三个公式示范还要求 `XUI_DOCUMENT_WEB_ASSETS` 指向对应构建附带的 `xui/resources/document_web`，其中包含本地渲染资产。当前默认发布包上的原版验收范围为语法检查。 [默认包的浏览器能力实测](document-objects/README.md#浏览器能力探测)

## 图表、批量条目和二维码

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `chart.xl` | [添加不同类型的系列](charts-control-items-and-qr/01_register_two_series_with_different_types.xl)、[控制数据列长度](charts-control-items-and-qr/02_choose_an_explicit_prefix_for_unequal_chart_columns.xl)、[切换坐标范围](charts-control-items-and-qr/03_switch_from_manual_axes_to_automatic_ranges.xl)、[通过右键取得样本](charts-control-items-and-qr/07_route_a_chart_context_click_to_a_sample.xl)、[生成悬停提示](charts-control-items-and-qr/08_format_a_chart_tooltip_for_a_hovered_sample.xl) | 原版在窗口中显示折线，提供提示和右键事件。 |
| `control_items.xl` | [按列写入面包屑](charts-control-items-and-qr/09_build_breadcrumb_items_from_parallel_columns.xl)、[批量连接菜单](charts-control-items-and-qr/11_attach_two_popup_menus_in_one_menu_bar_batch.xl)、[设置状态栏文字与进度](charts-control-items-and-qr/12_place_text_and_progress_in_a_status_bar_batch.xl) | 原版展示三种控件的批量条目。 |
| `qrcode.xl` | [读回 UTF-8 内容](charts-control-items-and-qr/14_set_and_read_utf8_qr_content.xl)、[核对版本与模块数](charts-control-items-and-qr/15_read_the_module_count_for_a_fixed_qr_version.xl)、[核对留白和前景色](charts-control-items-and-qr/18_inspect_the_quiet_zone_and_foreground_pixels.xl) | 原版在窗口中绘制指定内容和颜色的二维码。 |

## 虚拟摇杆与外部拖放

| 发行原版 | 课程 | 原版行为 |
| --- | --- | --- |
| `virtualjoystick.xl` | [保存回调轴值](joystick-and-drag/05_read_notified_axes_in_a_change_callback.xl)、[追踪被捕获的指针](joystick-and-drag/07_follow_a_captured_pointer_beyond_the_widget.xl)、[松手后恢复方向通道](joystick-and-drag/08_return_to_held_channels_on_pointer_release.xl) | 窗口内拖动摇杆时更新 X 和 Y 读数。 |
| `external_drag.xl` | [启用接收区](joystick-and-drag/09_enable_a_drop_target.xl)、[选择复制动作](joystick-and-drag/11_choose_a_supported_drag_effect.xl)、[放下时确认](joystick-and-drag/14_commit_a_copy_only_at_drop_time.xl)、[读取载荷](joystick-and-drag/15_copy_binary_drop_data_into_a_buffer.xl) | 模拟宿主拖入文本并放下，输出复制是否被接受。 |

## 控件图册与嵌入式浏览器

| 发行原版 | 课程 | 原版行为 |
| --- | --- | --- |
| `all_controls.xl` | [布置常驻选择器](gallery-and-browser/01_give_the_gallery_a_persistent_selector.xl)、[切换页面](gallery-and-browser/04_replace_the_page_under_one_container.xl)、[清理浮动窗口](gallery-and-browser/06_close_a_floating_window_before_leaving_its_page.xl)、[按步进切换场景](gallery-and-browser/07_advance_a_small_gallery_at_fixed_ticks.xl) | 在一个窗口中切换 57 个场景，选择时清理上一页和独立浮层。 |
| `webview.xl` | [读取实际启动结果](gallery-and-browser/10_read_the_browser_startup_result_and_native_error.xl)、[核对就绪前的导航返回码](gallery-and-browser/11_guard_local_navigation_until_the_browser_is_ready.xl)、[在就绪后加载本地 HTML](gallery-and-browser/14_load_an_in_memory_page_from_a_ready_callback.xl) | 窗口尝试初始化后端，从内存加载本地 HTML，并用标签显示成功或失败。默认发行包进入失败提示。 |

## 文字塑形、换行与富文本

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `context_text_shape.xl` | [读取塑形尺寸](text-shaping-and-layout/01_shape_a_short_string_and_read_its_metrics.xl)、[读取 UTF-8 簇范围](text-shaping-and-layout/02_inspect_utf8_ranges_in_a_shape.xl)、[读出连字内部光标](text-shaping-and-layout/03_inspect_internal_carets_in_a_shaped_run.xl) | 原版用系统字体塑形并输出字节范围。 |
| `text_layout.xl` | [读取每行的字节范围](text-shaping-and-layout/06_read_byte_offsets_of_two_explicit_lines.xl)、[比较按词换行](text-shaping-and-layout/08_compare_word_wrap_and_unwrapped_text.xl)、[观察高度截断](text-shaping-and-layout/11_detect_truncation_from_a_height_limit.xl)、[将排版结果画到离屏表面](text-shaping-and-layout/13_draw_a_measured_layout_onto_a_surface.xl) | 原版在窗口中同时显示绘制结果和排版记录。 |
| `richtext.xl` | [跨两个样式区间建立选区](text-shaping-and-layout/15_select_across_two_rich_text_runs.xl)、[导出选中的粗体片段](text-shaping-and-layout/16_export_only_the_bold_run_as_a_fragment.xl)、[重新绘制文档视图](text-shaping-and-layout/17_render_a_document_view_after_adding_text_runs.xl) | 原版用 DocumentView 显示文本并提供交互选择。 |

## 上下文、控件树与资源归属

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `context_graph.xl` | [指定根控件](context-and-ownership/01_assign_a_root_to_an_empty_context.xl)、[调整同级控件顺序](context-and-ownership/02_control_the_order_of_two_sibling_widgets.xl)、[移动按钮](context-and-ownership/03_move_a_button_between_two_parents.xl)、[核对归属与挂接](context-and-ownership/04_distinguish_context_ownership_from_tree_attachment.xl) | 原版在命令行读取控件树的子控件数和按钮文字。 |
| `manager_lifetime.xl` | [读取消息框管理器](context-and-ownership/05_read_a_message_manager_without_opening_it.xl)、[关闭后继续使用已读标题](context-and-ownership/06_keep_an_owned_title_after_closing_its_manager.xl) | 从 Context 创建管理器，再读取标题和正文。 |
| `widget_type_data.xl` | [按名查找类型](context-and-ownership/07_find_a_registered_widget_type_by_name.xl)、[对照类型与实例数据](context-and-ownership/08_read_type_metadata_alongside_local_widget_data.xl)、[保存运行状态和业务数据](context-and-ownership/09_store_instance_state_separately_from_application_data.xl)、[观察用户数据副本](context-and-ownership/10_inspect_a_copy_of_widget_user_data.xl) | 原版示范同一类型的数据及两个实例的用户数据。 |
| `headless_cell.xl` | [设置单元格内容](context-and-ownership/11_store_cell_text_tooltip_and_raw_value.xl)、[观察共享单元格何时失效](context-and-ownership/12_observe_the_lifetime_of_a_shared_cell.xl)、[从弱引用取得所有权](context-and-ownership/13_lock_a_live_cell_to_acquire_ownership.xl) | 原版用共享句柄保留原值，并用弱引用观察失效。 |
| `data_object.xl` | [读回含零字节的数据](context-and-ownership/14_read_binary_data_containing_a_zero_byte.xl)、[查询已登记的格式](context-and-ownership/15_query_registered_data_formats_before_reading.xl)、[按需生成正文](context-and-ownership/16_produce_data_when_a_format_is_read.xl) | 原版按原始长度读回包含零字节的正文。 |
| `error_report.xl` | [读取状态码、阶段和消息](context-and-ownership/17_read_error_code_stage_and_message.xl)、[取消订阅](context-and-ownership/18_stop_receiving_reports_after_unsubscribing.xl)、[保存错误定位信息](context-and-ownership/19_copy_error_details_from_the_callback_scope.xl) | 原版安装临时观察者，主动上报一次错误。 |

## 几何、自定义绘制与表面

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `headless_path.xl` | [建立一条无窗口路径](01_headless_path.xl)、[闭合并清空路径](painting-and-surfaces/01_close_and_clear_a_vector_path.xl) | 原版在命令行计数并清空路径。 |
| `geometry_queries.xl` | [查询命中的控件](painting-and-surfaces/02_find_the_widget_at_a_viewport_point.xl)、[比较外框和内容区](painting-and-surfaces/03_compare_outer_and_content_rectangles.xl)、[往返转换图表数据和像素](painting-and-surfaces/04_round_trip_chart_data_through_pixel_coordinates.xl) | 原版在窗口里同时显示控件和图表坐标。 |
| `share_surface.xl` | [关闭初始句柄后读取表面](painting-and-surfaces/05_read_a_surface_after_releasing_its_first_handle.xl)、[更新一个像素](painting-and-surfaces/06_update_one_pixel_of_a_surface.xl) | 原版共享表面、修改像素，再从保留的句柄读取。 |
| `manual_painter.xl` | [在 Painter 回调中清填表面](painting-and-surfaces/07_clear_a_render_target_using_a_painter.xl)、[限制填充范围](painting-and-surfaces/08_limit_drawing_to_a_clip_rectangle.xl)、[从共享句柄结束会话](painting-and-surfaces/09_finish_one_draw_session_from_a_shared_handle.xl) | 原版在命令行初始化图形环境并逐像素核对输出。 |
| `gui_surface_draw.xl` | [绘制源表面的选区](painting-and-surfaces/10_draw_only_a_selected_source_rectangle.xl)、[映射路径视图框](painting-and-surfaces/11_map_a_vector_path_from_view_box_to_surface.xl)、[让图像控件保留源表面](painting-and-surfaces/12_let_an_image_widget_retain_its_source_surface.xl) | 原版在窗口里显示一个由图形后端绘制的表面。 |
| `custom_widget.xl` | [用实例各自的状态绘制控件](painting-and-surfaces/13_paint_two_widgets_from_their_own_state.xl)、[更新状态后刷新绘制缓存](painting-and-surfaces/14_invalidate_a_widget_after_updating_its_state.xl) | 原版注册一个由实例状态驱动的自绘控件。 |
| `tree_painters.xl` | [绘制树节点的预留图标](painting-and-surfaces/15_paint_the_reserved_icon_of_each_tree_node.xl) | 原版为树控件自定义图标与行的绘制回调。 |
| `custom_proxy.xl` | [在自定义后端接收下一帧请求](painting-and-surfaces/16_observe_a_frame_request_in_a_custom_proxy.xl) | 原版在命令行记录后端收到的调度延迟。 |
| `custom_proxy_resources.xl` | [在表面创建回调中保留尺寸](painting-and-surfaces/17_attach_requested_dimensions_to_a_mock_surface.xl)、[在结束回调中取回后端数据](painting-and-surfaces/18_carry_a_backend_value_to_the_draw_end_callback.xl) | 原版在无窗口后端模拟表面和绘制会话。 |

## 终端

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `terminal.xl` | [将文本写入固定终端网格并读回单元格](terminal/01_read_cells_from_a_fixed_terminal_grid.xl)、[用回车将写入位置移回行首](terminal/02_overwrite_the_first_cell_with_carriage_return.xl)、[应用 ANSI 前景色并恢复默认色](terminal/05_apply_an_ansi_palette_color_and_reset_it.xl) | 原版在窗口中显示固定 ANSI 文本和颜色。 |
| `terminal_cells.xl` | [从基字符所在的格子读组合符号](terminal/03_read_a_combining_mark_from_its_base_cell.xl)、[区分宽字符和它的续格](terminal/04_distinguish_a_wide_cell_from_its_continuation.xl) | 原版在窗口中显示组合符与宽字符，并在标签里读出第一个格子的码点。 |
| `terminal_history.xl` | [限制滚动历史并清空已保留的记录](terminal/06_limit_and_clear_terminal_history.xl)、[在最早与最新的终端历史之间滚动](terminal/13_scroll_between_the_start_and_end_of_history.xl) | 原版用两个按钮滚动到最早和最新的区域。 |
| `terminal_search.xl` | [把终端选区读入调用方的缓冲区](terminal/07_read_terminal_selection_into_a_buffer.xl)、[沿终端格子定位并继续查找匹配](terminal/08_find_the_next_match_by_terminal_cell_column.xl)、[切换终端查找的大小写匹配选项](terminal/09_change_case_sensitivity_when_searching_terminal_output.xl) | 原版先建立 XGE 离屏上下文，再查找中英文文本。课程用固定终端网格执行查找。 |
| `terminal_image_callback.xl` | [从 Sixel 回调读出协议、位置与载荷](terminal/10_observe_the_position_and_payload_of_a_sixel_callback.xl) | 原版输出 Sixel 回调接收到的坐标和载荷。 |
| `terminal_session.xl` | [用内存会话把提示符和回显送入终端](terminal/11_echo_text_through_an_in_memory_terminal_session.xl)、[在输入回调中查看带边界的粘贴字节](terminal/12_inspect_the_bytes_sent_by_bracketed_paste.xl) | 原版在窗口中用进程内会话回显输入。 |
