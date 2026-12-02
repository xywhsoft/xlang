# XUI 控件状态、导航与可访问性

[返回 XUI 学习路线](../../README.md#xui-300)

在装有 XUI 3.0.0（ABI 2）的 Windows 或 Linux 发行目录运行。每课有自己的入口，使用固定的数据或指针坐标。课例禁用系统字体，终端就能核对结果。配套的 `headless_controls.xl` 提供上下文和指针事件，不需要图形显示设备。

从仓库根目录运行第一课。

```powershell
./release/win_x64/xl.exe run examples/learn/extlibs/xui/control-states/01_set_a_checkbox_state.xl
```

```sh
./release/linux_x64/xl run examples/learn/extlibs/xui/control-states/01_set_a_checkbox_state.xl
```

从发行目录运行时，用平台目录中的 `./xl.exe` 或 `./xl`。保留课例和配套源码的相对位置。

## 状态与选择

1. [用复选框表示部分选中](01_set_a_checkbox_state.xl)
2. [用三次点击遍历复选框状态](02_cycle_a_three_state_checkbox.xl)
3. [比较程序初值和点击后记录的卡片变化](03_observe_a_check_card_change.xl)
4. [根据开关回调选择提示文字](04_choose_toggle_text_from_a_click.xl)
5. [使两个单选按钮互斥](05_keep_radios_mutually_exclusive.xl)
6. [按控件引用选择单选项](06_select_a_radio_option_by_widget.xl)

## 带编号的条目

1. [在重排下拉选项后按业务编号找回原条目](07_select_a_combo_item_by_business_value.xl)
2. [读取下拉数据中的禁用和分隔标志](08_inspect_disabled_and_separator_combo_items.xl)

下标表示条目目前出现的位置。需要跨更新保存选择时，用应用自己分配的业务值。

## 范围、比例和显示文字

1. [观察滑块的区间限制和归一化比例](09_clamp_and_normalize_a_slider.xl)
2. [用几何尺寸对照滑块填充宽度](10_fill_only_a_fraction_of_a_slider_track.xl)
3. [一次读取范围滑块的两个端点](11_read_both_range_slider_endpoints.xl)
4. [修改数字输入的步长并观察边界](12_step_a_numeric_input_at_its_limit.xl)
5. [用格式化回调显示数字](13_format_a_numeric_input_value.xl)
6. [把进度比例和模板文字一起读回](14_show_the_current_progress_value.xl)

## 列表与多选

1. [按下标选中列表行](15_select_a_list_row.xl)
2. [删除一行后按业务编号恢复选择](16_restore_list_selection_after_removal.xl)
3. [通过共享缓冲区核对多选结果](17_read_list_multi_selection_from_a_buffer.xl)
4. [从虚拟列表按需读取行文字](18_read_an_item_from_a_virtual_list.xl)
5. [禁用已选中的行并核对选择](19_clear_selection_when_a_list_row_is_disabled.xl)

## 树和节点数据

1. [从可见行查到树节点编号](20_map_visible_tree_rows_to_node_ids.xl)
2. [按编号读取节点的显示名称与文件路径](21_read_tree_path_data_by_node_id.xl)
3. [移除分支后查找原来选中的节点](22_restore_tree_selection_after_removing_a_branch.xl)

树节点编号来自应用数据。可见行会随展开、折叠和数据更新重新排列。

## 表格与数据适配器

1. [读回列名、业务标识和限制后的宽度](23_read_a_tables_resolved_column_width.xl)
2. [选中单元格并读回行列](24_read_a_selected_table_cell.xl)
3. [让适配器按行列提供文字](25_read_a_table_cell_through_an_adapter.xl)
4. [添加业务行后刷新适配器](26_refresh_a_table_after_adding_a_row.xl)
5. [从可访问名称核对格式化结果](27_format_a_table_column_for_readers.xl)
6. [在更新列时安装对应的格式化器](28_publish_a_table_column_with_its_formatter.xl)
7. [编辑布尔单元格并观察适配器写回](29_commit_a_boolean_table_cell.xl)

## 库存格

1. [写入并读回槽位的物品和热键](30_read_inventory_slot_content.xl)
2. [区分当前槽位与多选状态](31_distinguish_current_slot_from_multi_selection.xl)
3. [选择何时通知回调](32_notify_a_slot_selection_change.xl)
4. [按名称匹配，再按数量排序](33_rank_inventory_slots_by_matching_text.xl)
5. [用库存数量筛选查询结果](34_filter_inventory_slots_with_a_predicate.xl)
6. [将槽位局部点换算为命中查询坐标](35_translate_a_slot_point_to_world_coordinates.xl)
7. [滚动到指定槽并检查可见范围](36_scroll_an_inventory_slot_into_view.xl)
8. [检查目标为空后移动库存](37_move_inventory_content_to_an_empty_slot.xl)
9. [关闭上下文后读取旧的库存快照](38_read_an_inventory_snapshot_after_closing.xl)
10. [设置并读回槽位动画的样式](39_read_back_inventory_animation_style.xl)

槽位下标用于查找格子，物品编号随物品移动。移动课用同一条规则检查空槽和已被占用的槽，应用可以在自己的拖放回调中调用这条规则。

## 属性表

1. [按业务名称查找分组与属性](40_find_property_rows_by_stable_names.xl)
2. [折叠分组后仍能按名称查到属性](41_keep_property_identity_when_sections_collapse.xl)
3. [从属性文本取整数或备用值](42_read_a_typed_property_with_a_fallback.xl)
4. [先拒绝再允许提交布尔属性](43_validate_a_boolean_property_edit.xl)
5. [读回提交回调中的属性编号和新值](44_observe_a_property_edit_writeback.xl)

## 导航和页容器

1. [选择标签并读取对应的页面内容](45_select_a_tab_and_read_its_page.xl)
2. [删除标签后查找仍选中的页面](46_find_the_selected_tab_after_removing_a_page.xl)
3. [分开保存面包屑的显示名称和业务编号](47_keep_breadcrumb_values_separate_from_labels.xl)
4. [从记录总数计算页数](48_compute_page_count_from_items.xl)
5. [选择程序翻页时是否通知回调](49_choose_whether_to_notify_on_paging.xl)
6. [从步骤下标读取标题](50_read_the_title_of_the_current_step.xl)
7. [比较手风琴的单展开和多展开](51_compare_single_and_multiple_accordion_expansion.xl)
8. [折叠分区后检查原有控件](52_keep_a_child_when_its_section_collapses.xl)
9. [控制轮播到达末页时是否回绕](53_wrap_a_carousel_only_when_looping.xl)
10. [把内容挂到指定的轮播页](54_attach_content_to_one_carousel_page.xl)
11. [从级联选择读回业务编号](55_read_a_cascader_path_as_business_values.xl)
12. [发现试图跨越分支的级联路径](56_reject_a_path_through_a_different_branch.xl)

分页控件的页码从 1 开始，标签、轮播和步骤使用从 0 开始的下标。级联选择的父项引用选项表的下标，选中路径使用业务编号。关于标签页与折叠区域的交互结构，可参考 W3C 的设计示例。 [标签页](https://www.w3.org/WAI/ARIA/apg/patterns/tabs/) · [手风琴](https://www.w3.org/WAI/ARIA/apg/patterns/accordion/)

## 可访问名称、动作和通知

1. [读取按钮的可访问名称和角色](57_read_a_buttons_accessible_name_and_role.xl)
2. [发布自定义节点并派发激活动作](58_expose_and_activate_a_custom_accessible_node.xl)
3. [观察状态通知中的修订号](59_observe_accessible_state_notification_revisions.xl)

这些练习在无窗口的 XUI 上下文中查询节点并调用动作。真实屏幕阅读器如何呈现这些信息，需要在对应桌面环境中另行核对。原版窗口脚本依赖图形后端和本地字体。

[原版 XUI 范例对照](../legacy-topics.md) · [Windows 控件图册对照](legacy-windows-gallery.md)
