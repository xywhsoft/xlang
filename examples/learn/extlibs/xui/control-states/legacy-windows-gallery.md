# Windows 控件图册对照

[返回控件课程](README.md)

左列来自 Windows 发行目录 `examples/xui/widgets/`。这里列出本章对应的图册示例，可在图册窗口中查看交互，在课程中核对状态和事件结果。

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `label.xl` | [替换标签文字](../layout-scroll/01_replace_the_text_of_a_label.xl) | 在窗口中比较两行独立文字。 |
| `widget.xl` | [移动透明容器](../layout-scroll/02_move_a_group_without_repositioning_its_child.xl) | 查看组内按钮的局部位置。 |
| `panel.xl` | [把按钮放进面板客户区](../layout-scroll/03_put_a_button_in_a_panel_client.xl) | 在带标题的面板中查看客户区。 |
| `separator.xl` | [改变分隔线方向](../layout-scroll/04_set_the_orientation_of_a_separator.xl) | 查看两行文字之间的分隔线。 |
| `window.xl` | [读取浮层窗口的状态](../layout-scroll/05_open_a_window_on_the_floating_layer.xl) | 拖动子窗口或调整边缘。 |
| `splitlayout.xl` | [读回固定栏和伸缩栏的宽度](../layout-scroll/06_split_a_fixed_panel_from_a_growing_panel.xl) | 拖动分隔条。 |
| `scrollbar.xl` | [读回页长及滚动位置](../layout-scroll/07_read_the_page_and_value_of_a_scrollbar.xl) | 手动改变滑块位置。 |
| `scrollframe.xl` | [查看滚动条何时出现](../layout-scroll/08_find_when_a_scroll_frame_needs_a_bar.xl) | 查看超出视口的行。 |
| `scrollview.xl` | [把行定位到视口](../layout-scroll/10_scroll_a_row_into_the_viewport.xl) | 点击按钮跳到最后一行。 |
| `canvas.xl` | [从画布读取标记和背景](../layout-scroll/12_read_a_saved_mark_from_a_canvas.xl) | 用鼠标在画布上继续画线。 |
| `_window.xl` | [执行一帧绘制并读回画布](../layout-scroll/12_read_a_saved_mark_from_a_canvas.xl) | 由窗口范例导入，负责初始化与循环。 |
| `menu.xl` | [提交一项菜单命令](../command-controls/04_receive_a_selected_command_and_toggle_its_check.xl) | 点击按钮打开菜单，观察命令回调。 |
| `menubar.xl` | [按下标打开菜单栏项目](../command-controls/06_open_and_close_the_menu_at_a_bar_index.xl) | 点击「文件」展开关联菜单。 |
| `toolbar.xl` | [把隐藏的工具栏命令转入菜单](../command-controls/09_send_a_hidden_toolbar_command_through_a_menu.xl) | 实际点击溢出按钮查看隐藏项。 |
| `statusbar.xl` | [按范围更新状态栏进度](../command-controls/11_clamp_status_progress_to_its_range.xl) | 比较并排显示的文字与进度项。 |
| `popup.xl` | [确定弹层相对所属按钮的位置](../command-controls/12_anchor_a_popup_to_its_owner.xl) | 点击窗口外部或按 Esc 关闭弹层。 |
| `checkbox.xl` | [设置三态](01_set_a_checkbox_state.xl)、[派发点击](02_cycle_a_three_state_checkbox.xl) | 原版在实际窗口中切换三个选中状态。 |
| `checkcard.xl` | [观察卡片变化](03_observe_a_check_card_change.xl) | 原版在卡片内部添加文字子控件。 |
| `toggle.xl` | [按开关状态显示提示](04_choose_toggle_text_from_a_click.xl) | 原版用实际点击切换启用状态。 |
| `radio.xl` | [建立互斥的单选项](05_keep_radios_mutually_exclusive.xl) | 原版分别创建两个单选按钮并放进一组。 |
| `radiogroup.xl` | [按控件引用进行单选](06_select_a_radio_option_by_widget.xl) | 原版还设置组的方向和间距。 |
| `combobox.xl` | [按编号选中条目](07_select_a_combo_item_by_business_value.xl) | 原版把选项放到窗口中供操作。 |
| `slider.xl` | [读取钳制后的值](09_clamp_and_normalize_a_slider.xl)、[读取填充宽度](10_fill_only_a_fraction_of_a_slider_track.xl) | 原版在实际拖动后更新另一个标签。 |
| `rangeslider.xl` | [读取范围端点](11_read_both_range_slider_endpoints.xl) | 原版用两个手柄调节区间。 |
| `numericinput.xl` | [设置数字步长](12_step_a_numeric_input_at_its_limit.xl)、[格式化显示](13_format_a_numeric_input_value.xl) | 原版提供输入和增减按钮。 |
| `progress.xl` | [读取进度文字](14_show_the_current_progress_value.xl) | 原版由另一个按钮推动进度。 |
| `listview.xl` | [选中列表行](15_select_a_list_row.xl)、[删除后恢复选择](16_restore_list_selection_after_removal.xl) | 原版在窗口中点击和滚动列表。 |
| `treeview.xl` | [用可见行找到节点](20_map_visible_tree_rows_to_node_ids.xl)、[删除分支后检查选中节点](22_restore_tree_selection_after_removing_a_branch.xl) | 原版在窗口中逐层展开并选择文件。 |
| `tableview.xl` | [读取单元格的选中坐标](24_read_a_selected_table_cell.xl)、[从表格数据适配器读取文字](25_read_a_table_cell_through_an_adapter.xl)、[增加业务行再刷新适配器](26_refresh_a_table_after_adding_a_row.xl) | 原版还绘制表头装饰、单元格色条并显示内容坐标。 |
| `tablegrid.xl` | [编辑布尔单元格并写回](29_commit_a_boolean_table_cell.xl) | 原版在窗口里双击编辑，提交时写回数据。 |
| `inventorygrid.xl` | [区分当前槽和多选状态](31_distinguish_current_slot_from_multi_selection.xl)、[控制选择通知](32_notify_a_slot_selection_change.xl) | 原版通过窗口点击和方向键切换当前槽位。 |
| `propertygrid.xl` | [查找分组和属性](40_find_property_rows_by_stable_names.xl)、[比较折叠与展开](41_keep_property_identity_when_sections_collapse.xl)、[读取有备用值的整数](42_read_a_typed_property_with_a_fallback.xl)、[校验布尔编辑](43_validate_a_boolean_property_edit.xl)、[观察属性提交](44_observe_a_property_edit_writeback.xl) | 原版在窗口中编辑文本，选择枚举并调整数字。 |
| `tabs.xl` | [选择标签并读取页面](45_select_a_tab_and_read_its_page.xl)、[移除页面后查找选择](46_find_the_selected_tab_after_removing_a_page.xl) | 图册展示滚动和关闭标签。 |
| `breadcrumb.xl` | [用业务编号表示路径](47_keep_breadcrumb_values_separate_from_labels.xl) | 图册显示三个级别。 |
| `page.xl` | [计算页数](48_compute_page_count_from_items.xl)、[控制翻页通知](49_choose_whether_to_notify_on_paging.xl) | 图册可以点击页码和本地化导航按钮。 |
| `stepbar.xl` | [读出当前步骤的标题](50_read_the_title_of_the_current_step.xl) | 图册标示流程中的当前步骤。 |
| `accordion.xl` | [对照单展开与多展开](51_compare_single_and_multiple_accordion_expansion.xl)、[折叠后核对内容](52_keep_a_child_when_its_section_collapses.xl) | 图册可以点击标题展开两块内容。 |
| `carousel.xl` | [控制循环翻页](53_wrap_a_carousel_only_when_looping.xl)、[把内容放到指定页](54_attach_content_to_one_carousel_page.xl) | 图册提供左右导航箭头。 |
| `cascader.xl` | [读取路径的业务编号](55_read_a_cascader_path_as_business_values.xl)、[发现无效路径](56_reject_a_path_through_a_different_branch.xl) | 图册可以浏览中文类别及其子项。 |

## 文本编辑与查找

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `textedit.xl` | [设置自动换行](../edit-search/01_wrap_multiline_text.xl)、[按字节选择一个汉字](../edit-search/02_select_a_utf8_byte_range.xl) | 在图册窗口里输入多行内容，观察换行和选区。 |
| `shared_find.xl` | [列出两份文档的结果](../edit-search/14_locate_matches_across_editors.xl)、[编辑后刷新查找](../edit-search/16_refresh_results_after_an_edit.xl) | 此图册脚本可在无窗口环境里运行，展示两份文档的匹配位置和失效过程。 |

## 单行输入与标签

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `input.xl` | [在两端添加装饰](../line-input/02_add_leading_and_trailing_decorations.xl)、[点击尾端清空按钮](../line-input/06_clear_text_by_clicking_a_decoration.xl) | 在图册窗口里编辑文本，再点清空按钮。 |
| `taginput.xl` | [把草稿提交为标签](../line-input/14_turn_a_tag_draft_into_a_committed_tag.xl)、[删除标签并接收通知](../line-input/15_remove_a_tag_and_observe_the_new_count.xl) | 在图册窗口里按回车新增标签，或点击一个标签的关闭按钮。 |

## 消息列表、消息框与通知

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `messagelist.xl` | [追加消息文本](../messages-and-notifications/01_append_text_to_an_existing_message.xl)、[在选择回调里读编号](../messages-and-notifications/04_copy_the_selected_message_id_in_a_callback.xl) | 在图册中点击消息，观察标签显示的发送人与正文。 |
| `msgbox.xl` | [读出确认与取消的结果](../messages-and-notifications/08_read_the_result_of_a_clicked_message_box_button.xl)、[键盘取消消息框](../messages-and-notifications/10_cancel_a_modal_message_box_with_escape.xl) | 在图册中用按钮打开确认框，再看结果标签。 |
| `msgtip.xl` | [配置短提示](../messages-and-notifications/11_configure_a_short_hint_before_showing_it.xl)、[推进提示时间](../messages-and-notifications/13_expire_a_short_hint_with_fixed_update_steps.xl) | 在图册中点击按钮，观察提示出现后自行消失。 |
| `toast.xl` | [按编号关闭通知](../messages-and-notifications/15_dismiss_one_notification_by_its_id.xl)、[填补活动通知的空位](../messages-and-notifications/16_admit_a_pending_notification_after_dismissal.xl) | 在图册中添加多条通知，观察堆叠和关闭。 |

## 颜色、日期与文件选择

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `colorpicker.xl` | [从调色板取颜色](../pickers-and-dialogs/04_provide_two_color_swatches.xl)、[展开面板并定位色格](../pickers-and-dialogs/06_locate_the_palette_in_an_open_popup.xl) | 在图册中打开调色面板，查看颜色选择的位置。 |
| `datepicker.xl` | [显示固定日期](../pickers-and-dialogs/07_display_a_fixed_calendar_date.xl)、[展开日历并查找一日](../pickers-and-dialogs/12_open_the_calendar_and_locate_a_day.xl) | 在图册中展开日历，再点击一个日期。 |
| `filedialog.xl` | [复制确认后的路径](../pickers-and-dialogs/15_copy_the_accepted_file_path.xl)、[处理取消选择](../pickers-and-dialogs/16_handle_a_cancelled_file_selection.xl) | 在图册中比较确认和取消后更新的标签。 |

## 代码编辑器

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `codeedit.xl` | [配置语言和括号匹配](../code-assistance/01_configure_bracket_matching_for_c.xl)、[读回缩略图宽度](../code-assistance/03_measure_the_minimap_after_layout.xl) | 图册里可以查看括号匹配并拖动右侧缩略图。 |

## 停靠面板

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `dockpanel.xl` | [共用标签窗格](../dock-layout/03_put_two_windows_in_one_pane.xl)、[查询标签溢出和滚动按钮](../dock-layout/08_inspect_tab_scroll_buttons_when_tabs_overflow.xl) | 图册中可以在同一栏里切换检查器，用两侧的按钮滚动。 |

## 本地链接

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `hyperlink.xl` | [用可访问性动作激活本地链接](../tooltips/04_activate_a_local_hyperlink.xl)、[按状态设置下划线](../tooltips/05_choose_underline_states_for_a_link.xl) | 图册中的链接触发本地回调并更新文字。 |

## 文档模型

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `document_model.xl` | [从 Markdown 文档读取纯文本](../document-model/01_read_words_from_markdown.xl)、[提交一段包含文字节点的文档](../document-model/02_commit_a_paragraph_and_text_node.xl)、[中止草稿并读回正式文档](../document-model/03_abort_a_draft_without_changing_the_document.xl)、[用快照保留文档的旧版本](../document-model/04_retain_a_snapshot_of_an_earlier_revision.xl)、[撤销并重做一次源码事务](../document-model/13_undo_and_redo_one_source_edit.xl) | 这份图册脚本直接在命令行读取快照。 |
| `documenteditor.xl` | [在同一个编辑器中比较显示文本和 Markdown 源码](../document-view/04_read_source_text_or_display_text_by_editor_mode.xl)、[在源码模式中按 UTF-8 字节选择一个字](../document-view/05_select_one_utf8_character_in_source_mode.xl)、[通过编辑器替换选中的源码文字](../document-view/07_replace_the_selected_source_text.xl)、[用编辑事件读取字节数而不捕获正文](../document-view/08_read_changed_byte_count_without_capturing_text.xl)、[从视图查询结果中激活一处匹配](../document-view/09_activate_one_of_a_views_find_results.xl) | 原版可在图册窗口中输入文档内容并观察编辑事件。 |

## 文档图片

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `image.xl` | [把表面交给图片控件再关闭调用方引用](../document-images/07_give_an_image_widget_its_own_surface_reference.xl) | 原版把生成的像素表面显示在窗口中。 |

## 终端

| 原版脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `terminal.xl` | [将文本写入固定终端网格并读回单元格](../terminal/01_read_cells_from_a_fixed_terminal_grid.xl)、[用回车将写入位置移回行首](../terminal/02_overwrite_the_first_cell_with_carriage_return.xl)、[应用 ANSI 前景色并恢复默认色](../terminal/05_apply_an_ansi_palette_color_and_reset_it.xl) | 图册中的窗口用固定 ANSI 文本展示终端。 |

## 图表和二维码

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `chart.xl` | [控制数据列长度](../charts-control-items-and-qr/02_choose_an_explicit_prefix_for_unequal_chart_columns.xl)、[通过右键取得样本](../charts-control-items-and-qr/07_route_a_chart_context_click_to_a_sample.xl)、[生成悬停提示](../charts-control-items-and-qr/08_format_a_chart_tooltip_for_a_hovered_sample.xl) | 图册窗口展示折线、提示和右键行为。 |
| `qrcode.xl` | [设置并读回内容](../charts-control-items-and-qr/14_set_and_read_utf8_qr_content.xl)、[核对前景色与留白](../charts-control-items-and-qr/18_inspect_the_quiet_zone_and_foreground_pixels.xl) | 图册窗口用固定文字和前景、背景色绘制二维码。 |

## 虚拟摇杆

| 发行图册 | 课程 | 原版行为 |
| --- | --- | --- |
| `virtualjoystick.xl` | [保存变化回调中的轴值](../joystick-and-drag/05_read_notified_axes_in_a_change_callback.xl)、[在控件外继续接收指针](../joystick-and-drag/07_follow_a_captured_pointer_beyond_the_widget.xl)、[松开时恢复方向通道](../joystick-and-drag/08_return_to_held_channels_on_pointer_release.xl) | 窗口中的标签跟随摇杆轴值更新。 |

## 图册入门与嵌入式浏览器

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `basic.xl` | [布置常驻区与页面](../gallery-and-browser/01_give_the_gallery_a_persistent_selector.xl)、[重建开关时恢复状态](../gallery-and-browser/05_restore_app_data_when_a_page_is_rebuilt.xl)、[通过页内按钮更新标签](../gallery-and-browser/08_let_a_button_update_only_its_page_label.xl) | 手动定位按钮、反馈标签和开关。 |
| `button.xl` | [通过页内按钮更新标签](../gallery-and-browser/08_let_a_button_update_only_its_page_label.xl) | 点击按钮后通过回调改变文字。 |
| `all_controls.xl` | [用键盘选项回调切换内容](../gallery-and-browser/03_open_the_page_selected_with_the_keyboard.xl)、[在同一容器替换页面](../gallery-and-browser/04_replace_the_page_under_one_container.xl)、[按固定更新次数推进图册](../gallery-and-browser/07_advance_a_small_gallery_at_fixed_ticks.xl) | 在一个窗口中切换 57 个控件场景。 |
| `webview.xl` | [读取浏览器启动结果](../gallery-and-browser/10_read_the_browser_startup_result_and_native_error.xl)、[在就绪回调中加载内存页面](../gallery-and-browser/14_load_an_in_memory_page_from_a_ready_callback.xl) | 显示本地 HTML 或宿主后端的启动失败提示。 |

## 富文本

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `richtext.xl` | [跨样式选中文字](../text-shaping-and-layout/15_select_across_two_rich_text_runs.xl)、[导出选中片段](../text-shaping-and-layout/16_export_only_the_bold_run_as_a_fragment.xl)、[重新绘制文档视图](../text-shaping-and-layout/17_render_a_document_view_after_adding_text_runs.xl) | 图册使用 DocumentView 显示和选择文字。 |

## 上下文与资源归属

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `context_graph.xl` | [指定根控件](../context-and-ownership/01_assign_a_root_to_an_empty_context.xl)、[调整同级控件顺序](../context-and-ownership/02_control_the_order_of_two_sibling_widgets.xl)、[移动按钮](../context-and-ownership/03_move_a_button_between_two_parents.xl) | 图册副本在命令行读取控件树。 |
| `manager_lifetime.xl` | [读取尚未打开的管理器](../context-and-ownership/05_read_a_message_manager_without_opening_it.xl)、[关闭后读已保存的标题](../context-and-ownership/06_keep_an_owned_title_after_closing_its_manager.xl) | 从 Context 创建消息框管理器并检查它的字段。 |
| `data_object.xl` | [读回含零字节的数据](../context-and-ownership/14_read_binary_data_containing_a_zero_byte.xl)、[查询数据格式](../context-and-ownership/15_query_registered_data_formats_before_reading.xl)、[按需生成正文](../context-and-ownership/16_produce_data_when_a_format_is_read.xl) | 原版保留二进制正文的长度与内容。 |

## 自定义绘制与表面

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `gui_surface_draw.xl` | [绘制源表面的选区](../painting-and-surfaces/10_draw_only_a_selected_source_rectangle.xl)、[映射路径视图框](../painting-and-surfaces/11_map_a_vector_path_from_view_box_to_surface.xl)、[让图像控件保留源表面](../painting-and-surfaces/12_let_an_image_widget_retain_its_source_surface.xl) | 原版在窗口里显示一个由图形后端绘制的表面。 |

## 时间线

| 图册脚本 | 逐课入口 | 原版重点 |
| --- | --- | --- |
| `timeline.xl` | [移动播放头](../timeline/01_keep_the_playhead_separate_from_frame_count.xl)、[修改区间](../timeline/04_edit_an_existing_span_by_id.xl) | 图册副本与上一层目录的时间线窗口相同。 |
